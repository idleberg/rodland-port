#include "core.h"

/* Enemies ($82BE), as far as master1 runs them: appearing, walking the
   floors, climbing ladders, turning at cell centres, looking out for a
   player (each kind its own way) and touching one. The attack and charge
   states (7, 8) are entered but stop when they run, as do the other
   states and the rods, lifts and freezes. */

#define E_SPEED 0x132   /* word, 16ths of a pixel a frame */
#define E_STATE 0x134
#define E_TIMER 0x136   /* frames to the next turn check */
#define E_CHARGE 0x138  /* frames to a speed-up check */
#define E_WAIT 0x13A    /* frames before $8FAE's checks */
#define E_DIR 0x13C     /* 0 left, 1 up, 2 right, 3 down */
#define E_BLOCKED 0x13D /* a direction not to take, $FF none */
#define E_TARGET 0x160  /* the player record it goes for */
#define E_FALLING 0x168

#define Trails (Vars + 0x15DE) /* a byte a map cell: the way the last enemy left it */
#define Freeze (Vars + 0x1884) /* word */
#define Beams (Vars + 0x1842)  /* two, $1A apart */

static uint8_t Kind(void) { return rd8(CurrentTask + OBJ_FRAME); } /* its bank */

/* $B3EE: the other player instead, if that one's in. */
static uint32_t PlayerOther(uint32_t p)
{
    uint32_t q = p == Player1 ? Player2 : Player1;
    return rd8(q) ? q : p;
}

/* $B3D8: player 1 if in, else 2; the other one half the time. */
static uint32_t PlayerPick(void)
{
    uint32_t p = rd8(Player1) ? Player1 : Player2;
    return RandomNext() & 0x80 ? p : PlayerOther(p);
}

/* $8B9C: random below ($3C - level) * 8, plus that. divu.w overflows on most
   randoms and leaves d0 as it was. */
static void EnemyChargeTimer(void)
{
    uint16_t d = (uint16_t)((0x3C - rd16(LevelIndex)) * 8);
    uint32_t r = RandomNext();
    if (r / d <= 0xFFFF)
        r = (r % d) << 16 | (r / d);
    wr16(CurrentTask + E_CHARGE, (uint16_t)((r >> 16) + d));
}

/* $8BB4 */
static void EnemyWaitTimer(void)
{
    uint16_t t = (uint16_t)((0x32 - rd16(LevelIndex)) * 2);
    if (!rd8(DemoMode))
        t = (uint16_t)(t + (RandomNext() & 0x7F));
    wr16(CurrentTask + E_WAIT, t);
}

/* $A798: the puff it appears in, $18 frames in bank $12, then up a pixel. */
static void EnemyAppear(void)
{
    uint8_t bank = Kind();
    wr8(CurrentTask + OBJ_FRAME, 0x12);
    ObjectAnim(0xA7E4, 8);
    for (int n = 0x18; n; n--) {
        if (rd16(CurrentTask + E_STATE) == 4)
            Untranslated("EnemyAppear held", 0xA7B8);
        if (ObjectStep())
            break;
    }
    wr8(CurrentTask + OBJ_FRAME, bank);
    wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() - 1));
}

/* $8D22: frozen enemies change bank; otherwise its own. */
static void EnemyLook(void)
{
    if (rd16(Freeze))
        Untranslated("EnemyLook frozen", 0x8D28);
    if (rd8(CurrentTask + OBJ_KIND) != Kind())
        Untranslated("EnemyLook back", 0x8D64);
}

/* Goes to state s for t frames; the checks return it as "took the
   frame". */
static int EnemyState(uint16_t s, uint16_t t)
{
    wr16(CurrentTask + E_TIMER, t);
    wr16(CurrentTask + E_STATE, s);
    return 1;
}

/* |a - b| as the original's sub.w, bpl, neg.w leaves it, unsigned. */
static uint16_t Dist(uint16_t a, uint16_t b)
{
    int16_t d = (int16_t)(a - b);
    return (uint16_t)(d < 0 ? -d : d);
}

/* $8EF0: the first player record with P_HIT set whose P_X, P_Y are within
   dx, dy of the object; 0 for none. */
static uint32_t PlayerTouching(uint16_t dx, uint16_t dy)
{
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p + P_HIT) && Dist((uint16_t)ObjY(), rd16(p + P_Y)) < dy && Dist((uint16_t)ObjX(), rd16(p + P_X)) < dx)
            return p;
    return 0;
}

