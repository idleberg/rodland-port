#include "core.h"

/* The player object ($A7E8) and what it spawns, as far as master1 runs it:
   climbing, the ladders it builds, picking flowers, being hit and the end
   of a life. Walking, the rod, lifts and the cell pairs stop as
   untranslated.

   The object's player record is at OBJ_RECORD. Each frame's joystick byte,
   P_INPUT, is d7 in the original; the terrain checks clear the moves the
   map won't allow and set bit 4 for a fall. */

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

/* movea.l $15C(a5),a4: the original keeps it in a4 (LeftA4). */
static uint32_t Record(void) { return LeftA4 = rd32(CurrentTask + OBJ_RECORD); }

/* A cell bitmap's word for map row r. */
static uint16_t MapRow(uint32_t map, int16_t r) { return rd16(map + sext16((uint16_t)(r * 2))); }

/* $9BC8 */
static void PlayerLifts(void) { ObjectOnLift(); }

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

/* $A64E: pts points to the record, shown where the object is. A lift's
   record is whatever its block held (a level's spawner has none); in
   Kickstart ROM the original's add goes nowhere. */
void ScorePopup(uint16_t pts)
{
    uint32_t o = ObjectSpawnChild(TaskScorePopup);
    wr16(o + OBJ_X, (uint16_t)ObjX());
    wr16(o + OBJ_Y, (uint16_t)ObjY());
    wr16(o + O_POINTS, pts);
    uint32_t p = (Record() + P_SCORE) & 0xFFFFFF;
    if (p >= 0xF80000)
        return;
    if (p >= RAM_SIZE)
        Untranslated("ScorePopup record past chip RAM", 0xA674);
    wr32(p, rd32(p) + sext16(pts));
}

/* $9952: picks the flower in column x >> 4 at the object's feet, if any:
   blanks the cell, scores 50, 100, 200, 400, 800 for the flowers in a row,
   and sound 2. The last one starts TaskFlowersAll. */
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
        SpawnTaskVbl(0, 0x116, TaskFlowersAll);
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

/* $A6F8: a ladder piece, three cells of LadderMap, until the record's
   ladder count moves on. anim: built up or down. */
