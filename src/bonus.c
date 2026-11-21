#include "core.h"

/* Bonuses: what a smashed enemy leaves ($266C's table), VBL objects that
   rise out of it, settle on the floor and wait for a player to touch them. */

#define BonusesOut (Vars + 0x15D6)  /* bonuses on screen */
#define PointsCount (Vars + 0x1882) /* points bonuses so far, up to 4 */
#define B_SLOT 0x16C                /* long: its Beams entry, once taken */

/* Beams entry, $1A bytes: +0 in use, +2 the player's record, +6 and +8 its
   half width and height, +$A four x, y word pairs (cleared by a hit). */
#define BEAM_RECORD 0x2
#define BEAM_W 0x6
#define BEAM_H 0x8
#define BEAM_AT 0xA

/* $A458: a player within $A, 8 takes it, and a free Beams entry if there
   is one: 100 points. Nonzero if it was taken. */
static int BonusTaken(void)
{
    uint32_t me = CurrentTask, p = PlayerNear(0xA, 8);
    if (!p)
        return 0;
    wr32(me + OBJ_RECORD, p);
    uint32_t b = Beams;
    if (rd8(b)) {
        b += 0x1A;
        if (rd8(b))
            return 0;
    }
    wr8(b, 0xFF);
    for (uint32_t i = 0; i < 0x10; i += 4)
        wr32(b + BEAM_AT + i, 0);
    wr16(b + BEAM_W, 0x10);
    wr16(b + BEAM_H, 0x10);
    wr32(b + BEAM_RECORD, rd32(me + OBJ_RECORD));
    wr32(me + B_SLOT, b);
    ScorePopup(0x64);
    return 1;
}

/* A floor bit, which btst reads from a register whose upper half the
   original never set: unknown past column 15. */
static int FloorBit(int16_t y, int16_t col, uint32_t pc)
{
    if ((col & 31) >= 16)
        Untranslated("bonus floor bit past column 15", pc);
    return rd16(FloorMap + sext16((uint16_t)((y >> 4) * 2))) >> col & 1;
}

/* $A3E0: after 10 ticks and sound 6, rises 16 frames, then settles onto
   the floor until a player takes it. Returns then; if the shot epoch
   moves on first, it exits. */
static void BonusOut(void)
{
    wr16(BonusesOut, (uint16_t)(rd16(BonusesOut) + 1));
    ObjectWatch(ShotEpoch);
    WaitTicks(0xA);
    PlaySfx(6);
    for (int16_t n = 0x10; n; n--) {
        wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() - (n >> 2)));
        ObjectStep();
    }
    for (;;) {
        if (BonusTaken()) {
            wr16(BonusesOut, (uint16_t)(rd16(BonusesOut) - 1));
            return;
        }
        if (ObjY() < 0xC0) {
            int16_t col = (int16_t)(ObjX() >> 4);
            if (FloorBit((int16_t)(ObjY() + 0xF), col, 0xA42E) || !FloorBit((int16_t)(ObjY() + 0x10), col, 0xA440))
                wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() + 1));
        }
        if (ObjectStep())
            ObjectExit();
    }
}

/* $9DF0: taken, a beam along the floor away from the player, 3 pixels a
   frame, its place in its Beams entry; it ends at the screen's edges or
   when it hits an enemy (which clears the entry's place), with sound 8. */
static void TaskBonusBeam(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x1300);
    BonusOut();
    if (ObjectExpired())
        ObjectExit();
    ObjectAnim(0x9E94, 1);
    wr32(me + OBJ_DX, 0xFFFD0000u);
    if (ObjX() > (int16_t)rd16((LeftA4 = rd32(me + OBJ_RECORD)) + P_X)) {
        wr32(me + OBJ_DX, 0x30000);
        ObjFlags(1, 0);
    }
    uint32_t b = rd32(me + B_SLOT);
    wr16(b + BEAM_AT, (uint16_t)(rd16(b + BEAM_AT) - 1));
    for (;;) {
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
        b = rd32(me + B_SLOT);
        if (!rd32(b + BEAM_AT) || ObjX() <= 0xC || ObjX() > 0xF4) {
            PlaySfx(8);
            ObjectAnim(0x9E97, 5);
            ObjFlags(0, 1);
            ObjectStepUntil();
            break;
        }
        wr16(b + BEAM_AT, (uint16_t)ObjX());
        wr16(b + BEAM_AT + 2, (uint16_t)ObjY());
        if (ObjectStep()) {
            wr8(LeftA3, 0); /* $9E88's sf (a3) follows a yield: the last task's a3 */
            break;
        }
    }
    wr8(rd32(me + B_SLOT), 0);
    ObjectExit();
}