/* $8EBC: a player it touches dies; the enemy goes to state 6 with that
   player, unless it's in state 4 or 5. Nonzero if it did. */
static int EnemyTouch(void)
{
    uint32_t p = PlayerTouching(0xE, 0xC);
    if (!p)
        return 0;
    wr8(p + P_DYING, 0xFF);
    uint16_t s = rd16(CurrentTask + E_STATE);
    if (s == 5 || s == 4)
        return 0;
    wr32(CurrentTask + OBJ_RECORD, p);
    return EnemyState(6, 0x54);
}

/* $8D6C, $8CA4, $8EBC, $8C72: a rod's beam, a player holding it, a player
   it touches, a player carrying it. Nonzero if one of them took the frame.
   All but the touch stop: none in these frames. */
static int EnemyHits(int touch)
{
    for (uint32_t b = Beams; b <= Beams + 0x1A; b += 0x1A)
        if (rd8(b))
            Untranslated("EnemyHits beam", 0x8E2A);
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p) && rd32(p + P_HOLD))
            Untranslated("EnemyHits held", 0x8DAE);
    if (touch && EnemyTouch())
        return 1;
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p) && rd8(p + P_FLAG2))
            Untranslated("EnemyHits carried", 0x8DF0);
    return 0;
}

/* $8C04, $8E70 */
static void EnemyLifts(void)
{
    wr8(CurrentTask + OBJ_ON_LIFT, 0);
    if (rd8(Lifts) || rd8(Lifts + 6))
        Untranslated("EnemyLifts", 0x8E88);
}

/* $8BD2: a pixel down where there's no floor under it. */
static int EnemyFall(void)
{
    wr8(CurrentTask + E_FALLING, 0);
    if (rd8(CurrentTask + OBJ_ON_LIFT) || ObjY() >= 0xC0)
        return 0;
    if (!FloorNear(0, 0xF) && FloorLadderNear(0, 0x10))
        return 0;
    wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() + 1));
    wr8(CurrentTask + E_FALLING, 0xFF);
    return 1;
}

/* p's x less the object's, from where it faces: negative (as unsigned,
   large) behind it. */
static uint16_t Ahead(uint32_t p)
{
    uint16_t d = (uint16_t)(rd16(p + P_X) - (uint16_t)ObjX());
    return rd8(CurrentTask + OBJ_FLAGS) & 1 ? d : (uint16_t)-d;
}

/* $90DE: hittable, above it, within $20 either side. */
static int SeenAbove(uint32_t p)
{
    return rd8(p + P_HIT) && (int16_t)rd16(p + P_Y) < ObjY() && Dist(rd16(p + P_X), (uint16_t)ObjX()) <= 0x20;
}

/* $9104: hittable, level or below, $20..$40 ahead. */
static int SeenAheadBelow(uint32_t p)
{
    uint16_t d = Ahead(p);
    return rd8(p + P_HIT) && (int16_t)rd16(p + P_Y) >= ObjY() && d <= 0x40 && d >= 0x20;
}

/* $9136: hittable, level, within $40 ahead. */
static int SeenLevel(uint32_t p) { return rd8(p + P_HIT) && rd16(p + P_Y) == (uint16_t)ObjY() && Ahead(p) <= 0x40; }

/* $9160: no shot out, hittable, level, within $80 ahead. */
static int SeenFar(uint32_t p) { return !rd32(Shot) && rd8(p + P_HIT) && rd16(p + P_Y) == (uint16_t)ObjY() && Ahead(p) <= 0x80; }

/* $90D0: player 1, then player 2 (records in or not). */
static int SeenBy(int (*seen)(uint32_t p)) { return seen(Player1) || seen(Player2); }

/* $8FAE: counts E_WAIT down; once it's out, each kind looks for a player
   its own way and goes to state 7 (an attack) on one. Nonzero if it did. */