static void LadderRun(uint32_t anim)
{
    ObjectAnim(anim, 2);
    int16_t col = (int16_t)(ObjX() >> 4), row = (int16_t)(ObjY() >> 4);
    uint32_t at = LadderMap + sext16((uint16_t)(row * 2));
    uint32_t bit = 1u << (col & 31);
    wr32(CurrentTask + O_LADDER_BIT, bit);
    wr32(CurrentTask + O_LADDER_ROW, at);
    if (rd16(at + 2) & bit) { /* the cell below is a ladder already: it goes ($A794) */
        ObjectExit();
        return;
    }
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

/* $A6F4 */
static void TaskLadder(void) { LadderRun(0xA6DC); }

/* $A6EE */
static void TaskLadderDown(void) { LadderRun(0xA6E2); }

/* $AC20: fire with up on a floor, cell-aligned: a ladder above; with down,
   one below. */
void PlayerLadderBuild(uint8_t in)
{
    uint32_t p = Record();
    if (rd8(p + P_BUSY) || ObjY() & 0xF)
        return;
    if (!MapBit(MapRow(FloorMap, (int16_t)((int16_t)(ObjY() + 0x10) >> 4)), (int16_t)(ObjX() >> 4)))
        return;
    int16_t x = (int16_t)(ObjX() & 0xFFF0), y = (int16_t)((ObjY() + 8) & 0xFFF0);
    if (in & DOWN) { /* $AC8A */
        if (y >= 0xA0)
            return;
        wr8(p + P_BUSY, 0xFF);
        uint32_t o = ObjectSpawnChild(TaskLadderDown);
        wr16(o + OBJ_Y, (uint16_t)(y + 0x28));
        wr16(o + OBJ_X, (uint16_t)(x + 8));
        return;
    }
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

/* $A866: up to n frames, fewer if it expires. Nonzero if it has. */
static int PlayerSteps(int16_t n)
{
    while (--n >= 0)
        if (PlayerStep())
            break;
    return ObjectExpired();
}

/* $9B82: the rod's tip, until the epoch moves on. */
static void TaskRodTip(void)
{
    ObjectAnim(0x9BA0, 2);
    ObjFlags(2, 0);
    wr8(CurrentTask + OBJ_FRAME, 0x12);
    ObjectStepUntil();
    ObjectExit();
}

/* $9B14: the caught enemy's glow, 32 pixels ahead on its side, following
   the player until P_CARRY's x changes. */
static void TaskCarried(void)
{
    uint32_t me = CurrentTask;
    ObjectAnim(0x9B7E, 2);
    ObjFlags(2, 0);
    wr8(me + OBJ_FRAME, 0x12);
    uint32_t p = Record();
    int right = (int16_t)(rd16(p + P_CARRY) - rd16(me + OBJ_X)) >= 0;
    ObjFlags(right ? 1 : 0, right ? 0 : 1);
    wr16(me + OBJ_X, (uint16_t)(rd16(me + OBJ_X) + (right ? 0x20 : -0x20)));
    wr16(me + OBJ_Y, (uint16_t)(ObjY() + 7));
    uint16_t x = rd16(p + P_CARRY);
    while (!ObjectStep()) {
        p = Record();
        wr16(me + OBJ_Y, (uint16_t)(rd16(p + P_Y) + 7));
        if (!rd16(p + P_CARRY) || rd16(p + P_CARRY) != x)
            break;
    }
    ObjectExit();
}

/* $AB54: swings the caught enemy over the player's head, 4 positions 2
   frames each ($ABF8, mirrored $AC08), then down on the other side: a
   smash. */
static void PlayerSmash(void)
{
    uint32_t p = Record();
    if (rd8(p + P_BUSY))
        return;
    wr8(p + P_BUSY, 0xFF);
    wr16(p + P_COMBO, 0);
    ObjectAnim(0xAC18, 2);
    uint32_t at = rd8(CurrentTask + OBJ_FLAGS) & 1 ? 0xAC08 : 0xABF8;
    for (int n = 4; n; n--, at += 4) {
        p = Record();
        wr16(p + P_CARRY, (uint16_t)(rd16(p + P_X) + rd16(at)));
        wr16(p + P_CARRY + 2, (uint16_t)(rd16(p + P_Y) + rd16(at + 2)));
        PlayerStep();
        PlayerStep();
        if (!rd32(Record() + P_CARRY))
            break;
    }
    p = Record();
    wr8(p + P_FLAG2, 0xFF);
    if (rd32(p + P_CARRY)) {
        p = Record();
        wr8(p + P_SMASH, 0xFF);
        PlayerStep();
        /* $ABCC's sf $1(a4) comes after a yield, which saves no registers:
           it writes through the last task's a4, not the record, so P_SMASH
           stays set until the caught enemy clears it ($86DE) */
        wr8(LeftA4 + 1, 0);
        PlayerStep();
        PlayerStep();
        PlayerStep();
    }
    wr8(CurrentTask + OBJ_FLAGS, rd8(CurrentTask + OBJ_FLAGS) ^ 1);
    PlayerStep();
    ObjectSpawnChild(TaskCarried);
    wr8(Record() + P_FLAG2, 0);
}

/* $AA50: fire on its own, standing on a floor, a ladder or a lift: the
   rod, its tip 32 pixels ahead for 7 frames. An enemy it catches clears
   P_HOLD and sets P_CARRY; it's held until the player falls, dies or
   moves, and fire smashes it. */
static void PlayerRod(void)
{
    uint32_t me = CurrentTask, p = Record();
    if (rd8(p + P_BUSY))
        return;
    if (!rd8(me + OBJ_ON_LIFT)) {
        int16_t col = (int16_t)(ObjX() >> 4), r = (int16_t)((int16_t)(ObjY() + 0x10) >> 4);
        if ((col & 31) >= 16) /* d2's upper half is a leftover there */
            Untranslated("PlayerRod past column 15", 0xAA76);
        if (!((MapRow(FloorMap, r) | MapRow(LadderMap, r)) >> col & 1))
            return;
    }
    wr8(p + P_BUSY, 0xFF);
    ObjectAnim(0xAB4E, 4);
    PlayerSteps(6);
    int right = rd8(me + OBJ_FLAGS) & 1;
    uint32_t tip = ObjectSpawnChild(TaskRodTip);
    wr8(tip + OBJ_FLAGS, (uint8_t)(right ? rd8(tip + OBJ_FLAGS) | 1 : rd8(tip + OBJ_FLAGS) & ~1));
    wr16(tip + OBJ_X, (uint16_t)(rd16(tip + OBJ_X) + (right ? 0x20 : -0x20)));
    wr16(tip + OBJ_Y, (uint16_t)(rd16(tip + OBJ_Y) + 7));
    p = Record();
    wr16(p + P_HOLD, rd16(tip + OBJ_X));
    wr16(p + P_HOLD + 2, (uint16_t)(rd16(tip + OBJ_Y) - 7));
    PlaySfx(0);
    PlayerSteps(6);
    p = Record();
    if (!rd32(p + P_HOLD)) {
        ObjectSpawnChild(TaskCarried);
        for (;;) {
            int expired = PlayerStep();
            p = Record();
            if (expired || !rd32(p + P_CARRY))
                break;
            wr16(p + P_CARRY + 2, rd16(me + OBJ_Y));
            if (rd8(p + P_DYING) || PlayerTerrain(0) & FALL) /* only FALL is read: d7 is a leftover */
                break;
            uint8_t in = rd8(p + P_INPUT);
            if (in & 0x80) {
                PlayerSmash();
                continue;
            }
            wr8(p + P_BUSY, 0);
            if (in & 0xF)
                break;
        }
    }
    p = Record();
    wr8(p + P_BUSY, 0xFF);
    wr8(p + P_SMASH, 0);
    wr32(p + P_HOLD, 0);
    wr32(p + P_CARRY, 0);
}

/* $AA24: the warp's sparkle ($AA44) for $12 frames, the bank put back. */
static void PlayerWarp(void)
{
    uint8_t bank = rd8(CurrentTask + OBJ_FRAME);
    wr8(CurrentTask + OBJ_FRAME, 0x12);
    ObjectAnim(0xAA44, 6);
    ObjectSteps(0x12);
    wr8(CurrentTask + OBJ_FRAME, bank);
}

/* $A92C: the end at x, y is on the object's row, within 8 pixels. x keeps
   what the original's d2 is left with. */
static int PairEndHere(uint16_t *x, uint16_t y)
{
    if (y != (uint16_t)ObjY())
        return 0;
    int16_t d = (int16_t)(*x - (uint16_t)ObjX());
    uint16_t dist = (uint16_t)(d < 0 ? -d : d);
    *x = (uint16_t)(dist - 8);
    return dist <= 8;
}

/* $A920: either end of the pair at a here: the other end into to. If the
   second end's row matched but not its column, the first check's leftover
   d2 becomes the x, as in the original. */
static int CellPairHere(uint32_t a, uint16_t to[2])
{
    uint16_t x0 = rd16(a), y0 = rd16(a + 2), x1 = rd16(a + 4), y1 = rd16(a + 6);
    if (!PairEndHere(&x1, y1)) {
        uint16_t t = x0;
        x0 = x1, x1 = t;
        t = y0, y0 = y1, y1 = t;
        if (!PairEndHere(&x1, y1))
            return 0;
    }
    to[0] = x0, to[1] = y0;
    return 1;
}

/* $A902: up away from a ladder, at an end of a cell pair: to its other end. */
static void PlayerCellPairs(void)
{
    uint16_t to[2];
    if (!CellPairHere(CellPairs, to) && !CellPairHere(CellPairs + 8, to))
        return;
    wr16(CurrentTask + OBJ_X, to[0]);
    wr16(CurrentTask + OBJ_Y, to[1]);
    PlayerWarp();
}

/* $A9EE: the level's over: shown, the warp-out sparkle ($AA1C) for $18
   frames, then bank $12 until the epoch moves on; the life is given back
   and the player is out. */
static void PlayerLevelOver(void)
{
    ObjFlags(0, 4);
    ObjectAnim(0xAA1C, 6);
    ObjectSteps(0x18);
    wr8(CurrentTask + OBJ_FRAME, 0x12);
    ObjectStepUntil();
    uint32_t p = Record();
    wr16(p + P_LIVES, (uint16_t)(rd16(p + P_LIVES) + 1));
    wr8(p + P_OUT, 0xFF);
}

/* $A8D4 */
static void PlayerControl(void)
{
    if (rd8(LevelOver)) {
        PlayerLevelOver();
        return;
    }
    uint32_t p = Record();
    if (rd8(p + P_DYING)) {
        PlayerDie();
        return;
    }
    uint8_t in = rd8(p + P_INPUT);
    if (in & 0x80) {
        if (in & (UP | DOWN))
            PlayerLadderBuild(in);
        else
            PlayerRod();
        return;
    }
    wr8(p + P_BUSY, 0);
    if (in & UP && !LadderNear(0, 0xF))
        PlayerCellPairs();
}

/* btst Dn,D2 in PlayerTerrain: d2's upper half is clear there (moveq at
   $ACD0, then only word writes), so bits 16..31 read 0. */
static int TerrainBit(uint16_t w, int16_t n) { return (n & 31) < 16 && w >> (n & 15) & 1; }

/* $AD68: on a lift: no falling or down, and up only at a ladder. d2's
   upper half is whatever the caller left, so a column past 15 can't be
   told. */
static uint8_t PlayerTerrainLift(uint8_t in)
{
    in &= (uint8_t)~(FALL | DOWN);
    int16_t col = (int16_t)(ObjX() >> 4);
    if ((col & 31) >= 16)
        Untranslated("PlayerTerrain on a lift past column 15", 0xAD84);
    if (!(MapRow(LadderMap, (int16_t)((int16_t)(ObjY() + 0xF) >> 4)) >> col & 1))
        in &= (uint8_t)~UP;
    return in;
}

/* $ACB0: drops the moves the map won't allow. Sideways at a ladder top
   (within 8 pixels) becomes up; FALL with nothing below. */
uint8_t PlayerTerrain(uint8_t in)
{
    if (rd8(CurrentTask + OBJ_ON_LIFT))
        return PlayerTerrainLift(in);
    LeftD2Hi = 0; /* $ACD0: moveq #$A,d2 */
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

/* $AE9E (up), $AE8E (down): along a ladder, the climbing frame flipped
   every 8 pixels. */
static void PlayerClimb(int down)
{
    wr16(CurrentTask + O_FACING, down ? 4 : 1);
    uint32_t dy = rd32(CurrentTask + OBJ_DX);
    wr32(CurrentTask + OBJ_Y, rd32(CurrentTask + OBJ_Y) + (down ? dy : (uint32_t)-dy));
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

/* $ADA4 (left), $AD8E (right): a step along the floor, facing that way,
   with the walking animation. */
static void PlayerWalk(int right)
{
    uint32_t me = CurrentTask, dx = rd32(me + OBJ_DX);
    wr16(me + O_FACING, right ? 8 : 2);
    wr32(me + OBJ_X, rd32(me + OBJ_X) + (right ? dx : (uint32_t)-dx));
    ObjFlags(right ? 1 : 0, right ? 0 : 1);
    if (rd32(me + OBJ_ANIM_START) != 0xADCA)
        ObjectAnim(0xADCA, 5);
}

/* $ADDA: a pixel down, drifting sideways if asked; sound 3 as it starts. */
static void PlayerFall(uint8_t in)
{
    uint32_t me = CurrentTask, dx = rd32(me + OBJ_DX);
    if (in & (LEFT | RIGHT)) {
        int right = !(in & LEFT);
        ObjFlags(right ? 1 : 0, right ? 0 : 1);
        wr16(me + O_FACING, 0x12);
        wr32(me + OBJ_X, rd32(me + OBJ_X) + (right ? dx : (uint32_t)-dx));
    }
    int was = rd8(me + OBJ_FLAGS) & 8;
    ObjFlags(8, 0);
    if (!was)
        PlaySfx(3);
    wr8(me + OBJ_FRAME + 1, 0x13);
    wr16(me + OBJ_Y, (uint16_t)(ObjY() + 1));
    ObjectAnimStop();
}

/* $ADD0: the move, then a frame (its pea $A878). */
static int PlayerMove(uint8_t in)
{
    if (in & FALL) {
        PlayerFall(in);
    } else {
        ObjFlags(0, 8);
        if (in & LEFT)
            PlayerWalk(0);
        else if (in & RIGHT)
            PlayerWalk(1);
        else if (in & UP)
            PlayerClimb(0);
        else if (in & DOWN)
            PlayerClimb(1);
        else
            PlayerStand();
    }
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
    if (rd8(DemoMode) || rd8(HurryOn))
        wr16(EnemyEpoch, (uint16_t)(rd16(EnemyEpoch) + 1));
    ObjectExit();
}