/* $9E9C: path 1's bonus. Taken, a ball thrown up away from the player, a
   pixel a frame, falling faster each frame to at most 8; falling at 7 or
   more onto a floor, it bounces with sound 7. Its place in its Beams entry;
   it ends like a beam, with sound 8. */
static void TaskBonusBall(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x1303);
    BonusOut();
    if (ObjectExpired())
        ObjectExit();
    ObjectAnim(0x9F8C, 5);
    wr32(me + OBJ_DX, 0xFFFF0000u);
    if (ObjX() > (int16_t)rd16((LeftA4 = rd32(me + OBJ_RECORD)) + P_X))
        wr32(me + OBJ_DX, 0x10000);
    wr32(me + OBJ_DY, 0xFFF80000u);
    PlaySfx(7);
    uint32_t b = rd32(me + B_SLOT);
    wr16(b + BEAM_AT, (uint16_t)(rd16(b + BEAM_AT) - 1));
    for (;;) {
        if ((int16_t)rd16(me + OBJ_DY) > 6 && FloorBit((int16_t)(ObjY() + 0xA), (int16_t)(ObjX() >> 4), 0x9F04)) {
            wr32(me + OBJ_DY, 0xFFF80000u);
            PlaySfx(7);
        }
        int32_t dy = (int32_t)rd32(me + OBJ_DY) + 0x6000;
        if (dy >= 0x80000)
            dy = 0x80000;
        wr32(me + OBJ_DY, (uint32_t)dy);
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + (uint32_t)dy);
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
        b = rd32(me + B_SLOT);
        if (!rd32(b + BEAM_AT) || ObjX() <= 0xC || ObjX() > 0xF4) {
            PlaySfx(8);
            ObjectAnim(0x9F8F, 5);
            ObjectStepUntil();
            break;
        }
        wr16(b + BEAM_AT, (uint16_t)ObjX());
        wr16(b + BEAM_AT + 2, (uint16_t)ObjY());
        if (ObjectStep())
            break;
    }
    wr8(rd32(me + B_SLOT), 0);
    ObjectExit();
}

/* $A396: a half of path 3's bonus, at dx (16.16), 1/16 faster each frame,
   its place in the Beams word pair at B_SLOT, cleared when it leaves the
   screen. */
static void TaskBonusHalf(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FRAME, 0x13);
    ObjectAnim(0xA3DC, 5);
    do {
        int32_t dx = (int32_t)rd32(me + OBJ_DX);
        dx += dx >> 4;
        wr32(me + OBJ_DX, (uint32_t)dx);
        wr32(me + OBJ_X, rd32(me + OBJ_X) + (uint32_t)dx);
        if (rd16(me + OBJ_X) >= 0x100)
            break;
        wr16(rd32(me + B_SLOT), (uint16_t)ObjX());
        wr16(rd32(me + B_SLOT) + 2, (uint16_t)ObjY());
    } while (!ObjectStep());
    wr32(rd32(me + B_SLOT), 0);
    ObjectExit();
}

/* $A374: a half at dx, mirrored by flags, its place the pair at at. */
static void BonusHalf(int32_t dx, uint8_t flags, uint32_t at)
{
    uint32_t h = ObjectSpawnChild(TaskBonusHalf);
    wr32(h + OBJ_DX, (uint32_t)dx);
    wr8(h + OBJ_FLAGS, flags);
    wr32(h + B_SLOT, at);
    wr16(at, (uint16_t)(rd16(at) - 1));
}

/* $A31E: path 3's bonus. Taken, sound 8 and two halves $30 by $18 shooting
   out either way; it waits until both have left the screen. */
static void TaskBonusSpread(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x1312);
    BonusOut();
    if (ObjectExpired())
        ObjectExit();
    PlaySfx(8);
    uint32_t b = rd32(me + B_SLOT);
    wr16(b + BEAM_W, 0x30);
    wr16(b + BEAM_H, 0x18);
    BonusHalf(0x4000, 1, b + BEAM_AT);
    BonusHalf(-0x4000, 0, b + BEAM_AT + 4);
    do
        Yield();
    while (rd32(rd32(me + B_SLOT) + BEAM_AT) | rd32(rd32(me + B_SLOT) + BEAM_AT + 4));
    wr8(rd32(me + B_SLOT), 0);
    ObjectExit();
}