static int EnemyWaitTick(void)
{
    uint16_t t = rd16(CurrentTask + E_WAIT);
    if (t) {
        wr16(CurrentTask + E_WAIT, (uint16_t)(t - 1));
        return 0;
    }
    switch (Kind()) {
    case 0xA: return SeenBy(SeenAbove) && EnemyState(7, 0x32);
    case 3: return SeenBy(SeenAheadBelow) && EnemyState(7, 0x32);
    case 0xD:
        if (!SeenBy(SeenFar))
            return 0;
        wr8(Shot, 0xFF);
        return EnemyState(7, 0x96);
    case 7:
    case 0xE: return SeenBy(SeenLevel) && EnemyState(7, 0x64);
    case 2: { /* $90A4 */
        if (rd16(LevelIndex) < 2)
            return 0;
        wr16(CurrentTask + E_WAIT, 0x64);
        int16_t n = (int16_t)(rd16(EnemiesLeft) + rd16(Vars + 0x15D6) - 6);
        return n < 0 && EnemyState(7, 0x74);
    }
    case 8: { /* $904C: faces its player, then heads up or down to it */
        wr16(CurrentTask + E_WAIT, 0x64);
        wr32(CurrentTask + 0x12E, 0);
        uint32_t p = rd32(CurrentTask + E_TARGET);
        ObjFlags(0, 1);
        if ((int16_t)rd16(p + P_X) > ObjX())
            ObjFlags(1, 0);
        int16_t py = (int16_t)rd16(p + P_Y);
        if (py == ObjY())
            return 0;
        wr32(CurrentTask + 0x16C, py > ObjY() ? 0x1000 : (uint32_t)-0x1000);
        return EnemyState(7, 0x64);
    }
    default: return 0;
    }
}

/* $9192: below speed $18, counts E_CHARGE down (not for the last enemy);
   once it's out, below speed $10, some kinds charge (state 8). Kind $D
   instead turns to a shot near it. Nonzero if it did. */
static int EnemyChargeTick(void)
{
    if (Kind() == 0xD) { /* $91FE */
        uint32_t s = rd32(Shot);
        if (!s || Dist((uint16_t)s, (uint16_t)ObjY()) >= 0xC || Dist((uint16_t)(s >> 16), (uint16_t)ObjX()) >= 0xC)
            return 0;
        ObjFlags(0, 1);
        if ((int16_t)rd16(Vars + 0x18A2) >= 0)
            ObjFlags(1, 0);
        return EnemyState(8, 0x64);
    }
    uint16_t speed = rd16(CurrentTask + E_SPEED);
    if (speed >= 0x18)
        return 0;
    if (rd16(EnemiesLeft) != 1) {
        wr16(CurrentTask + E_CHARGE, (uint16_t)(rd16(CurrentTask + E_CHARGE) - 1));
        if (rd16(CurrentTask + E_CHARGE) || speed >= 0x10)
            return 0;
    }
    switch (Kind()) {
    case 4: case 6: case 0xC: case 0xB: case 9: case 0xE: case 3: case 0xA: return EnemyState(8, 0x64);
    default: return 0;
    }
}

/* $93D4 (left), $9398 (right): along the floor, unless at the edge or the
   floor ends a cell that way. */
int EnemyGoAlong(int right)
{
    int16_t step = right ? 0x10 : -0x10;
    if (right ? ObjX() >= 0xF0 : ObjX() <= 0x10)
        return 0;
    if (!FloorNear(0, 0xF) && FloorNear(step, 0xF))
        return 0;
    wr8(CurrentTask + E_DIR, right ? 2 : 0);
    wr16(CurrentTask + E_STATE, 0);
    ObjFlags(right ? 1 : 0, right ? 0 : 1);
    wr16(CurrentTask + E_TIMER, 4);
    return 1;
}

/* $934C (up), $9372 (down): onto a ladder there, state 1 up or 2 down.
   Kind 8 doesn't climb. */
static int EnemyGoLadder(int down)
{
    if (Kind() == 8 || !LadderNear(0, down ? 0x10 : 0xF))
        return 0;
    wr8(CurrentTask + E_DIR, down ? 3 : 1);
    return EnemyState(down ? 2 : 1, 4);
}

/* $933A: dir 0 left, 1 up, 2 right, 3 down. */
static int EnemyGo(uint16_t dir)
{
    switch (dir & 3) {
    case 0: return EnemyGoAlong(0);
    case 1: return EnemyGoLadder(0);
    case 2: return EnemyGoAlong(1);
    default: return EnemyGoLadder(1);
    }
}

