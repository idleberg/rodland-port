#include "core.h"

/* The player object ($A7E8) and what it spawns, as far as master1 runs it:
   climbing, the ladders it builds, picking flowers, being hit and the end
   of a life. Walking, the rod, lifts and the cell pairs stop as
   untranslated.

   The object's player record is at OBJ_RECORD. Each frame's joystick byte,
   P_INPUT, is d7 in the original; the terrain checks clear the moves the
   map won't allow and set bit 4 for a fall. */

#define PlayerEpoch (Vars + 0x140E) /* QuitGame bumps it */
#define PlayersAlive (Vars + 0x1840)
#define PlayerMode (Vars + 0x3632) /* 2 while a player object lives, 1 after; meaning unknown */

#define O_FACING 0x13E
#define O_POINTS 0x16C   /* a score popup's value */
#define O_LADDER_BIT 0x16C
#define O_LADDER_ROW 0x170

#define UP 0x01
#define LEFT 0x02
#define DOWN 0x04
#define RIGHT 0x08
#define FALL 0x10

static uint32_t Record(void) { return rd32(CurrentTask + OBJ_RECORD); }

/* A cell bitmap's word for map row r. */
static uint16_t MapRow(uint32_t map, int16_t r) { return rd16(map + sext16((uint16_t)(r * 2))); }

/* $9BC8: stands on a lift. */
static void PlayerLifts(void)
{
    wr8(CurrentTask + OBJ_ON_LIFT, 0);
    if (rd8(Lifts) || rd8(Lifts + 6))
        Untranslated("PlayerLifts", 0x9BDC);
}

/* $A67C: a score popup's points ($A6C4's values, frames $11 on) drifting
   up for $30 frames. */
static void TaskScorePopup(void)
{
    ObjectWatch(ObjectEpoch);
    uint16_t pts = rd16(CurrentTask + O_POINTS);
    uint8_t frame = 0x10;
    for (uint32_t at = 0xA6C4;; at += 2) {
        frame++;
        uint16_t v = rd16(at);
        if (!v)
            ObjectExit();
        if (v == pts)
            break;
    }
    wr8(CurrentTask + OBJ_FRAME + 1, frame);
    ObjFlags(2, 0);
    wr16(CurrentTask + TASK_PRIO, 0);
    wr8(CurrentTask + OBJ_FRAME, 0x10);
    for (int n = 0x18; n; n--) {
        ObjectStep();
        ObjectStep();
        wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() - 1));
    }
    ObjectExit();
}

/* $A64E: pts points to the record, shown where the object is. */
static void ScorePopup(uint16_t pts)
{
    uint32_t o = ObjectSpawnChild(TaskScorePopup);
    wr16(o + OBJ_X, (uint16_t)ObjX());
    wr16(o + OBJ_Y, (uint16_t)ObjY());
    wr16(o + O_POINTS, pts);
    uint32_t p = Record();
    wr32(p + P_SCORE, rd32(p + P_SCORE) + sext16(pts));
}

/* $9952: picks the flower in column x >> 4 at the object's feet, if any:
   blanks the cell, scores 50, 100, 200, 400, 800 for the flowers in a row,
   and sound 2. */
static void FlowerPick(int16_t x)
{
    int16_t col = (int16_t)(x >> 4);
    if ((uint16_t)col >= 0x10)
        return;
    int16_t y = (int16_t)(ObjY() + 8);
    if (y < 0)
        return;
    int16_t row = (int16_t)(y >> 4);
    uint32_t at = FlowerMap + sext16((uint16_t)(row * 2));
    uint16_t w = rd16(at);
    if (!(w >> col & 1))
        return;
    wr16(at, (uint16_t)(w & ~(1u << col)));
    TileDraw((uint16_t)col, (uint16_t)row, 0xFFFF, 1);
    uint16_t x0 = (uint16_t)ObjX(), y0 = (uint16_t)ObjY();
    wr16(CurrentTask + OBJ_X, (uint16_t)((col << 4) + 8));
    wr16(CurrentTask + OBJ_Y, (uint16_t)((row << 4) + 8));
    uint32_t p = Record();
    uint16_t combo = rd16(p + P_COMBO);
    if (combo < 4)
        wr16(p + P_COMBO, (uint16_t)(combo + 1));
    ScorePopup((uint16_t)(0x32 << combo));
    wr16(CurrentTask + OBJ_Y, y0);
    wr16(CurrentTask + OBJ_X, x0);
    wr16(FlowerCount, (uint16_t)(rd16(FlowerCount) - 1));
    if (!rd16(FlowerCount))
        Untranslated("FlowerPick last", 0x99C6);
    PlaySfx(2);
}