/* $A1E2: a wall at (dx, dy) from the object: a floor bit, or off the
   screen. */
static int BallWall(int16_t dx, int16_t dy)
{
    uint16_t x = (uint16_t)(ObjX() + dx), y = (uint16_t)(ObjY() + dy);
    if (x >= 0x100 || y >= 0xE0)
        return 1;
    return rd16(FloorMap + (uint32_t)(y >> 4) * 2) >> (x >> 4) & 1;
}

/* $A13E: a wall ahead on one axis turns that speed round, with sound $B. */
static void BallTurn(uint32_t speed, int16_t dx, int16_t dy)
{
    if (BallWall(dx, dy)) {
        PlaySfx(0xB);
        wr16(speed, (uint16_t)-rd16(speed));
    }
}

#define BALL_END 0x170 /* the tick it ends at */

/* $A122: a ball of path 4's bonus, at the whole pixels a frame in OBJ_DX
   and OBJ_DY's high words, off the walls, for $FA ticks or until its
   Beams pair is cleared by a hit. */
static void TaskBonusBall4(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FRAME, 0x13);
    ObjectAnim(0xA208, 1);
    wr16(me + BALL_END, (uint16_t)(rd16(TickCount + 2) + 0xFA));
    for (;;) {
        if ((int16_t)rd16(me + OBJ_DX) >= 0)
            BallTurn(me + OBJ_DX, 6, 0);
        if ((int16_t)rd16(me + OBJ_DX) < 0)
            BallTurn(me + OBJ_DX, -6, 0);
        if ((int16_t)rd16(me + OBJ_DY) >= 0)
            BallTurn(me + OBJ_DY, 0, 6);
        if ((int16_t)rd16(me + OBJ_DY) < 0)
            BallTurn(me + OBJ_DY, 0, -6);
        wr16(me + OBJ_X, (uint16_t)(ObjX() + rd16(me + OBJ_DX)));
        wr16(me + OBJ_Y, (uint16_t)(ObjY() + rd16(me + OBJ_DY)));
        uint32_t at = rd32(me + B_SLOT);
        if (rd16(me + BALL_END) <= rd16(TickCount + 2) || !rd32(at))
            break;
        wr16(at, (uint16_t)ObjX());
        wr16(at + 2, (uint16_t)ObjY());
        if (ObjectStep())
            break;
    }
    wr32(rd32(me + B_SLOT), 0);
    ObjectExit();
}

/* $A0B6: path 4's bonus. Taken, four balls out at (5, 3) and that turned a
   quarter each time; it waits until all four are gone. */
static void TaskBonus4(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x130D);
    BonusOut();
    if (ObjectExpired())
        ObjectExit();
    uint32_t b = rd32(me + B_SLOT);
    int16_t dx = 5, dy = 3;
    for (uint32_t at = b + BEAM_AT; at < b + BEAM_AT + 0x10; at += 4) { /* $A0FC */
        uint32_t h = ObjectSpawnChild(TaskBonusBall4);
        wr16(h + OBJ_DX, (uint16_t)dx);
        wr16(h + OBJ_DY, (uint16_t)dy);
        wr32(h + B_SLOT, at);
        wr16(at, (uint16_t)(rd16(at) - 1));
        int16_t t = dx;
        dx = (int16_t)-dy, dy = t;
    }
    do
        Yield();
    while (rd32(b + BEAM_AT) | rd32(b + BEAM_AT + 4) | rd32(b + BEAM_AT + 8) | rd32(b + BEAM_AT + 0xC));
    wr8(b, 0);
    ObjectExit();
}

#define SPARK_TICKS 0x136 /* $1E, counted down a frame; the 10 frames end it first */

/* $A2BA: a spark of path 5's bonus, thrown at its dx, dy (16.16) and falling
   ($6000 more a frame), its place the Beams pair at B_SLOT, for 10 frames
   or until it leaves the screen or a hit clears the pair. */