/* $9324: dir, unless blocked or back the way it came. */
static int EnemyTry(uint16_t dir)
{
    dir &= 3;
    if (dir == rd8(CurrentTask + E_BLOCKED) || dir == (rd8(CurrentTask + E_DIR) ^ 2))
        return 0;
    return EnemyGo(dir);
}

/* $9292: the four ways round from the one after trail, then back. Kinds 3
   and $B won't step off a floor's end; $F, 9 and $C won't climb away from
   their player. */
static void EnemyChooseDir(uint8_t trail)
{
    wr8(CurrentTask + E_BLOCKED, 0xFF);
    uint8_t k = Kind();
    if (k == 3 || k == 0xB) {
        if (!FloorNear(0x10, 0x10))
            wr8(CurrentTask + E_BLOCKED, 2);
        if (!FloorNear(-0x10, 0x10))
            wr8(CurrentTask + E_BLOCKED, 0);
    }
    if (k == 0xF || k == 9 || k == 0xC) {
        int16_t py = (int16_t)rd16(rd32(CurrentTask + E_TARGET) + P_Y);
        if (py != ObjY())
            wr8(CurrentTask + E_BLOCKED, py > ObjY() ? 1 : 3);
    }
    for (uint16_t i = 1; i <= 4; i++)
        if (EnemyTry((uint16_t)(trail + i)))
            return;
    EnemyGo(rd8(CurrentTask + E_DIR) ^ 2u);
}

/* $94FA: player 1's y, $30 higher for kind 3, $30 lower for kind $A. */
static int16_t EnemyTargetY(void)
{
    int16_t y = (int16_t)rd16(Player1 + P_Y);
    if (Kind() == 3)
        y = (int16_t)(y - 0x30);
    if (Kind() == 0xA)
        y = (int16_t)(y + 0x30);
    return y;
}

/* $940A: level with its player: kinds 7, 9, $F and 5 go along to it, the
   rest try towards it. Nonzero if it went. Kind $14, the frozen look, goes
   away from it; freezes stop before that. */
static int EnemyLevelWith(void)
{
    uint32_t p = rd32(CurrentTask + E_TARGET);
    if (rd16(p + P_Y) != (uint16_t)ObjY())
        return 0;
    int16_t px = (int16_t)rd16(p + P_X), x = ObjX();
    switch (Kind()) {
    case 7: case 9: case 0xF: case 5: return EnemyGoAlong(px > x);
    case 0x14: Untranslated("EnemyLevelWith frozen", 0x944C); return 0;
    default: return EnemyTry(px <= x ? 0 : 2);
    }
}

/* $9236: every 4 frames at a cell centre on a floor, a new way from the
   cell's trail, which it then leaves its own way in. */
static void EnemyTurn(void)
{
    int16_t t = (int16_t)(rd16(CurrentTask + E_TIMER) - 1);
    wr16(CurrentTask + E_TIMER, (uint16_t)t);
    if (t >= 0 || ObjY() & 0xF || !FloorNear(0, 0x10) || (ObjX() + 8) & 0xE)
        return;
    if (EnemyTargetY() < ObjY() && (rd8(Lifts) || rd8(Lifts + 6))) /* $9468: a lift up to it */
        Untranslated("EnemyTurn lift", 0x9476);
    if (EnemyLevelWith()) {
        /* $928C stores the direction through a0, meant to be the trail
           cell; here it's still FloorNear's FloorMap, so row 0's high byte
           takes it. */
        wr8(FloorMap, rd8(CurrentTask + E_DIR));
        return;
    }
    uint32_t cell = Trails + sext16((uint16_t)(((ObjX() + 8) >> 4) + ((ObjY() + 8) & 0xF0)));
    EnemyChooseDir(rd8(cell));
    wr8(cell, rd8(CurrentTask + E_DIR));
}

/* $83EE: state 0, along the floor at E_SPEED. */
static void EnemyWalk(void)
{
    EnemyLook();
    if (EnemyHits(1))
        return;
    EnemyLifts();
    if (EnemyFall()) { /* $8464: the falling frame; kind 8 flaps ($8478) */
        if (Kind() != 8) {
            ObjectAnimStop();
            wr8(CurrentTask + OBJ_FRAME + 1, 0xE);
        } else if (rd32(CurrentTask + OBJ_ANIM_START) != 0x84C0) {
            ObjectAnim(0x84C0, 2);
        }
        return;
    }
    if (EnemyWaitTick() || EnemyChargeTick())
        return;
    int32_t dx = (int32_t)((uint32_t)rd16(CurrentTask + E_SPEED) << 16) >> 4;
    if (!(rd8(CurrentTask + OBJ_FLAGS) & 1))
        dx = -dx;
    wr32(CurrentTask + OBJ_X, rd32(CurrentTask + OBJ_X) + (uint32_t)dx);
    if (rd32(CurrentTask + OBJ_ANIM_START) != 0x84C3)
        ObjectAnim(0x84C3, (uint16_t)((int16_t)(0x24 - rd16(CurrentTask + E_SPEED)) >> 2));
    EnemyTurn();
}