/* $993E: under the object and 12 pixels either side. */
static void PlayerFlowers(void)
{
    FlowerPick(ObjX());
    FlowerPick((int16_t)(ObjX() - 0xC));
    FlowerPick((int16_t)(ObjX() + 0xC));
}

/* $A878: one frame: the record's copy of the position, blinking while
   P_FLASH runs down (every 4th frame, then every other, then with
   $1498(a6)), flowers, then the object's step. Nonzero once expired. */
static int PlayerStep(void)
{
    PlayerLifts();
    uint32_t p = Record();
    wr16(p + P_X, (uint16_t)ObjX());
    wr16(p + P_Y, (uint16_t)ObjY());
    uint16_t t = rd16(p + P_FLASH);
    int blink = -1;
    if (!t) {
        wr8(p + P_HIT, 0xFF); /* $A8C2: enemies can hit it now */
    } else {
        wr16(p + P_FLASH, (uint16_t)(t - 1));
        switch (t >> 5) {
        case 1: blink = !(t & 3); break;
        case 2: blink = !(t & 1); break;
        case 3: blink = !rd8(ObjectsHidden); break;
        }
    }
    if (blink < 0)
        ObjFlags(0, 4);
    else if (blink)
        wr8(CurrentTask + OBJ_FLAGS, rd8(CurrentTask + OBJ_FLAGS) ^ 4);
    PlayerFlowers();
    return ObjectStep();
}

/* $AA24: the blink-in animation, $12 frames in bank $12. */
static void PlayerAppear(void)
{
    uint8_t bank = rd8(CurrentTask + OBJ_FRAME);
    wr8(CurrentTask + OBJ_FRAME, 0x12);
    ObjectAnim(0xAA44, 6);
    ObjectSteps(0x12);
    wr8(CurrentTask + OBJ_FRAME, bank);
}

/* $A6F4: a ladder piece, three cells of LadderMap, until the record's
   ladder count moves on. */
static void TaskLadder(void)
{
    ObjectAnim(0xA6DC, 2);
    int16_t col = (int16_t)(ObjX() >> 4), row = (int16_t)(ObjY() >> 4);
    uint32_t at = LadderMap + sext16((uint16_t)(row * 2));
    uint32_t bit = 1u << (col & 31);
    wr32(CurrentTask + O_LADDER_BIT, bit);
    wr32(CurrentTask + O_LADDER_ROW, at);
    if (rd16(at + 2) & bit)
        Untranslated("TaskLadder taken", 0xA794);
    for (int i = -2; i <= 2; i += 2)
        wr16(at + (uint32_t)i, (uint16_t)(rd16(at + (uint32_t)i) | bit));
    uint32_t p = Record();
    wr16(p + P_LADDERS, (uint16_t)(rd16(p + P_LADDERS) + 1));
    ObjectWatch(p + P_LADDERS);
    ObjFlags(2, 0);
    wr8(CurrentTask + OBJ_FRAME, 0x11);
    PlaySfx(4);
    ObjectSteps(0xA);
    ObjectAnimStop();
    wr8(CurrentTask + OBJ_FRAME + 1, rd8(Record() + P_LADDER_FRAME));
    ObjectStepUntil();
    /* $A76A: the next ladder is up; this one's cells go */
    uint16_t keep = (uint16_t)~bit;
    for (int i = -2; i <= 2; i += 2)
        wr16(at + (uint32_t)i, (uint16_t)(rd16(at + (uint32_t)i) & keep));
    if (rd8(InGame)) { /* crumbles: the animation's end byte expires it */
        wr16(CurrentTask + OBJ_WATCHED, rd16(rd32(CurrentTask + OBJ_WATCH))); /* $50EC */
        ObjectAnim(0xA6E8, 1);
        ObjectStepUntil();
    }
    ObjectExit();
}