static void TaskBonusSpark(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x1316);
    wr16(me + SPARK_TICKS, 0x1E);
    for (int n = 0xA; n; n--) {
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) + 0x6000);
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + OBJ_DY));
        uint32_t at = rd32(me + B_SLOT);
        wr16(me + SPARK_TICKS, (uint16_t)(rd16(me + SPARK_TICKS) - 1));
        if (!rd16(me + SPARK_TICKS) || rd16(me + OBJ_X) >= 0x100 || rd16(me + OBJ_Y) >= 0xE0 || !rd32(at))
            break;
        wr16(at, rd16(me + OBJ_X));
        wr16(at + 2, rd16(me + OBJ_Y));
        if (ObjectStep())
            break;
    }
    wr32(rd32(me + B_SLOT), 0);
    ObjectExit();
}

/* A random speed: its low 4 bits less sub pixels, and (swap d0) the
   random's high word as the fraction. */
static uint32_t SparkSpeed(uint16_t sub)
{
    uint32_t r = RandomNext();
    return (uint32_t)(uint16_t)((r & 0xF) - sub) << 16 | r >> 16;
}

/* $A27E: a spark into the Beams pair at at, if it's free: dx -8..7 and dy
   -10..5 pixels, and a random fraction. */
static void BonusSpark(uint32_t at)
{
    if (rd32(at))
        return;
    uint32_t s = ObjectSpawnChild(TaskBonusSpark);
    wr32(s + OBJ_DX, SparkSpeed(8));
    wr32(s + OBJ_DY, SparkSpeed(0xA));
    wr32(s + B_SLOT, at);
    wr16(at, (uint16_t)(rd16(at) - 1));
}

/* $A20E: path 5's bonus. Taken, a $18 by $18 fountain: each frame for $FA
   frames a spark into each free one of its four Beams pairs; it waits
   until all four are clear. */
static void TaskBonus5(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x1316);
    BonusOut();
    if (ObjectExpired())
        ObjectExit();
    uint32_t b = rd32(me + B_SLOT);
    wr16(b + BEAM_W, 0x18);
    wr16(b + BEAM_H, 0x18);
    ObjectAnim(0xA27A, 5);
    for (int n = 0xFA; n; ) {
        b = rd32(me + B_SLOT);
        for (uint32_t at = b + BEAM_AT; at < b + BEAM_AT + 0x10; at += 4)
            BonusSpark(at);
        if (!--n || ObjectStep())
            break;
    }
    do {
        Yield();
        b = rd32(me + B_SLOT);
    } while (rd32(b + BEAM_AT) | rd32(b + BEAM_AT + 4) | rd32(b + BEAM_AT + 8) | rd32(b + BEAM_AT + 0xC));
    wr8(b, 0);
    ObjectExit();
}

/* $A054: a bolt of path 6's bonus, from its player's x and y + 1, at OBJ_DX's
   whole pixels a frame, flickering through frames $1313..$1315, its place the
   Beams pair at B_SLOT, for 10 frames or until it leaves the screen. */
static void TaskBonusBolt(void)
{
    uint32_t me = CurrentTask, p = rd32(me + OBJ_RECORD);
    wr16(me + OBJ_X, rd16(p + P_X));
    wr16(me + OBJ_Y, (uint16_t)(rd16(p + P_Y) + 1));
    for (int n = 0xA; n; n--) {
        uint16_t f;
        while (!(f = (uint16_t)(RandomNext() & 3)))
            ;
        wr16(me + OBJ_FRAME, (uint16_t)(0x1312 + f));
        wr16(me + OBJ_X, (uint16_t)(ObjX() + rd16(me + OBJ_DX)));
        uint32_t at = rd32(me + B_SLOT);
        if (rd16(me + OBJ_X) >= 0x100 || rd16(me + OBJ_Y) >= 0xE0)
            break;
        wr16(at, rd16(me + OBJ_X));
        wr16(at + 2, rd16(me + OBJ_Y));
        if (ObjectStep())
            break;
    }
    wr32(rd32(me + B_SLOT), 0);
    ObjectExit();
}

/* $A02A: to its player's x, facing it, 8 pixels a frame that way; where it
   already is, as it was. */
static void BoltAim(void)
{
    uint32_t me = CurrentTask;
    int16_t d = (int16_t)(rd16(rd32(me + OBJ_RECORD) + P_X) - rd16(me + OBJ_X));
    if (!d)
        return;
    wr16(me + OBJ_X, rd16(rd32(me + OBJ_RECORD) + P_X));
    wr16(me + OBJ_DX, (uint16_t)(d < 0 ? -8 : 8));
    wr8(me + OBJ_FLAGS, d < 0 ? 0 : 1);
}