/* $84C8 (up), $8542 (down): states 1 and 2, along a ladder at E_SPEED,
   flipped every 4 pixels; off its end, back to walking, facing at
   random ($94E4). */
static void EnemyClimb(int down)
{
    EnemyLook();
    if (EnemyHits(1))
        return;
    wr8(CurrentTask + OBJ_ON_LIFT, 0);
    if (Kind() == 8 || !LadderNear(0, down ? 0x10 : 0xF)) {
        ObjFlags(0, 1);
        if (RandomNext() & 0x80)
            ObjFlags(1, 0);
        EnemyState(0, 4);
        return;
    }
    uint32_t dy = (uint32_t)rd16(CurrentTask + E_SPEED) << 16 >> 4;
    wr32(CurrentTask + OBJ_Y, rd32(CurrentTask + OBJ_Y) + (down ? dy : (uint32_t)-dy));
    ObjectAnimStop();
    wr8(CurrentTask + OBJ_FRAME + 1, 0xA);
    ObjFlags(0, 1);
    if ((ObjY() + 2) & 4)
        ObjFlags(1, 0);
    EnemyTurn();
}

/* $875A: state 6, after touching a player: stands with $879E's frames
   until E_TIMER runs out, then walks. */
static void EnemyGloat(void)
{
    EnemyLook();
    if (EnemyHits(0))
        return;
    EnemyLifts();
    EnemyFall();
    uint16_t t = rd16(CurrentTask + E_TIMER);
    wr16(CurrentTask + E_TIMER, (uint16_t)(t - 1));
    if (!t)
        EnemyState(0, 4);
    else if (rd32(CurrentTask + OBJ_ANIM_START) != 0x879E)
        ObjectAnim(0x879E, 7);
}

/* $8398 */
void EnemyThink(void)
{
    switch (rd16(CurrentTask + E_STATE)) {
    case 0: EnemyWalk(); break;
    case 1: EnemyClimb(0); break;
    case 2: EnemyClimb(1); break;
    case 6: EnemyGloat(); break;
    default: Untranslated("EnemyThink state", 0x83A4);
    }
}

/* $82BE: an enemy, by type; until InGame they all wait. */
void TaskEnemy(void)
{
    uint8_t type = Kind();
    wr8(CurrentTask + OBJ_KIND, type);
    if (type >= 0x16 && type <= 0x19)
        Untranslated("TaskEnemy type", 0x6106);
    ObjectWatch(EnemyEpoch);
    do
        Yield();
    while (!rd8(InGame));
    wr32(CurrentTask + E_TARGET, PlayerPick());
    EnemyChargeTimer();
    EnemyWaitTimer();
    WaitTicks((int16_t)((RandomNext() & 0x1F) + 1));
    wr16(CurrentTask + 0x140, 3);
    wr16(CurrentTask + E_SPEED, 0xA);
    wr16(CurrentTask + E_STATE, 0);
    wr16(CurrentTask + E_TIMER, 4);
    EnemyAppear();
    wr8(CurrentTask + E_DIR, rd8(CurrentTask + OBJ_FLAGS) & 1 ? 2 : 0);
    do {
        EnemyThink();
        int16_t x = ObjX(), y = ObjY();
        wr16(CurrentTask + OBJ_X, (uint16_t)(x < 8 ? 8 : x > 0xF8 ? 0xF8 : x));
        wr16(CurrentTask + OBJ_Y, (uint16_t)(y > 0xC0 ? 0xC0 : y));
        if (!rd8(DemoMode) && !rd8(TickCount + 3))
            wr32(CurrentTask + E_TARGET, PlayerOther(rd32(CurrentTask + E_TARGET)));
    } while (!ObjectStep());
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) - 1));
    ObjectExit();
}