/* $AC20: fire with up on a floor, cell-aligned: a ladder above. */
static void PlayerLadderBuild(uint8_t in)
{
    uint32_t p = Record();
    if (rd8(p + P_BUSY) || ObjY() & 0xF)
        return;
    if (!MapBit(MapRow(FloorMap, (int16_t)((int16_t)(ObjY() + 0x10) >> 4)), (int16_t)(ObjX() >> 4), 0xAC44))
        return;
    int16_t x = (int16_t)(ObjX() & 0xFFF0), y = (int16_t)((ObjY() + 8) & 0xFFF0);
    if (in & DOWN)
        Untranslated("PlayerLadderBuild down", 0xAC8A);
    if (!(in & UP) || y <= 0x20)
        return;
    wr8(p + P_BUSY, 0xFF);
    uint32_t o = ObjectSpawnChild(TaskLadder);
    wr16(o + OBJ_Y, (uint16_t)(y - 8));
    wr16(o + OBJ_X, (uint16_t)(x + 8));
}

/* $A998: 2 pixels the way it faces, then a step; off the screen's edge it
   expires instead ($50E6). */
static void PlayerFlyStep(void)
{
    int right = rd8(CurrentTask + OBJ_FLAGS) & 1;
    int16_t x = (int16_t)(ObjX() + (right ? 2 : -2));
    wr16(CurrentTask + OBJ_X, (uint16_t)x);
    if (right ? x >= 0x108 : x <= -8)
        wr16(CurrentTask + OBJ_WATCHED, (uint16_t)(rd16(CurrentTask + OBJ_WATCHED) - 1));
    else
        ObjectStep();
}

/* $A946: hit: its ladders go, the hit frames for $20 steps, then it
   tumbles off the screen sideways, bobbing by $A9CC's bytes ($64 starts
   them over), until the object expires. */
static void PlayerDie(void)
{
    uint32_t p = Record();
    wr8(p + P_HIT, 0);
    wr16(p + P_LADDERS, (uint16_t)(rd16(p + P_LADDERS) + 1));
    ObjFlags(2, 0);
    ObjectAnim(0xA9C4, 8);
    ObjectSteps(0x20);
    ObjectAnim(0xA9C9, 3);
    uint32_t at = 0xA9CC;
    do {
        uint8_t dy = rd8(at++);
        if (dy == 0x64) {
            at = 0xA9CC;
            dy = rd8(at++);
        }
        wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() + (int8_t)dy));
        PlayerFlyStep();
    } while (!ObjectExpired());
}

/* $A8D4 */
static void PlayerControl(void)
{
    if (rd8(LevelOver))
        Untranslated("PlayerControl level over", 0xA9EE);
    uint32_t p = Record();
    if (rd8(p + P_DYING)) {
        PlayerDie();
        return;
    }
    uint8_t in = rd8(p + P_INPUT);
    if (in & 0x80) {
        if (!(in & (UP | DOWN)))
            Untranslated("PlayerControl rod", 0xAA50);
        PlayerLadderBuild(in);
        return;
    }
    wr8(p + P_BUSY, 0);
    if (in & UP && !LadderNear(0, 0xF))
        Untranslated("PlayerControl cell pairs", 0xA902);
}

/* btst Dn,D2 in PlayerTerrain: d2's upper half is clear there (moveq at
   $ACD0, then only word writes), so bits 16..31 read 0. */
static int TerrainBit(uint16_t w, int16_t n) { return (n & 31) < 16 && w >> (n & 15) & 1; }

/* $ACB0: drops the moves the map won't allow. Sideways at a ladder top
   (within 8 pixels) becomes up; FALL with nothing below. */