/* $9FF8: a bolt into the Beams pair at at, if it's free, aimed as its
   spawner is; then 3 ticks. */
static void BonusBolt(uint32_t at)
{
    uint32_t me = CurrentTask;
    if (!rd32(at)) {
        uint32_t s = ObjectSpawnChild(TaskBonusBolt);
        BoltAim();
        wr16(s + OBJ_DX, rd16(me + OBJ_DX));
        wr8(s + OBJ_FLAGS, rd8(me + OBJ_FLAGS));
        wr32(s + B_SLOT, at);
        wr16(at, (uint16_t)(rd16(at) - 1));
    }
    WaitTicks(3);
}

/* $9F94: path 6's bonus. Taken, it follows its player's x, a bolt into
   each free one of its four Beams pairs every 3 ticks, $28 rounds of them
   with a frame after each, until the level is over or a tick is skipped
   ($5158's flags: the count past the frame); it waits until all four are
   clear. */
static void TaskBonus6(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x1311);
    BonusOut();
    if (ObjectExpired())
        ObjectExit();
    wr16(me + OBJ_DX, 0xFFF8);
    ObjFlags(0, 1);
    for (int n = 0x28; ; ) {
        uint32_t b = rd32(me + B_SLOT);
        for (uint32_t at = b + BEAM_AT; at < b + BEAM_AT + 0x10; at += 4)
            BonusBolt(at);
        if (rd8(LevelOver) || !--n)
            break;
        uint32_t until = rd32(TickCount) + 1;
        WaitFrame();
        if (rd32(TickCount) != until)
            break;
    }
    uint32_t b;
    do {
        Yield();
        b = rd32(me + B_SLOT);
    } while (rd32(b + BEAM_AT) | rd32(b + BEAM_AT + 4) | rd32(b + BEAM_AT + 8) | rd32(b + BEAM_AT + 0xC));
    wr8(b, 0);
    ObjectExit();
}

/* $9DDC: its place into its Beams entry, and a frame. */
static void BlastStep(void)
{
    uint32_t b = rd32(CurrentTask + B_SLOT);
    wr16(b + BEAM_AT, (uint16_t)ObjX());
    wr16(b + BEAM_AT + 2, (uint16_t)ObjY());
    ObjectStep();
}

/* $9D72: taken, a blast $30 either way from the cell above, sound 8, 10
   flashes of two frames ($9DD2: 5 steps each). */
static void TaskBonusBlast(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_FRAME, 0x1309);
    BonusOut();
    if (ObjectExpired())
        ObjectExit();
    uint32_t b = rd32(me + B_SLOT);
    wr16(b + BEAM_W, 0x30);
    wr16(b + BEAM_H, 0x30);
    wr16(me + OBJ_Y, (uint16_t)((ObjY() - 1) & 0xFFF0));
    wr8(me + OBJ_FRAME, 0x13);
    PlaySfx(8);
    for (int n = 0xA; n; n--)
        for (uint8_t f = 0x18; f <= 0x19; f++) {
            wr8(me + OBJ_FRAME + 1, f);
            for (int k = 0; k < 5; k++)
                BlastStep();
        }
    wr8(rd32(me + B_SLOT), 0);
    ObjectExit();
}

/* $A622: a player within $A, 8 takes it: its points ($16C), sound $A, and
   it expires. */
static void PointsTaken(void)
{
    uint32_t p = PlayerNear(0xA, 8);
    if (!p)
        return;
    wr32(CurrentTask + OBJ_RECORD, p);
    ScorePopup(rd16(CurrentTask + B_SLOT));
    PlaySfx(0xA);
    wr16(CurrentTask + OBJ_WATCHED, (uint16_t)(rd16(CurrentTask + OBJ_WATCHED) - 1));
}

/* $A5AC: what a beam's enemy leaves: 500, 1000, 2000, 3000, then 4000
   points ($A644), rising, then settling onto the floor until taken. */
void TaskBonusPoints(void)
{
    uint32_t me = CurrentTask;
    wr16(BonusesOut, (uint16_t)(rd16(BonusesOut) + 1));
    ObjectWatch(ShotEpoch);
    uint16_t n = rd16(PointsCount);
    if (n < 4)
        wr16(PointsCount, (uint16_t)(n + 1));
    wr16(me + B_SLOT, rd16(0xA644 + n * 2u));
    wr8(me + OBJ_FRAME + 1, (uint8_t)(n + 7));
    wr8(me + OBJ_FRAME, 0x10);
    for (int16_t k = 0x10; k; k--) {
        wr16(me + OBJ_Y, (uint16_t)(ObjY() - (k >> 2)));
        PointsTaken();
        ObjectStep();
    }
    do {
        PointsTaken();
        if (!FloorBit((int16_t)(ObjY() + 0x10), (int16_t)(ObjX() >> 4), 0xA60C))
            wr16(me + OBJ_Y, (uint16_t)(ObjY() + 1));
    } while (!ObjectStep());
    wr16(BonusesOut, (uint16_t)(rd16(BonusesOut) - 1));
    ObjectExit();
}

/* $A4AC: what an enemy smashed while the hurry is paused leaves: an EXTRA
   letter (frame $1005 on), a random one, the next every $50 frames, the
   last 8 of them blinking. It rises, then settles onto the floor until
   taken or the shot epoch moves on. */
#define X_TICKS 0x16C  /* frames to the next letter */
#define X_LETTER 0x16E /* 0..4, E X T R A */

/* $A52A */
static void ExtraShow(void)
{
    uint32_t me = CurrentTask;
    wr16(me + X_TICKS, (uint16_t)(rd16(me + X_TICKS) - 1));
    if (!rd16(me + X_TICKS)) {
        wr16(me + X_TICKS, 0x50);
        wr16(me + X_LETTER, (uint16_t)(rd16(me + X_LETTER) + 1));
        if (rd16(me + X_LETTER) >= 5)
            wr16(me + X_LETTER, 0);
    }
    ObjFlags(0, 1);
    wr8(me + OBJ_FRAME + 1, rd8(me + X_LETTER + 1));
    uint16_t t = rd16(me + X_TICKS);
    if (t < 8) {
        wr8(me + OBJ_FRAME + 1, 6);
        if (t < 4)
            ObjFlags(1, 0);
    }
}

/* $A570: a player within $A, 8 takes it: the letter into the record's
   EXTRA, all five ends the enemies; 500 points, sound $A. */
static int ExtraTaken(void)
{
    uint32_t me = CurrentTask, p = PlayerNear(0xA, 8);
    if (!p)
        return 0;
    wr32(me + OBJ_RECORD, p);
    wr8(p + P_EXTRA, (uint8_t)(rd8(p + P_EXTRA) | 1u << (rd16(me + X_LETTER) & 7)));
    if (rd8(p + P_EXTRA) == 0x1F) {
        wr16(EnemyEpoch, (uint16_t)(rd16(EnemyEpoch) + 1));
        wr8(Vars + 0x3522, 0xFF); /* meaning unknown */
    }
    ScorePopup(0x1F4);
    PlaySfx(0xA);
    return 1;
}

static void TaskBonusExtra(void)
{
    uint32_t me = CurrentTask;
    wr16(BonusesOut, (uint16_t)(rd16(BonusesOut) + 1));
    ObjectWatch(ShotEpoch);
    WaitTicks(0xA);
    wr16(me + X_TICKS, 0x50);
    wr16(me + X_LETTER, (uint16_t)((uint16_t)(RandomNext() >> 16) % 5));
    wr16(me + OBJ_FRAME, 0x1005);
    PlaySfx(6);
    for (int16_t n = 0x10; n; n--) {
        wr16(me + OBJ_Y, (uint16_t)(ObjY() - (n >> 2)));
        ObjectStep();
    }
    while (!ExtraTaken()) {
        if (!FloorBit((int16_t)(ObjY() + 0x10), (int16_t)(ObjX() >> 4), 0xA512))
            wr16(me + OBJ_Y, (uint16_t)(ObjY() + 1));
        ExtraShow();
        if (ObjectStep())
            break;
    }
    wr16(BonusesOut, (uint16_t)(rd16(BonusesOut) - 1));
    ObjectExit();
}

/* The bonus an enemy leaves, by the code address in its +$158. */
TaskFn BonusTask(uint32_t addr)
{
    switch (addr) {
    case 0x9DF0: return TaskBonusBeam;
    case 0x9D72: return TaskBonusBlast;
    case 0x9E9C: return TaskBonusBall;
    case 0xA31E: return TaskBonusSpread;
    case 0xA0B6: return TaskBonus4;
    case 0xA4AC: return TaskBonusExtra;
    case 0xA20E: return TaskBonus5;
    case 0x9F94: return TaskBonus6;
    }
    Untranslated("bonus", addr);
    return 0;
}