uint8_t PlayerTerrain(uint8_t in)
{
    if (rd8(CurrentTask + OBJ_ON_LIFT))
        Untranslated("PlayerTerrain on a lift", 0xAD68);
    in &= (uint8_t)~FALL;
    int16_t col = (int16_t)(ObjX() >> 4);
    int16_t r = (int16_t)((int16_t)(ObjY() + 0xF) >> 4);
    uint16_t floor = MapRow(FloorMap, r); /* d3 */
    if (in & (LEFT | RIGHT) && (ObjY() & 0xF) <= 8 && TerrainBit(MapRow(LadderMap, r) & floor, col))
        in = (uint8_t)((in | UP) & ~(LEFT | RIGHT));
    int16_t below = (int16_t)((int16_t)(ObjY() + 0x10) >> 4);
    if (!TerrainBit(MapRow(LadderMap, below), col)) {
        in &= (uint8_t)~DOWN;
        if ((uint16_t)(below * 2) < 0x1A && TerrainBit((uint16_t)(~MapRow(FloorMap, below) | floor), col))
            in |= FALL;
    }
    if (!TerrainBit(MapRow(LadderMap, r), col))
        in &= (uint8_t)~UP;
    uint8_t walled = in; /* $AD3A: no floor here, so walls either side stop it */
    if ((uint16_t)ObjX() <= 6 || TerrainBit(floor, (int16_t)((int16_t)(ObjX() - 6) >> 4)))
        walled &= (uint8_t)~LEFT;
    uint16_t rx = (uint16_t)(ObjX() + 6);
    if (rx >= 0x100 || TerrainBit(floor, (int16_t)((int16_t)rx >> 4)))
        walled &= (uint8_t)~RIGHT;
    /* $AD36 tests the floor bit in d3, whose upper half is what the last
       task to yield left there (Yield saves no registers): unknown past
       bit 15, which only matters if the walls would change something. */
    if ((col & 31) >= 16) {
        if (walled != in)
            Untranslated("PlayerTerrain floor bit in d3's leftovers", 0xAD36);
        return in;
    }
    return floor >> col & 1 ? in : walled;
}

/* $AE9E: up a ladder, the climbing frame flipped every 8 pixels. */
static void PlayerClimbUp(void)
{
    wr16(CurrentTask + O_FACING, 1);
    wr32(CurrentTask + OBJ_Y, rd32(CurrentTask + OBJ_Y) - rd32(CurrentTask + OBJ_DX));
    wr8(CurrentTask + OBJ_FRAME + 1, 0xA);
    ObjectAnimStop();
    ObjFlags(1, 0);
    if ((ObjY() + 4) & 8)
        ObjFlags(0, 1);
}

/* $AE54: standing: the idle animation, unless already climbing. */
static void PlayerStand(void)
{
    if (!rd8(CurrentTask + OBJ_ON_LIFT) && rd8(CurrentTask + OBJ_FRAME + 1) == 0xA)
        return;
    if (rd32(CurrentTask + OBJ_ANIM_START) != 0xAE74)
        ObjectAnim(0xAE74, 0xF);
}

/* $ADD0: the move, then a frame (its pea $A878). */
static int PlayerMove(uint8_t in)
{
    if (in & FALL)
        Untranslated("PlayerMove fall", 0xADDA);
    ObjFlags(0, 8);
    if (in & LEFT)
        Untranslated("PlayerMove left", 0xADA4);
    if (in & RIGHT)
        Untranslated("PlayerMove right", 0xAD8E);
    if (in & UP)
        PlayerClimbUp();
    else if (in & DOWN)
        Untranslated("PlayerMove down", 0xAE8E);
    else
        PlayerStand();
    return PlayerStep();
}

/* $A7E8: from the top of the screen, blinking in, until the player's epoch
   moves on. */
void TaskPlayerObject(void)
{
    ObjectWatch(PlayerEpoch);
    wr16(PlayersAlive, (uint16_t)(rd16(PlayersAlive) + 1));
    uint32_t p = Record();
    wr8(p + P_DYING, 0);
    wr8(p + P_HIT, 0);
    wr8(p, 0xFF); /* in */
    wr32(p + P_X, 0);
    wr16(p + P_FLASH, 0x7F);
    wr32(CurrentTask + OBJ_Y, 0xC00000);
    wr32(CurrentTask + OBJ_DX, 0x10000);
    PlayerAppear();
    wr16(PlayerMode, 2);
    do {
        PlayerControl();
        uint8_t in = rd8(Record() + P_INPUT);
        in = PlayerTerrain(in);
        PlayerMove(in);
    } while (!ObjectExpired());
    /* $A83C: the life is over; in a demo, or with the enemies frozen, the
       enemies go too */
    wr16(PlayerMode, 1);
    wr16(PlayersAlive, (uint16_t)(rd16(PlayersAlive) - 1));
    p = Record();
    wr8(p + P_DEAD, 0xFF);
    wr16(p + P_LADDERS, (uint16_t)(rd16(p + P_LADDERS) + 1));
    if (rd8(DemoMode) || rd8(Vars + 0x1884))
        wr16(EnemyEpoch, (uint16_t)(rd16(EnemyEpoch) + 1));
    ObjectExit();
}
