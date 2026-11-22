#include "core.h"

/* Enemies ($82BE), as far as master1 runs them: appearing, walking the
   floors, climbing ladders, turning at cell centres, looking out for a
   player (each kind its own way) and touching one, attacking (7) and
   charging (8). Some kinds' shots still stop when they run. */

#define E_SPEED 0x132   /* word, 16ths of a pixel a frame */
#define E_STATE 0x134
#define E_TIMER 0x136   /* frames to the next turn check */
#define E_CHARGE 0x138  /* frames to a speed-up check */
#define E_WAIT 0x13A    /* frames before $8FAE's checks */
#define E_DIR 0x13C     /* 0 left, 1 up, 2 right, 3 down */
#define E_BLOCKED 0x13D /* a direction not to take, $FF none */
#define E_TARGET 0x160  /* the player record it goes for */
#define E_FALLING 0x168
#define E_SWOOP 0x16C   /* kind 8: long, 16.16, its attack's pull up or down */
#define E_HITS 0x140    /* smashes left, 3 at the start */
#define E_BONUS OBJ_PATH /* +$158: the code of the bonus it leaves */

#define Trails (Vars + 0x15DE) /* a byte a map cell: the way the last enemy left it */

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

/* $A798: the puff it appears in, $18 frames in bank $12, then up a pixel;
   while caught (state 4, EnemyLook's puff), where the player carries it. */
static void EnemyAppear(void)
{
    uint8_t bank = Kind();
    wr8(CurrentTask + OBJ_FRAME, 0x12);
    ObjectAnim(0xA7E4, 8);
    for (int n = 0x18; n; n--) {
        if (rd16(CurrentTask + E_STATE) == 4) { /* $A7B8 */
            uint32_t p = LeftA4 = rd32(CurrentTask + OBJ_RECORD);
            if (rd32(p + P_CARRY)) {
                wr16(CurrentTask + OBJ_Y, rd16(p + P_CARRY + 2));
                wr16(CurrentTask + OBJ_X, rd16(p + P_CARRY));
            }
        }
        if (ObjectStep())
            break;
    }
    wr8(CurrentTask + OBJ_FRAME, bank);
    wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() - 1));
}

/* $8D22: the bank it should show, through the puff when it changes: $14
   while TaskFlowersAll pauses the hurry, $F (and speed $12) while the hurry
   freezes it, else its own kind. */
void EnemyLook(void)
{
    int hurry = rd16(HurryOn) != 0; /* a word: HurryOn or HurryPaused */
    int frozen = hurry && !rd8(HurryPaused);
    uint8_t bank = !hurry ? rd8(CurrentTask + OBJ_KIND) : frozen ? 0xF : 0x14;
    if (Kind() == bank)
        return;
    wr8(CurrentTask + OBJ_FRAME, bank);
    EnemyAppear();
    if (frozen)
        wr16(CurrentTask + E_SPEED, 0x12);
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

/* The player checks walk a4 over Player1 then Player2: it's left on the
   one that matched, else on Player2. */
static uint32_t LeftP(uint32_t p)
{
    LeftA4 = p == Player1 ? Player1 : Player2;
    return p;
}

/* $8EF0: the first player record with P_HIT set whose P_X, P_Y are within
   dx, dy of the object; 0 for none. */
uint32_t PlayerTouching(uint16_t dx, uint16_t dy)
{
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p + P_HIT) && Dist((uint16_t)ObjY(), rd16(p + P_Y)) < dy && Dist((uint16_t)ObjX(), rd16(p + P_X)) < dx)
            return LeftP(p);
    return LeftP(0);
}

/* $8F2E: the first player in within dx, dy of the object; 0 for none. */
uint32_t PlayerNear(uint16_t dx, uint16_t dy)
{
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p) && Dist((uint16_t)ObjY(), rd16(p + P_Y)) < dy && Dist((uint16_t)ObjX(), rd16(p + P_X)) < dx)
            return LeftP(p);
    return LeftP(0);
}

/* $8D90: the first player in whose rod is held (P_HOLD, x and y words)
   within dx, dy of the object; 0 for none. */
uint32_t PlayerHolding(uint16_t dx, uint16_t dy)
{
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p) && rd32(p + P_HOLD) && Dist((uint16_t)ObjY(), rd16(p + P_HOLD + 2)) < dy &&
            Dist((uint16_t)ObjX(), rd16(p + P_HOLD)) < dx)
            return LeftP(p);
    return LeftP(0);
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

static void TaskSmashPieces(void);

/* $8E1A: a place of a beam in use within its half width and height of the
   object; 0 for none. */
static uint32_t BeamOn(void)
{
    for (uint32_t b = Beams; b <= Beams + 0x1A; b += 0x1A) {
        if (!rd8(b))
            continue;
        for (uint32_t at = b + 0xA; at < b + 0x1A; at += 4)
            if (Dist((uint16_t)ObjX(), rd16(at)) < rd16(b + 6) && Dist((uint16_t)ObjY(), rd16(at + 2)) < rd16(b + 8))
                return at;
    }
    return 0;
}

/* $8D6C: a beam on it: the beam's place cleared, its pieces and a points
   bonus, and it expires. */
static int EnemyHitBeam(void)
{
    uint32_t at = BeamOn();
    if (!at)
        return 0;
    wr32(at, 0);
    ObjectAlloc(0, TaskSmashPieces);
    ObjectAlloc(0, TaskBonusPoints);
    wr16(CurrentTask + OBJ_WATCHED, (uint16_t)(rd16(CurrentTask + OBJ_WATCHED) - 1));
    wr16(CurrentTask + E_STATE, 0);
    return 1;
}

/* $8C7C, $8CFA: knocked away from player p, up 8 pixels: state $A. */
static int EnemyKnocked(uint32_t p)
{
    wr32(CurrentTask + OBJ_RECORD, p);
    wr16(CurrentTask + OBJ_DX, (int16_t)rd16(p + P_X) > ObjX() ? 0xFFFF : 1);
    wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() - 8));
    return EnemyState(0xA, 0x32);
}

/* $8F6A: the glow on a caught enemy, at P_CARRY until it's let go. */
static void TaskCaughtGlow(void)
{
    uint32_t me = CurrentTask;
    ObjectAnim(0x8FA4, 2);
    ObjFlags(2, 0);
    wr8(me + OBJ_FRAME, 0x12);
    wr16(me + TASK_PRIO, 0xFF);
    uint32_t at;
    while ((at = rd32((LeftA4 = rd32(me + OBJ_RECORD)) + P_CARRY)) != 0) {
        wr16(me + OBJ_Y, (uint16_t)at);
        wr16(me + OBJ_X, (uint16_t)(at >> 16));
        if (ObjectStep())
            break;
    }
    ObjectExit();
}

/* $8CA4: a rod tip on it: caught (state 4, 10 pixels towards the player,
   the hold now P_CARRY) if the player is within $38 across, else
   knocked away. */
static int EnemyHitHeld(void)
{
    uint32_t p = PlayerHolding(0x20, 0x10);
    if (!p)
        return 0;
    wr16(CurrentTask + E_CHARGE, 0x32);
    wr32(CurrentTask + OBJ_RECORD, p);
    if (Dist(rd16(p + P_X), (uint16_t)ObjX()) > 0x38)
        return EnemyKnocked(p);
    wr32(p + P_CARRY, rd32(p + P_HOLD));
    wr32(p + P_HOLD, 0);
    int16_t d = (int16_t)rd16(p + P_X) > ObjX() ? -0xA : 0xA;
    wr16(p + P_CARRY, (uint16_t)(rd16(p + P_CARRY) + d));
    wr16(CurrentTask + OBJ_X, (uint16_t)(ObjX() + d));
    ObjectAlloc(0, TaskCaughtGlow); /* $53EA */
    wr16(CurrentTask + E_STATE, 4);
    return 1;
}

/* $8DD2: the first player in whose swinging catch (P_FLAG2, P_CARRY) is
   within dx, dy of the object; 0 for none. */
static uint32_t PlayerSwinging(uint16_t dx, uint16_t dy)
{
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
        if (rd8(p) && rd8(p + P_FLAG2) && rd32(p + P_CARRY) && Dist((uint16_t)ObjY(), rd16(p + P_CARRY + 2)) < dy &&
            Dist((uint16_t)ObjX(), rd16(p + P_CARRY)) < dx)
            return LeftP(p);
    return LeftP(0);
}

/* $8C72: hit by a swung enemy: knocked away. */
static int EnemyHitSwung(void)
{
    uint32_t p = PlayerSwinging(0x20, 0x10);
    return p ? EnemyKnocked(p) : 0;
}

/* $8D6C, $8CA4, $8EBC, $8C72: a beam, a rod tip, a player it touches, a
   swung enemy. Nonzero if one of them took the frame. */
static int EnemyHits(int touch)
{
    return EnemyHitBeam() || EnemyHitHeld() || (touch && EnemyTouch()) || EnemyHitSwung();
}


/* $8C04 */
static void EnemyLifts(void) { ObjectOnLift(); }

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
        wr32(CurrentTask + E_SWOOP, py > ObjY() ? 0x1000 : (uint32_t)-0x1000);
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
   rest try towards it, but kind $14 (shown while the hurry is paused) tries
   away from it. Nonzero if it went. */
static int EnemyLevelWith(void)
{
    uint32_t p = rd32(CurrentTask + E_TARGET);
    if (rd16(p + P_Y) != (uint16_t)ObjY())
        return 0;
    int16_t px = (int16_t)rd16(p + P_X), x = ObjX();
    switch (Kind()) {
    case 7: case 9: case 0xF: case 5: return EnemyGoAlong(px > x);
    case 0x14: return EnemyTry(px >= x ? 0 : 2); /* $944C */
    default: return EnemyTry(px <= x ? 0 : 2);
    }
}

/* $9492: a lift in use whose top is at most $40 below the object, no
   farther across than down; 0 for none. */
static uint32_t LiftBelow(void)
{
    for (uint32_t l = Lifts; l <= Lifts + 6; l += 6) {
        if (!rd8(l))
            continue;
        uint16_t down = (uint16_t)(rd16(l + 4) - (uint16_t)ObjY());
        int16_t across = (int16_t)(rd16(l + 2) - (uint16_t)ObjX());
        if (down <= 0x40 && (across < 0 ? -across : across) <= (int16_t)down)
            return l;
    }
    return 0;
}

/* $9468: its target above it and a lift below: turns towards the lift
   if it's more than 16 pixels off. Nonzero if it turned. */
static int EnemyLiftChase(void)
{
    if (EnemyTargetY() >= ObjY())
        return 0;
    uint32_t l = LiftBelow();
    if (!l)
        return 0;
    int16_t d = (int16_t)(ObjX() - (int16_t)rd16(l + 2));
    return d <= -0x10 ? EnemyGoAlong(1) : d >= 0x10 ? EnemyGoAlong(0) : 0;
}

/* $9236: every 4 frames at a cell centre on a floor, a new way from the
   cell's trail, which it then leaves its own way in. */
static void EnemyTurn(void)
{
    int16_t t = (int16_t)(rd16(CurrentTask + E_TIMER) - 1);
    wr16(CurrentTask + E_TIMER, (uint16_t)t);
    if (t >= 0 || ObjY() & 0xF || !FloorNear(0, 0x10) || (ObjX() + 8) & 0xE)
        return;
    if (EnemyLiftChase() || EnemyLevelWith()) {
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

/* $848A: on a lift with its target not above it, it rides: kind $F walks on
   the spot, the rest stand (frame 3); 1 in 128 it faces the other way. */
static void EnemyRide(void)
{
    if (Kind() != 0xF) {
        ObjectAnimStop();
        wr8(CurrentTask + OBJ_FRAME + 1, 3);
    } else if (rd32(CurrentTask + OBJ_ANIM_START) != 0x84C3) {
        ObjectAnim(0x84C3, 2);
    }
    if (!(RandomNext() & 0x7F))
        wr8(CurrentTask + OBJ_FLAGS, rd8(CurrentTask + OBJ_FLAGS) ^ 1);
}

/* $83EE: state 0, along the floor at E_SPEED. */
static void EnemyWalk(void)
{
    EnemyLook();
    if (EnemyHits(1))
        return;
    if (ObjectOnLift() && (int16_t)(EnemyTargetY() - 0x10) <= ObjY()) { /* $840A */
        EnemyRide();
        return;
    }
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

/* $8616: state $A, knocked: slides away, flipping every 4 frames, for
   E_TIMER frames, then walks. */
static void EnemyKnockedBack(void)
{
    EnemyLook();
    if (EnemyHitBeam() || EnemyHitHeld())
        return;
    EnemyLifts();
    EnemyFall();
    ObjectAnimStop();
    wr8(CurrentTask + OBJ_FRAME + 1, 0xD);
    uint16_t t = rd16(CurrentTask + E_TIMER);
    wr16(CurrentTask + E_TIMER, (uint16_t)(t - 1));
    if (!t) {
        EnemyState(0, 4);
        return;
    }
    t--;
    if (!(t & 3))
        wr8(CurrentTask + OBJ_FLAGS, rd8(CurrentTask + OBJ_FLAGS) ^ 1);
    int16_t d = (int16_t)(t - 0x28);
    if (d < 0)
        return;
    if ((int16_t)rd16(CurrentTask + OBJ_DX) < 0)
        d = (int16_t)-d;
    wr16(CurrentTask + OBJ_X, (uint16_t)(ObjX() + d));
}

/* $9BA6: a smashed enemy's pieces: sound 5, then a lift's pieces. */
static void TaskSmashPieces(void)
{
    PlaySfx(5);
    TaskLiftPieces();
}

/* $870A: the last smash: its pieces and its bonus, 100 points, sound 5,
   and it expires. */
static void EnemyDie(uint32_t p)
{
    wr32(p + P_CARRY, 0);
    ObjectAlloc(0, TaskSmashPieces);
    ObjectAlloc(0, BonusTask(rd8(HurryPaused) ? 0xA4AC : rd32(CurrentTask + E_BONUS)));
    ScorePopup(0x64);
    PlaySfx(5);
    wr16(CurrentTask + OBJ_WATCHED, (uint16_t)(rd16(CurrentTask + OBJ_WATCHED) - 1));
}

/* $8670: state 4, caught: held at P_CARRY, facing the player; let go at
   the screen's edges or when the hold ends (state 3). A smash over a floor
   or ladder takes a hit: state 5, or the last one kills it. */
static void EnemyCaught(void)
{
    uint32_t me = CurrentTask;
    EnemyLook();
    ObjectAnimStop();
    wr8(me + OBJ_FRAME + 1, 0xB);
    uint32_t p = LeftA4 = rd32(me + OBJ_RECORD);
    if (rd32(p + P_CARRY)) {
        wr16(me + OBJ_Y, rd16(p + P_CARRY + 2));
        int16_t x = (int16_t)rd16(p + P_CARRY);
        wr16(me + OBJ_X, (uint16_t)x);
        if (x != (int16_t)rd16(p + P_X))
            ObjFlags(x < (int16_t)rd16(p + P_X) ? 1 : 0, x < (int16_t)rd16(p + P_X) ? 0 : 1);
        if (x > 1 && x < 0xFF) {
            if (!rd8(p + P_SMASH))
                return;
            wr8(p + P_SMASH, 0);
            if (FloorLadderNear(0, 0x14)) {
                wr16(me + E_HITS, (uint16_t)(rd16(me + E_HITS) - 1));
                if (!rd16(me + E_HITS)) {
                    EnemyDie(p);
                    return;
                }
                EnemyState(5, 7);
                ScorePopup(0x32);
                PlaySfx(1);
                return;
            }
        } else {
            wr16(me + OBJ_X, x <= 1 ? 1 : 0xFF);
            wr16(me + OBJ_Y, (uint16_t)(ObjY() - 0x20));
        }
    }
    wr32(p + P_CARRY, 0);
    EnemyState(3, 0x2C);
}

/* $85BC: state 3, dropped: stunned for E_TIMER frames, flipping ever
   slower, then walks. */
static void EnemyDropped(void)
{
    EnemyLook();
    if (EnemyHitBeam() || EnemyHitHeld() || EnemyHitSwung())
        return;
    EnemyLifts();
    EnemyFall();
    ObjectAnimStop();
    wr8(CurrentTask + OBJ_FRAME + 1, 0xD);
    uint16_t t = rd16(CurrentTask + E_TIMER);
    wr16(CurrentTask + E_TIMER, (uint16_t)(t - 1));
    if (!t) {
        EnemyState(0, 4);
        return;
    }
    t--;
    uint16_t d = (uint16_t)(t - (uint16_t)((int16_t)t >> 2));
    ObjFlags(d & 4 ? 0 : 1, d & 4 ? 1 : 0);
}

/* $953A: kind 3's throw, from 16 pixels ahead and 8 up: a pixel a frame
   sideways, rising at first, falling faster each frame up to $18000 and
   then straight down. A player it touches dies. Until off the bottom. */
static void TaskThrow(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(ShotEpoch);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0xFF);
    ObjectAnim(0x95C8, 3);
    uint32_t dx = rd8(me + OBJ_FLAGS) & 1 ? 0x10000u : 0xFFFF0000u;
    ObjFlags(0, 1);
    wr32(me + OBJ_DX, dx);
    wr32(me + OBJ_X, rd32(me + OBJ_X) + (dx << 4));
    wr32(me + OBJ_DY, 0xFFFE8000u);
    wr16(me + OBJ_Y, (uint16_t)(ObjY() - 8));
    do {
        uint32_t x = rd32(me + OBJ_DX), y = rd32(me + OBJ_DY) + 0x1000;
        if ((int32_t)y >= 0x18000)
            y = 0x18000, x = 0;
        wr32(me + OBJ_X, rd32(me + OBJ_X) + x);
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + y);
        wr32(me + OBJ_DX, x);
        wr32(me + OBJ_DY, y);
        uint32_t p = PlayerTouching(0xC, 0xC);
        if (p)
            wr8(p + P_DYING, 0xFF);
    } while (!ObjectStep() && (uint16_t)ObjY() < 0xE0);
    ObjectExit();
}

/* $95CC: kind $A's shot, from 16 pixels above it straight up, a pixel a
   frame and another while y's bit 4 is set, a player it touches dying,
   until it's past the top. */
static void TaskShotUp(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(ShotEpoch);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0xFF);
    wr16(me + OBJ_Y, (uint16_t)(ObjY() - 0x10));
    ObjectAnim(0x961E, 4);
    do {
        wr16(me + OBJ_Y, (uint16_t)(ObjY() - 1));
        if (rd8(me + OBJ_Y + 1) & 0x10)
            wr16(me + OBJ_Y, (uint16_t)(ObjY() - 1));
        uint32_t p = PlayerTouching(0xC, 0xC);
        if (p)
            wr8(p + P_DYING, 0xFF);
    } while (!ObjectStep() && ObjY() >= 0);
    ObjectExit();
}

#define BOOM_DDX 0x16C /* long, 16.16: kind $D's shot's dx step */
#define BOOM_DDY 0x170 /* long, 16.16: its dy step, turned at frame $32 */

/* $9622: kind $D's shot, a boomerang: out at 4 pixels a frame, slowed and
   turned back by BOOM_DDX; up at 1, pulled down, then up again from $32
   frames left. A player it touches dies. Shot holds its x, y and dx's top
   word for the kind's look. $64 frames. */
static void TaskBoomerang(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(ShotEpoch);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0xFF);
    ObjectAnim(0x96D4, 2);
    int right = rd8(me + OBJ_FLAGS) & 1;
    wr32(me + OBJ_DX, right ? 0x40000u : 0xFFFC0000u);
    wr32(me + BOOM_DDX, right ? 0xFFFFEC4Fu : 0x13B1u);
    wr32(me + OBJ_DY, 0xFFFF0000u);
    wr32(me + BOOM_DDY, 0xA3D);
    wr16(me + E_TIMER, 0x64);
    do {
        wr32(me + OBJ_DX, rd32(me + OBJ_DX) + rd32(me + BOOM_DDX));
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) + rd32(me + BOOM_DDY));
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + OBJ_DY));
        if (rd16(me + E_TIMER) == 0x32)
            wr32(me + BOOM_DDY, (uint32_t)-(int32_t)rd32(me + BOOM_DDY));
        uint32_t p = PlayerTouching(0xC, 0xC);
        if (p)
            wr8(p + P_DYING, 0xFF);
        wr16(Shot, rd16(me + OBJ_X));
        wr16(Shot + 2, rd16(me + OBJ_Y));
        wr16(Shot + 4, rd16(me + OBJ_DX));
        if (ObjectStep())
            break;
        wr16(me + E_TIMER, (uint16_t)(rd16(me + E_TIMER) - 1));
    } while (rd16(me + E_TIMER));
    wr32(Shot, 0);
    ObjectExit();
}

#define SHOT_OWNER 0x16C /* long: the enemy a reach comes from */
#define SHOT_TIP 0x170   /* long: the reach's tip, for its middle */
#define SHOT_LEFT 0x136  /* frames left */

/* $9802: the middle of kind 7's reach, halfway between the enemy and the
   tip, for $35 frames. */
static void TaskReachMiddle(void)
{
    uint32_t me = CurrentTask;
    ObjectAnimStop();
    wr8(me + OBJ_FRAME + 1, 0x14);
    wr16(me + SHOT_LEFT, 0x34);
    do {
        int16_t x = (int16_t)(rd16(rd32(me + SHOT_OWNER) + OBJ_X) + rd16(rd32(me + SHOT_TIP) + OBJ_X));
        wr16(me + OBJ_X, (uint16_t)(x >> 1));
        if (ObjectStep())
            break;
        wr16(me + SHOT_LEFT, (uint16_t)(rd16(me + SHOT_LEFT) - 1));
    } while ((int16_t)rd16(me + SHOT_LEFT) >= 0);
    ObjectExit();
}

/* $978A (kind 7), $9726 (kind $E): a reach out of the enemy on its facing
   side, out and back over len+1 frames: min(t, len - t) * mul + base
   pixels, at most cap. A player it touches dies. It watches the enemy's
   state, so it ends if the enemy is hit. */
static void Reach(uint16_t len, int mul, int16_t base, int16_t cap)
{
    uint32_t me = CurrentTask;
    wr16(me + SHOT_LEFT, len);
    do {
        uint16_t t = rd16(me + SHOT_LEFT), d = (uint16_t)(len - t);
        if (d >= t)
            d = t;
        int16_t off = (int16_t)(d * mul + base);
        if (off > cap)
            off = cap;
        if (!(rd8(me + OBJ_FLAGS) & 1))
            off = (int16_t)-off;
        wr16(me + OBJ_X, (uint16_t)(rd16(rd32(me + SHOT_OWNER) + OBJ_X) + off));
        uint32_t p = PlayerTouching(0xC, 0xC);
        if (p)
            wr8(p + P_DYING, 0xFF);
        if (ObjectStep())
            break;
        wr16(me + SHOT_LEFT, (uint16_t)(rd16(me + SHOT_LEFT) - 1));
    } while ((int16_t)rd16(me + SHOT_LEFT) >= 0);
    ObjectExit();
}

static void TaskReach7(void)
{
    uint32_t me = CurrentTask, mid = ObjectAlloc(0, TaskReachMiddle); /* $53EA */
    wr8(mid + OBJ_FLAGS, rd8(me + OBJ_FLAGS));
    wr32(mid + SHOT_OWNER, rd32(me + SHOT_OWNER));
    wr32(mid + SHOT_TIP, me);
    ObjectAnimStop();
    wr8(me + OBJ_FRAME + 1, 0x13);
    Reach(0x34, 4, 8, 0x40);
}

static void TaskReachE(void)
{
    ObjectAnim(0x9786, 0xC);
    Reach(0x54, 2, 0x10, 0x20);
}

/* $53EA, then the shot takes the enemy's flags. */
static uint32_t EnemyShoot(TaskFn fn)
{
    uint32_t o = ObjectAlloc(0, fn);
    wr8(o + OBJ_FLAGS, rd8(CurrentTask + OBJ_FLAGS));
    return o;
}

/* $88EC, $891A: a reach, tied to the enemy and watching its state. */
static void EnemyReach(TaskFn fn)
{
    uint32_t me = CurrentTask, o = EnemyShoot(fn);
    wr32(o + SHOT_OWNER, me);
    wr32(o + OBJ_WATCH, me + E_STATE);
    wr16(o + OBJ_WATCHED, rd16(me + E_STATE));
}

/* $8964: anim, unless it's already the one running. */
static void EnemyAnimOnce(uint32_t anim, uint16_t ticks)
{
    if (rd32(CurrentTask + OBJ_ANIM_START) != anim)
        ObjectAnim(anim, ticks);
}

/* $8342: TaskEnemy's loop, a frame at a time, kept on screen, until it's
   ended: one enemy fewer. */
static void EnemyRun(void)
{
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

/* $96DA: the enemy a kind 2 lets out: its kind, dropping (state 3) from 10
   pixels beside it, facing the other way. No epoch watch of its own, no
   wait for InGame, no puff. */
static void TaskEnemyLetOut(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_KIND, Kind());
    wr32(me + E_TARGET, PlayerPick());
    EnemyChargeTimer();
    EnemyWaitTimer();
    wr16(me + E_HITS, 3);
    wr16(me + E_SPEED, 0xA);
    wr16(me + E_STATE, 3);
    wr16(me + E_TIMER, 0x2C);
    uint8_t f = rd8(me + OBJ_FLAGS);
    wr8(me + OBJ_FLAGS, f ^ 1);
    wr8(me + E_DIR, f & 1 ? 0 : 2);
    wr16(me + OBJ_X, (uint16_t)(ObjX() + (f & 1 ? -10 : 10)));
    EnemyRun();
}

/* $87A2: state 7, attacking, each kind its own way, until E_TIMER runs
   out (or it's frozen, hit, on a lift or falling): then walks. */
static void EnemyAttack(void)
{
    uint32_t me = CurrentTask;
    if (rd16(HurryOn) /* or HurryPaused */)
        goto walk;
    if (EnemyHitBeam() || EnemyHitHeld() || EnemyTouch() || EnemyHitSwung())
        return;
    if (ObjectOnLift() || (Kind() != 8 && EnemyFall()))
        goto walk;
    uint16_t t = rd16(me + E_TIMER);
    wr16(me + E_TIMER, (uint16_t)(t - 1));
    if (!t)
        goto walk;
    t--;
    switch (Kind()) {
    case 2:
        if (t == 0x20) { /* $882E: one enemy more, leaving path 1's bonus */
            uint32_t o = EnemyShoot(TaskEnemyLetOut);
            wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) + 1));
            wr32(o + E_BONUS, 0x9E9C);
        }
        EnemyAnimOnce(0x8982, 6);
        return;
    case 3:
        if (t == 0xA)
            EnemyShoot(TaskThrow);
        EnemyAnimOnce(0x8992, 0xA);
        return;
    case 0xA:
        if (t == 0 || t == 8 || t == 0x10)
            EnemyShoot(TaskShotUp);
        EnemyAnimOnce(0x8997, 4);
        return;
    case 0xE:
        if (t == 0x54)
            EnemyReach(TaskReachE);
        EnemyAnimOnce(0x89AC, 4);
        return;
    case 7:
        if (t == 0x34)
            EnemyReach(TaskReach7);
        EnemyAnimOnce(0x89A1, 8);
        return;
    case 8: { /* $887A: a swoop, pulled towards its player and back from $10 left */
        if (t >= 0x52) {
            EnemyAnimOnce(0x89BC, 2);
            return;
        }
        if (t == 0x10)
            wr32(me + E_SWOOP, (uint32_t)-(int32_t)rd32(me + E_SWOOP));
        int32_t dy = (int32_t)(rd32(me + E_SWOOP) + rd32(me + OBJ_DY));
        if (dy > 0x10000)
            dy = 0x10000;
        else if (dy < -0x10000)
            dy = -0x10000;
        wr32(me + OBJ_DY, (uint32_t)dy);
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + (uint32_t)dy);
        wr32(me + OBJ_X, rd32(me + OBJ_X) + (rd8(me + OBJ_FLAGS) & 1 ? 0x8000u : 0xFFFF8000u));
        EnemyAnimOnce(0x89B9, 2);
        return;
    }
    case 0xD:
        if (t == 0x66)
            EnemyShoot(TaskBoomerang);
        EnemyAnimOnce(0x89B2, 8);
        return;
    }
walk:
    EnemyWaitTimer();
    EnemyState(0, 4);
}

/* $8738: state 5, after a smash: a player it touches dies; E_TIMER frames,
   then caught again. */
static void EnemySmashed(void)
{
    EnemyTouch();
    EnemyLook();
    ObjectAnimStop();
    wr8(CurrentTask + OBJ_FRAME + 1, 0xC);
    wr16(CurrentTask + E_TIMER, (uint16_t)(rd16(CurrentTask + E_TIMER) - 1));
    if (!rd16(CurrentTask + E_TIMER))
        wr16(CurrentTask + E_STATE, 4);
}

/* $9520: x kept within 8..$F8. */
static void EnemyClampX(void)
{
    int16_t x = ObjX();
    if (x <= 8)
        wr16(CurrentTask + OBJ_X, 8);
    else if (x >= 0xF8)
        wr16(CurrentTask + OBJ_X, 0xF8);
}

/* dx (16.16) added to x, negated when the mirror bit equals neg_on
   ($8A82: 1, $8AF0: 0). */
static void EnemyNudge(int32_t dx, int neg_on)
{
    uint32_t me = CurrentTask;
    if ((rd8(me + OBJ_FLAGS) & 1) == neg_on)
        dx = -dx;
    wr32(me + OBJ_X, rd32(me + OBJ_X) + (uint32_t)dx);
}

/* $8B30: back to walking, a little faster (at most $18, or $18 at once with
   one enemy left), and a new charge timer. */
static void EnemyChargeEnd(void)
{
    uint32_t me = CurrentTask;
    wr16(me + E_STATE, 0);
    wr16(me + E_TIMER, 4);
    uint16_t s = (uint16_t)(rd16(me + E_SPEED) + ((int16_t)rd16(LevelIndex) >> 3) + 3);
    wr16(me + E_SPEED, s > 0x18 || rd16(EnemiesLeft) == 1 ? 0x18 : s);
    EnemyChargeTimer();
}

/* $89C0: state 8, the charge, each kind its own way, until E_TIMER runs out
   (or the hurry-up): then walks. */
static void EnemyCharge(void)
{
    uint32_t me = CurrentTask;
    if (rd16(HurryOn)) {
        EnemyChargeEnd();
        return;
    }
    if (EnemyHits(1))
        return;
    ObjectOnLift();
    EnemyFall();
    uint16_t t = (uint16_t)(rd16(me + E_TIMER) - 1);
    wr16(me + E_TIMER, t);
    if (t == 0xFFFF) {
        EnemyChargeEnd();
        return;
    }
    uint8_t f;
    switch (Kind()) {
    case 4: EnemyAnimOnce(0x8B62, 7); return;
    case 0xE: EnemyAnimOnce(0x8B6B, 8); return;
    case 3: EnemyAnimOnce(0x8B76, 4); return;
    case 0xA: EnemyAnimOnce(0x8B7D, 6); return;
    case 0xC: EnemyAnimOnce(0x8B82, 0x14); return;
    case 0xD:
        if ((int16_t)(0x50 - t) < 0)
            EnemyNudge((int32_t)((uint32_t)(uint16_t)(t - 0x50) << 16) >> 3, 0);
        EnemyAnimOnce(0x8B87, 5);
        return;
    }
    ObjectAnimStop();
    switch (Kind()) {
    case 0xB: /* $8A46 */
        EnemyClampX();
        if (t >= 0x20) {
            f = t & 0x10 ? 5 : 6;
            break;
        }
        wr8(me + OBJ_X + 1, rd8(me + OBJ_X + 1) ^ 1); /* a pixel's shake */
        f = 7;
        if (t > 0x10)
            break;
        if (t == 0x10)
            wr16(me + OBJ_Y, (uint16_t)(rd16(me + OBJ_Y) - 8));
        wr8(me + OBJ_X + 1, rd8(me + OBJ_X + 1) ^ 1);
        f = 8;
        EnemyNudge((int32_t)((uint32_t)t << 16) >> 3, 1);
        break;
    case 6: /* $8A92 */
        f = t >= 0x32 ? (t > 0x46 ? 5 : 6) : t & 4 ? 7 : 8;
        break;
    case 9: /* $8AB4 */
        f = t >= 0x32 ? (t > 0x46 ? 5 : 6) : t & 8 ? 7 : 8;
        break;
    default:
        EnemyChargeEnd();
        return;
    }
    wr8(me + OBJ_FRAME + 1, f);
}

/* $8398 */
void EnemyThink(void)
{
    switch (rd16(CurrentTask + E_STATE)) {
    case 0: EnemyWalk(); break;
    case 1: EnemyClimb(0); break;
    case 2: EnemyClimb(1); break;
    case 4: EnemyCaught(); break;
    case 5: EnemySmashed(); break;
    case 6: EnemyGloat(); break;
    case 0xA: EnemyKnockedBack(); break;
    case 3: EnemyDropped(); break;
    case 7: EnemyAttack(); break;
    case 8: EnemyCharge(); break;
    }
}

/* The first boss stage's bosses (kind $16, $7B3A) and the minions they let
   out ($7EBA). A boss stands in one of six slots, three rows a side, and
   moves a row up or down into a free one. */
#define BossSlots (Vars + 0x1890)   /* a bit a free slot, $77 at the start */
#define BossBusy (Vars + 0x188C)    /* one boss at a time moves or lets out */
#define BossMinions (Vars + 0x15D8) /* minions out */
#define B_COOL 0x16E                /* boss: frames a rod hit is ignored */
#define M_DY 0x16C                  /* minion: long, 16.16 */
#define M_DY_END 0x170              /* kind $16: long, 16.16, where its arc out ends */
#define M_DX 0x170                  /* kind $17: long, 16.16, its dx */

/* Kind $16's, $17's, $18's and $1B's minions' frames: falling, hopping,
   knocked away; and their walk, ticks a frame ($7F78, $7FE0, $8176, $81C6). */
static const struct {
    uint8_t fall, hop, knocked;
    uint16_t ticks;
    uint32_t walk;
} MinionLooks[4] = {
    {6, 6, 7, 2, 0x802D}, {0x14, 0x14, 0x15, 4, 0x8032}, {0x13, 0x13, 0x14, 3, 0x8037}, {0x12, 0x15, 0x15, 3, 0x8028}};

/* A minion's row in MinionLooks: kinds $16..$18, then $1B (the last boss's
   shots, $6B18). */
static int MinionLook(void) { return Kind() == 0x1B ? 3 : Kind() - 0x16; }

/* +1 for the face, the sign of a step. */
static int16_t Facing(int16_t v) { return rd8(CurrentTask + OBJ_FLAGS) & 1 ? v : (int16_t)-v; }

static void ObjAddX(int16_t dx) { wr16(CurrentTask + OBJ_X, (uint16_t)(ObjX() + dx)); }
static void ObjAddY(int16_t dy) { wr16(CurrentTask + OBJ_Y, (uint16_t)(ObjY() + dy)); }

/* subq.w #1 on E_TIMER: nonzero while it hadn't run out (no borrow). */
static int TimerTick(void)
{
    uint16_t t = rd16(CurrentTask + E_TIMER);
    wr16(CurrentTask + E_TIMER, (uint16_t)(t - 1));
    return t != 0;
}

static void FrameSet(uint8_t f)
{
    ObjectAnimStop();
    wr8(CurrentTask + OBJ_FRAME + 1, f);
}

/* $7DEA: the boss's slot bit: its row ($30 pixels each) on its side. */
static uint8_t BossSlot(void)
{
    int16_t n = Facing(2);
    uint16_t y = (uint16_t)ObjY();
    int borrow;
    do {
        n++;
        borrow = y < 0x30;
        y = (uint16_t)(y - 0x30);
    } while (!borrow);
    return (uint8_t)(n & 7);
}

/* $7DC8 (below) and $7DA6 (above): an in player whose y + 8 is past the
   boss's; a4 left on the one checked last. */
static int BossPlayerPast(int below)
{
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN) {
        LeftA4 = p;
        int16_t py = (int16_t)(rd16(p + P_Y) + 8);
        if (rd8(p + P_HIT) && (below ? py > ObjY() : py < ObjY()))
            return 1;
    }
    return 0;
}

/* $7D2A: now and then a row up or down towards a player, into a free slot:
   state 1 (up) or 2 (down), $30 frames. */
static int BossMove(void)
{
    if (rd8(BossBusy) || RandomNext() & 0x1F)
        return 0;
    int down = (int8_t)RandomNext() < 0;
    if (!BossPlayerPast(down) || (down ? ObjY() >= 0xC8 : ObjY() <= 0x38))
        return 0;
    uint8_t from = BossSlot(), to = (uint8_t)((from + (down ? 1 : -1)) & 7);
    uint8_t slots = rd8(BossSlots);
    wr8(BossSlots, slots | 1 << to);
    if (slots & 1 << to)
        return 0;
    wr8(BossSlots, rd8(BossSlots) & ~(1 << from));
    wr8(BossBusy, 0xFF);
    wr16(CurrentTask + E_TIMER, 0x30);
    wr16(CurrentTask + E_STATE, down ? 2 : 1);
    return 1;
}

/* $7E04: now and then, while fewer than $B enemies and minions are out,
   state $D: it lets one out. */
static int BossLetOutCheck(void)
{
    if (rd8(BossBusy) || (int16_t)(rd16(EnemiesLeft) + rd16(BossMinions)) >= 0xB || RandomNext() & 0x3F)
        return 0;
    wr8(BossBusy, 0xFF);
    wr16(CurrentTask + E_TIMER, 0x20);
    wr16(CurrentTask + E_STATE, 0xD);
    return 1;
}

/* $BC28: the screen tinted white, fading back over $18 frames. */
void TaskFlash(void)
{
    wr16(FadeTint, 0x30);
    do {
        PaletteRefresh(); /* $BC5E */
        WaitFrame();
        wr16(FadeTint, (uint16_t)(rd16(FadeTint) - 2));
    } while ((int16_t)rd16(FadeTint) > 0);
    wr16(FadeTint, 0);
    PaletteRefresh();
    TaskExit(); /* $512E */
}

/* $76AE: the screen flashes white ($BC1A spawns the flash) and effect $C
   plays. Returns PlaySfx's d0. */
static uint16_t BossHitFlash(void)
{
    SpawnTaskVbl(0, 0x116, TaskFlash);
    return PlaySfx(0xC);
}

/* $7E38: a rod tip on it, unless one just was: knocked $10 back, 200
   points and state 3; the ninth hit 1000 and state 9. */
static int BossHit(void)
{
    uint32_t me = CurrentTask;
    if (rd16(me + B_COOL)) {
        wr16(me + B_COOL, (uint16_t)(rd16(me + B_COOL) - 1));
        return 0;
    }
    uint32_t p = PlayerHolding(0x30, 0x10);
    if (!p)
        return 0;
    wr32(me + OBJ_RECORD, p);
    BossHitFlash();
    wr16(me + B_COOL, 0xA);
    ObjectReappear();
    ObjAddX(Facing(-0x10));
    wr16(me + E_HITS, (uint16_t)(rd16(me + E_HITS) - 1));
    if (!rd16(me + E_HITS)) {
        ScorePopup(0x3E8);
        wr16(me + E_TIMER, 0x30);
        wr16(me + E_STATE, 9);
    } else {
        ScorePopup(0xC8);
        wr16(me + E_TIMER, 0x10);
        wr16(me + E_STATE, 3);
    }
    return 1;
}

/* $7EA6, $821C: a player it touches dies. */
static void BossTouch(uint16_t dx, uint16_t dy)
{
    uint32_t p = PlayerTouching(dx, dy);
    if (p) {
        wr32(CurrentTask + OBJ_RECORD, p);
        wr8(p + P_DYING, 0xFF);
    }
}

static void TaskBossMinion(void);

/* $7B9E */
static void BossThink(void)
{
    uint32_t me = CurrentTask;
    switch (rd16(me + E_STATE)) {
    case 0xB: /* $7BDC: still, then into the screen */
        if (BossHit() || BossLetOutCheck() || BossMove())
            return;
        BossTouch(0x30, 0x18);
        FrameSet(0);
        ObjectVanish();
        return;
    case 3: /* $7C00: knocked back */
        ObjectReappear();
        FrameSet(2);
        if (TimerTick())
            ObjAddX(Facing(1));
        else
            wr16(me + E_STATE, 0xB);
        return;
    case 2: /* $7C2E, $7C52: a row down or up */
    case 1: {
        int16_t dy = rd16(me + E_STATE) == 2 ? 1 : -1;
        ObjectReappear();
        FrameSet(0);
        if (TimerTick())
            ObjAddY(dy);
        else {
            wr8(BossBusy, 0);
            wr16(me + E_STATE, 0xB);
        }
        return;
    }
    case 9: /* $7C76: beaten, backing off a step every $10 frames */
        ObjectReappear();
        FrameSet(2);
        if (!TimerTick()) {
            wr8(BossSlots, rd8(BossSlots) & ~(1 << BossSlot()));
            wr16(me + OBJ_WATCHED, (uint16_t)(rd16(me + OBJ_WATCHED) - 1)); /* $50E6 */
        } else if (!(rd16(me + E_TIMER) & 0xF))
            ObjAddX(Facing(-0x10));
        return;
    case 0xE: /* $7CB0: in from the side */
        FrameSet(0);
        if (TimerTick())
            ObjAddX(Facing(1));
        else
            wr16(me + E_STATE, 0xB);
        return;
    case 0xD: /* $7CD8: lets out a minion at $1E, another at $C if few are left */
        if (BossHit()) {
            wr8(BossBusy, 0);
            return;
        }
        if (!TimerTick()) {
            wr16(me + E_STATE, 0xB);
            wr8(BossBusy, 0);
            return;
        }
        ObjectReappear();
        FrameSet(1);
        uint16_t t = rd16(me + E_TIMER);
        if (t == 0x1E || (rd16(EnemiesLeft) <= 2 && t == 0xC)) {
            uint32_t m = ObjectAlloc(0, TaskBossMinion); /* $53EA */
            wr8(m + OBJ_FLAGS, rd8(me + OBJ_FLAGS));
        }
        return;
    }
}

/* $7B3A: a boss: after a wait by its height, in from the side $40 pixels,
   then nine rod hits. */
static void TaskBoss16(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(EnemyEpoch);
    do
        Yield();
    while (!rd8(InGame));
    wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 2);
    wr16(me + TASK_PRIO, 0);
    WaitTicks((int16_t)rd16(me + OBJ_Y) >> 1);
    ObjAddY(-8);
    wr16(me + E_TIMER, 0x40);
    ObjAddX(Facing(-0x40));
    wr16(me + E_HITS, 9);
    wr16(me + B_COOL, 0);
    wr16(me + E_STATE, 0xE);
    do
        BossThink();
    while (!ObjectStep());
    wr8(BossBusy, 0);
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) - 1));
    ObjectExit();
}

/* $8230: a rod tip on it: 100 points, it turns from the player and is
   knocked up (state 9). Only M_DY's top word is cleared. */
static int MinionCaught(void)
{
    uint32_t me = CurrentTask, p = PlayerHolding(0x10, 0xC);
    if (!p)
        return 0;
    wr32(me + OBJ_RECORD, p);
    ScorePopup(0x64);
    ObjFlags(0, 1);
    if ((int16_t)rd16(p + P_X) > ObjX())
        ObjFlags(1, 0);
    ObjAddY(-8);
    wr16(me + E_TIMER, 0x1E);
    wr16(me + M_DY, 0);
    wr16(me + E_STATE, 9);
    return 1;
}

static void AddY32(int32_t dy) { wr32(CurrentTask + OBJ_Y, rd32(CurrentTask + OBJ_Y) + (uint32_t)dy); }

/* $80AC: kind $17's drop from the spout, up to 2 pixels a frame, turning
   about every 8 frames; from $C8 down, a hop (state 1). */
static void MinionDrop(void)
{
    uint32_t me = CurrentTask;
    if (ObjY() >= 0xC8) {
        wr32(me + M_DY, 0xFFFEE000u);
        wr16(me + E_STATE, 1);
        return;
    }
    int32_t dy = (int32_t)rd32(me + M_DY) + 0xC00;
    wr32(me + M_DY, (uint32_t)dy);
    AddY32(dy > 0x20000 ? 0x20000 : dy);
    FrameSet(0x14);
    wr16(me + E_TIMER, (uint16_t)(rd16(me + E_TIMER) + 1));
    if (!(rd16(me + E_TIMER) & 7))
        wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) ^ 1);
    wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + M_DX));
}

/* $8128: kind $18's drop from the boss, as kind $17's but straight down. */
static void Minion18Drop(void)
{
    uint32_t me = CurrentTask;
    if (ObjY() >= 0xC8) {
        wr32(me + M_DY, 0xFFFEE000u);
        wr16(me + E_STATE, 1);
        return;
    }
    int32_t dy = (int32_t)rd32(me + M_DY) + 0xC00;
    wr32(me + M_DY, (uint32_t)dy);
    AddY32(dy > 0x20000 ? 0x20000 : dy);
    wr8(me + OBJ_FRAME + 1, 0x13); /* no ObjectAnimStop here */
}

/* $80F4: kind $1B's shot along the dx, dy its hand gave it until the floor,
   frames $16 and $17 by turns, then a hop. */
static void Minion1BDrop(void)
{
    uint32_t me = CurrentTask;
    if (ObjY() >= 0xC8) { /* $8094 */
        wr32(me + M_DY, 0xFFFEE000u);
        wr16(me + E_STATE, 1);
        return;
    }
    FrameSet(0x16);
    wr16(me + E_TIMER, (uint16_t)(rd16(me + E_TIMER) + 1));
    if (!(rd8(me + E_TIMER + 1) & 4))
        wr8(me + OBJ_FRAME + 1, 0x17);
    wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
    wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + OBJ_DY));
}

/* $7F30. Kinds other than $16 to $18 and $1B stop in TaskBossMinion first. */
static void MinionThink(void)
{
    uint32_t me = CurrentTask;
    int k = MinionLook();
    int32_t dy;
    switch (rd16(me + E_STATE)) {
    case 0: /* $7F56: walking; kind $16 now and then hops between $50 and $B0 */
        if (MinionCaught())
            return;
        BossTouch(0xC, 0xC);
        ObjAddY(-8); /* $82AC */
        int falling = EnemyFall();
        ObjAddY(8);
        if (falling) {
            FrameSet(MinionLooks[k].fall);
            return;
        }
        if (!k && ObjX() >= 0x50 && ObjX() < 0xB0 && !(RandomNext() & 0xFF)) { /* $8270 */
            wr32(me + M_DY, 0xFFFCC000u);
            wr16(me + E_TIMER, 0x10);
            wr16(me + E_STATE, 1);
            return;
        }
        if (rd16(me + OBJ_X) > 0x100) { /* off the side */
            wr16(me + OBJ_WATCHED, (uint16_t)(rd16(me + OBJ_WATCHED) - 1));
            return;
        }
        if (rd32(me + OBJ_ANIM_START) != MinionLooks[k].walk)
            ObjectAnim(MinionLooks[k].walk, MinionLooks[k].ticks);
        wr32(me + OBJ_X, rd32(me + OBJ_X) + (uint32_t)Facing(1) * ((uint32_t)rd16(me + E_SPEED) << 12));
        return;
    case 1: /* $8154: a hop, kind $17's and $18's with a pixel along a frame */
        if (MinionCaught())
            return;
        BossTouch(0xC, 0xC);
        dy = (int32_t)rd32(me + M_DY) + 0x1800;
        wr32(me + M_DY, (uint32_t)dy);
        if (dy >= 0x10000) {
            wr16(me + E_STATE, 0);
            return;
        }
        AddY32(dy);
        FrameSet(MinionLooks[k].hop);
        if (k)
            ObjAddX(Facing(1));
        return;
    case 0xE: /* $803C: out of the boss in an arc, kind $17's and $18's a drop */
        if (MinionCaught())
            return;
        BossTouch(0xC, 0xC);
        if (k == 1) {
            MinionDrop();
            return;
        }
        if (k == 2) {
            Minion18Drop();
            return;
        }
        if (k == 3) {
            Minion1BDrop();
            return;
        }
        dy = (int32_t)rd32(me + M_DY) + 0x1800;
        wr32(me + M_DY, (uint32_t)dy);
        if (dy >= (int32_t)rd32(me + M_DY_END)) {
            wr16(me + E_STATE, 0);
            return;
        }
        AddY32(dy);
        FrameSet(6);
        ObjAddX(Facing(1));
        return;
    case 9: /* $81BC: knocked up and away */
        if (!TimerTick()) {
            wr16(me + OBJ_WATCHED, (uint16_t)(rd16(me + OBJ_WATCHED) - 1));
            return;
        }
        FrameSet(MinionLooks[k].knocked);
        ObjAddX(Facing(-2));
        AddY32((int32_t)rd32(me + M_DY));
        ObjAddY(-1);
        wr32(me + M_DY, rd32(me + M_DY) + 0x1800);
        return;
    }
}

/* $7EBA: a minion, out of the boss, until it's knocked away or walks off. */
static void TaskBossMinion(void)
{
    uint32_t me = CurrentTask;
    wr16(BossMinions, (uint16_t)(rd16(BossMinions) + 1));
    wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 2);
    wr16(me + TASK_PRIO, 0x101);
    ObjectWatch(ShotEpoch);
    wr16(me + E_SPEED, 0x10);
    wr32(me + M_DY, 0xFFFE0000u);
    if (Kind() == 0x17) /* -1..1 pixel */
        wr32(me + M_DX, (uint32_t)((int32_t)(int16_t)RandomNext() * 2));
    else if (Kind() == 0x16)
        wr32(me + M_DY_END, 0x20000);
    else if (Kind() == 0x18)
        wr32(me + M_DY, 0);
    else if (Kind() != 0x1B) /* the last boss's shots keep M_DY */
        Untranslated("TaskBossMinion kind", 0x7EE0);
    wr16(me + E_STATE, 0xE);
    wr16(me + E_TIMER, 0x10);
    do
        MinionThink();
    while (!ObjectStep());
    wr16(BossMinions, (uint16_t)(rd16(BossMinions) - 1));
    ObjectExit();
}

/* The second boss stage's boss (kind $17, $76CC): it rises out of the floor
   at one of four columns, a part beside it ($792A) and a spout over it
   letting out minions ($7A28); it sinks now and then and rises elsewhere.
   Twenty rod hits on its parts beat it. */
#define BossMiddle (Vars + 0x1891)  /* $FF: risen in the middle, a part each side */
#define BossPartHit (Vars + 0x1892) /* $FF from a part's hit to the boss's next check */
#define BossBeaten (Vars + 0x1893)
#define BossAt (Vars + 0x1894)   /* x, y words, kept while it moves, for its parts */
#define BossRise (Vars + 0x1898) /* word: 4..0, the next rise's height */
#define B_LAST_X 0x16C           /* the column it last rose at */
#define PART_ANIM 0x16C          /* long: a part's anim when hit */
#define PART_BEATEN 0x170        /* a part's frame once the boss is beaten */
#define SPOUT_Y 0x16C            /* the boss's y when the spout came out */

/* $7B12: a rod tip at the boss's x: the flash and sound $C, a hit off,
   BossPartHit, $A frames' cool-down. */
static void BossPartCheck(void)
{
    uint32_t me = CurrentTask, p = PlayerHolding(0x20, 0x10);
    if (!p)
        return;
    wr32(me + OBJ_RECORD, p);
    BossHitFlash();
    if (rd16(me + E_HITS))
        wr16(me + E_HITS, (uint16_t)(rd16(me + E_HITS) - 1));
    wr8(BossPartHit, 0xFF);
    wr16(me + B_COOL, 0xA);
}

/* $7AA8: a hit on a part ($7AD8: $29 either side in the middle, else $30
   the way it faces), unless one just was; no hits left: beaten, state 9. */
static int Boss17Hit(void)
{
    uint32_t me = CurrentTask;
    wr8(BossPartHit, 0);
    if (rd16(me + B_COOL)) {
        wr16(me + B_COOL, (uint16_t)(rd16(me + B_COOL) - 1));
        return 0;
    }
    uint16_t x = rd16(me + OBJ_X);
    if (rd8(BossMiddle)) {
        ObjAddX(0x29);
        BossPartCheck();
        ObjAddX(-0x52);
        BossPartCheck();
    } else {
        ObjAddX(Facing(0x30));
        BossPartCheck();
    }
    wr16(me + OBJ_X, x);
    if (rd16(me + E_HITS))
        return 0;
    wr8(BossPartHit, 0);
    wr8(BossBeaten, 0xFF);
    wr16(me + E_STATE, 9);
    wr16(me + E_TIMER, 0x12C);
    return 1;
}

/* $7852: up, one time in $80 down again (state 2, $90 frames); down, up
   (state 1) at another of four columns, as high as BossRise says, facing
   the middle, or in the middle with a part each side one time in 8. */
static int Boss17Move(void)
{
    uint32_t me = CurrentTask;
    if (ObjY() < 0xE0) {
        if (RandomNext() & 0x7F)
            return 0;
        wr16(me + E_TIMER, 0x90);
        wr16(me + E_STATE, 2);
        return 1;
    }
    uint16_t x;
    do
        x = (uint16_t)((RandomNext() & 0xC0) + 0x20);
    while (x == rd16(me + B_LAST_X));
    wr16(me + OBJ_X, x);
    wr16(me + B_LAST_X, x);
    ObjFlags(0, 1);
    if (x < 0x80)
        ObjFlags(1, 0);
    wr16(me + OBJ_Y, 0x118);
    int16_t rise = (int16_t)(rd16(BossRise) - 1);
    if (rise < 0)
        rise = 4;
    wr16(BossRise, (uint16_t)rise);
    wr16(me + E_TIMER, (uint16_t)(0x90 - (rise << 4)));
    wr8(BossMiddle, 0);
    if (x > 0x40 && x < 0xC0 && !(rd16(RandomSeed) & 7)) {
        wr8(BossMiddle, 0xFF);
        ObjFlags(0, 1);
    }
    wr16(me + E_STATE, 1);
    return 1;
}

/* $77AE, $77FE, $782E: the boss's x and y for its parts, after each move. */
static void BossAtSet(void)
{
    wr16(BossAt, rd16(CurrentTask + OBJ_X));
    wr16(BossAt + 2, rd16(CurrentTask + OBJ_Y));
}

/* $79C0: beside the boss, then a step. */
static int BossPartStep(void)
{
    int m = rd8(BossMiddle) != 0;
    wr16(CurrentTask + OBJ_X, (uint16_t)(rd16(BossAt) + Facing(m ? 0x29 : 0x30)));
    wr16(CurrentTask + OBJ_Y, (uint16_t)(rd16(BossAt + 2) + (m ? 3 : 8)));
    return ObjectStep();
}

/* $792A: a part of the boss, beside it until it sinks past $E0; hit, its
   anim from the start, beaten, still. */
static void TaskBossPart(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 2);
    wr16(me + TASK_PRIO, 0xFFFF);
    uint8_t f = rd8(BossMiddle) ? 8 : 2;
    wr8(me + OBJ_FRAME + 1, f);
    wr32(me + PART_ANIM, rd8(BossMiddle) ? 0x798C : 0x79A6);
    wr8(me + PART_BEATEN, (uint8_t)(f + 2));
    do {
        if (rd8(BossBeaten))
            FrameSet(rd8(me + PART_BEATEN));
        else if (rd8(BossPartHit))
            ObjectAnim(rd32(me + PART_ANIM), 4);
        if (BossPartStep())
            break;
    } while ((int16_t)rd16(BossAt + 2) <= 0xE0);
    ObjectExit();
}

/* $7A28: the spout over the boss while it stays put and isn't beaten,
   turning about each frame while the tick's bit 2 is clear ($7A8A), a
   minion out every 16 ticks while fewer than 8 are. */
static void TaskBossSpout(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 2);
    wr16(me + TASK_PRIO, 0xFFFF);
    wr16(me + SPOUT_Y, rd16(BossAt + 2));
    ObjectAnim(0x7A84, 5);
    do {
        if ((int16_t)rd16(BossMinions) < 8 && !(rd16(TickCount + 2) & 0xF)) {
            uint32_t m = ObjectAlloc(0, TaskBossMinion); /* $53EA */
            wr8(m + OBJ_FLAGS, (uint8_t)(RandomNext() & 1));
        }
        if (!(rd16(TickCount + 2) & 4))
            wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) ^ 1);
        wr16(me + OBJ_Y, (uint16_t)(rd16(BossAt + 2) - 0x57));
        if (ObjectStep())
            break;
    } while (!rd8(BossBeaten) && rd16(BossAt + 2) == rd16(me + SPOUT_Y));
    ObjectExit();
}

/* $78F4: its part, facing its way; in the middle, one facing each side. */
static void BossPartsOut(void)
{
    uint32_t a = ObjectSpawnChild(TaskBossPart);
    if (!rd8(BossMiddle)) {
        wr8(a + OBJ_FLAGS, rd8(CurrentTask + OBJ_FLAGS));
        return;
    }
    wr8(a + OBJ_FLAGS, rd8(a + OBJ_FLAGS) & ~1);
    a = ObjectSpawnChild(TaskBossPart);
    wr8(a + OBJ_FLAGS, rd8(a + OBJ_FLAGS) | 1);
}

/* $79FE: the spout, $18 the way it faces unless in the middle. */
static void BossSpoutOut(void)
{
    uint32_t a = ObjectSpawnChild(TaskBossSpout);
    if (!rd8(BossMiddle))
        wr16(a + OBJ_X, (uint16_t)(rd16(a + OBJ_X) + Facing(0x18)));
}

/* $7742 */
static void Boss17Think(void)
{
    uint32_t me = CurrentTask;
    uint16_t s = rd16(me + E_STATE);
    if (s == 0xB) { /* $7768: still, drawn into the screen; once the timer's out, the checks */
        wr16(me + E_TIMER, (uint16_t)(rd16(me + E_TIMER) - 1));
        if ((int16_t)rd16(me + E_TIMER) < 0 && (Boss17Hit() || Boss17Move()))
            return;
        FrameSet(rd8(BossMiddle) & 1);
        ObjectVanish();
        return;
    }
    if (s != 1 && s != 2 && s != 9)
        return;
    if (s != 1)
        wr8(BossPartHit, 0);
    ObjectReappear();
    FrameSet(rd8(BossMiddle) & 1);
    if (!TimerTick()) {
        if (s == 9) { /* $780C: beaten, it ends */
            wr16(me + OBJ_WATCHED, (uint16_t)(rd16(me + OBJ_WATCHED) - 1));
            return;
        }
        if (s == 1) { /* $783C: risen, its part and spout out */
            BossPartsOut();
            BossSpoutOut();
        }
        wr16(me + E_STATE, 0xB);
        wr16(me + E_TIMER, 0x32);
        return;
    }
    if (s == 9) { /* $77E6: shaking 3 pixels as it sinks half a pixel a frame */
        ObjAddX(rd8(me + E_TIMER + 1) & 2 ? -3 : 3);
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + 0x8000);
    } else
        ObjAddY(s == 1 ? -1 : 1); /* $782A up, $77AA down */
    BossAtSet();
}

/* $76CC: after $96 ticks, up from $118 at $E0 by $50. */
static void TaskBoss17(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(EnemyEpoch);
    do
        Yield();
    while (!rd8(InGame));
    wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 2);
    wr16(me + TASK_PRIO, 0xFFFE);
    WaitTicks(0x96);
    wr16(me + OBJ_X, 0xE0);
    wr16(me + B_LAST_X, 0xE0);
    wr16(me + B_COOL, 0);
    wr16(me + OBJ_Y, 0x118);
    wr16(me + E_HITS, 0x14);
    wr16(BossRise, 4);
    wr8(BossMiddle, 0), wr8(BossPartHit, 0), wr8(BossBeaten, 0);
    wr16(me + E_TIMER, 0x50);
    wr16(me + E_STATE, 1);
    do
        Boss17Think();
    while (!ObjectStep());
    wr8(BossBusy, 0);
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) - 1));
    ObjectExit();
}

/* The third boss stage's boss (kind $18, $70AC): a head that drifts about
   the top of the screen, swinging side to side; now and then it hovers
   ($B), then drops to the floor (7), shaking the screen. Its mouth lets out
   minions; two arms and two eye parts follow it. $1E rod hits beat it. */
#define BossHalfRate (Vars + 0x188D) /* set: the VBL halves the frame rate (FrameSkip) */
#define BossFalling (Vars + 0x188E)  /* beaten and falling off the bottom */
#define BossHover (Vars + 0x188F)    /* hovering (state $B): the mouth stays shut */
#define QuakeY (Vars + 0x189A)       /* word: the screen's shake, off the boss's drawn y */
#define B_PULL 0x170                 /* long, 16.16: dx's pull back from a side */
#define ARM_DX 0x16C                 /* word: an arm's x off the boss's */

/* $B9EC: the list being drawn's display window and its HUD split waits,
   dy lines lower. */
static void QuakeCopper(int16_t dy)
{
    uint32_t list = rd32(CopperListOther);
    uint8_t top = (uint8_t)(0x36 + dy), bottom = (uint8_t)(0x36 + dy + 0xE0);
    wr8(list + 0x1E, top);
    wr8(list + 0x22, bottom);
    for (uint32_t i = 0; i < 8 * 8; i += 8) {
        wr8(list + 0x92 + i, top);
        wr8(list + 0x96 + i, bottom);
    }
}

/* $B99E: once FrameSkip is clear, the screen shaken a line offset a frame
   from the table at $B9C8 (ended by $80). */
static void TaskQuake(void)
{
    static const int8_t shake[] = {6, 7,  6,  5, 4, 2, 0, -2, -4, -5, -4, -2, 0, 1, 2, 3, 2,
                                   1, 0,  -1, -2, -1, 0, 1, 0, -1, 0, 1,  0, 0, 0, 0, 0, 0};
    do
        Yield();
    while (rd8(FrameSkip));
    for (int i = 0; i < (int)sizeof shake; i++) {
        wr16(QuakeY, (uint16_t)shake[i]);
        QuakeCopper(shake[i]);
        WaitFrame();
    }
    TaskExit();
}

/* $B990 */
static void Quake(void) { SpawnTaskVbl(0, 0x116, TaskQuake); }

/* $7686: a rod tip within $30 either way: the flash and sound $C, a hit
   off, BossPartHit, $A frames' cool-down. */
static void Boss18RodCheck(void)
{
    uint32_t me = CurrentTask, p = PlayerHolding(0x30, 0x30);
    if (!p)
        return;
    wr32(me + OBJ_RECORD, p);
    BossHitFlash();
    if (rd16(me + E_HITS))
        wr16(me + E_HITS, (uint16_t)(rd16(me + E_HITS) - 1));
    wr8(BossPartHit, 0xFF);
    wr16(me + B_COOL, 0xA);
}

/* $7656: a hit, unless one just was; no hits left: beaten, state 9 for
   $64 frames. */
static int Boss18Hit(void)
{
    uint32_t me = CurrentTask;
    wr8(BossPartHit, 0);
    if (rd16(me + B_COOL)) {
        wr16(me + B_COOL, (uint16_t)(rd16(me + B_COOL) - 1));
        return 0;
    }
    Boss18RodCheck();
    if (rd16(me + E_HITS))
        return 0;
    wr8(BossPartHit, 0);
    wr8(BossBeaten, 0xFF);
    wr16(me + E_STATE, 9);
    wr16(me + E_TIMER, 0x64);
    return 1;
}

/* $73C6: past $40 from a side, pulled back by $800; dx kept within a pixel
   a frame either way. */
static void Boss18Swing(void)
{
    uint32_t me = CurrentTask;
    if (ObjX() < 0x40)
        wr32(me + B_PULL, 0x800);
    if (ObjX() > 0xC0)
        wr32(me + B_PULL, 0xFFFFF800u);
    int32_t dx = (int32_t)(rd32(me + B_PULL) + rd32(me + OBJ_DX));
    if (dx > 0x10000)
        dx = 0x10000;
    if (dx < -0x10000)
        dx = -0x10000;
    wr32(me + OBJ_DX, (uint32_t)dx);
    wr32(me + OBJ_X, rd32(me + OBJ_X) + (uint32_t)dx);
}

/* $740A: E_TIMER frames, then while rising slower than a pixel a frame
   between $30 and $60: hovers (state $B) for $64 frames. */
static int Boss18HoverCheck(void)
{
    uint32_t me = CurrentTask;
    if (rd16(me + E_TIMER)) {
        wr16(me + E_TIMER, (uint16_t)(rd16(me + E_TIMER) - 1));
        return 0;
    }
    if (rd16(me + OBJ_DY) != 0xFFFF || ObjY() <= 0x30 || ObjY() >= 0x60)
        return 0;
    wr16(me + E_TIMER, 0x64);
    wr16(me + E_STATE, 0xB);
    return 1;
}

static void Boss18Blink(int shift) { FrameSet((uint8_t)(rd16(TickCount + 2) >> shift & 1)); }

static void AddDY(void) { AddY32((int32_t)rd32(CurrentTask + OBJ_DY)); }

/* $7178 */
static void Boss18Think(void)
{
    uint32_t me = CurrentTask;
    switch (rd16(me + E_STATE)) {
    case 0xE: /* $71AE: down in from the top, half a pixel a frame, to $70 */
        AddY32(0x8000);
        if (ObjY() >= 0x70) {
            wr16(me + E_STATE, 1);
            wr16(me + E_TIMER, 0x12C);
        } else
            Boss18Blink(3);
        return;
    case 2: /* $71E2: falling back, from $50 (or now and then from $20) up again */
        BossTouch(0x30, 0x30); /* $76B8 */
        if (Boss18Hit())
            return;
        Boss18Swing();
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) + 0x1000);
        AddDY();
        if (ObjY() < 0x50 && (ObjY() <= 0x20 || RandomNext() & 0x1F)) {
            Boss18Blink(3);
            return;
        }
        if (!rd32(me + OBJ_DX)) /* $722E: its top word only */
            wr16(me + OBJ_DX, (uint16_t)((RandomNext() & 2) - 1));
        wr32(me + OBJ_DY, (uint32_t)((int32_t)rd32(me + OBJ_DY) >> 1));
        wr16(me + E_STATE, 1);
        return;
    case 0xB: /* $7254: hovering, slowing by a sixteenth a frame */
        BossTouch(0x30, 0x30);
        if (Boss18Hit())
            return;
        wr8(BossHover, 0xFF);
        if (!TimerTick()) {
            wr16(me + E_STATE, 7);
            wr16(me + E_TIMER, 0x64);
            return;
        }
        wr32(me + OBJ_DX, rd32(me + OBJ_DX) - (uint32_t)((int32_t)rd32(me + OBJ_DX) >> 4));
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) - (uint32_t)((int32_t)rd32(me + OBJ_DY) >> 4));
        AddDY();
        Boss18Blink(2);
        return;
    case 7: /* $72AE: dropping to the floor at $99, a quake as it lands; E_TIMER frames there */
        BossTouch(0x30, 0x30);
        if (Boss18Hit())
            return;
        FrameSet(1);
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) + 0x2000);
        AddDY();
        if (ObjY() < 0x99)
            return;
        wr16(me + OBJ_Y, 0x99);
        if (rd16(me + OBJ_DY))
            Quake();
        wr32(me + OBJ_DY, 0);
        wr8(me + OBJ_FRAME + 1, 0);
        if (!TimerTick()) {
            wr32(me + OBJ_DX, 0);
            wr32(me + OBJ_DY, 0);
            wr32(me + B_PULL, 0);
            wr16(me + E_STATE, 1);
            wr16(me + E_TIMER, 0x12C);
        }
        return;
    case 1: /* $7314: rising, to $18; then falls (state 2), its pull maybe turned */
        BossTouch(0x30, 0x30);
        if (Boss18Hit())
            return;
        wr8(BossHover, 0);
        Boss18Swing();
        if (Boss18HoverCheck())
            return;
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) - 0x800);
        AddDY();
        if (ObjY() > 0x18) {
            Boss18Blink(2);
            return;
        }
        if ((int8_t)RandomNext() < 0)
            wr32(me + B_PULL, (uint32_t)-(int32_t)rd32(me + B_PULL));
        wr32(me + OBJ_DY, (uint32_t)((int32_t)rd32(me + OBJ_DY) >> 1));
        wr16(me + E_STATE, 2);
        return;
    case 9: /* $7378: beaten, up a pixel a frame for E_TIMER frames, then down off the bottom */
        if (rd16(me + E_TIMER)) {
            wr16(me + E_TIMER, (uint16_t)(rd16(me + E_TIMER) - 1));
            wr32(me + OBJ_DY, 0);
            ObjAddY(-1);
            if (ObjY() >= 0) {
                wr8(me + OBJ_FRAME + 1, 0);
                return;
            }
        }
        wr8(BossFalling, 0xFF); /* $7396 */
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) + 0x5000);
        AddDY();
        if (ObjY() < 0x1F4) {
            wr8(me + OBJ_FRAME + 1, 1);
            return;
        }
        Quake();
        wr16(me + OBJ_WATCHED, (uint16_t)(rd16(me + OBJ_WATCHED) - 1)); /* $50E6 */
        return;
    }
}

/* $745E: an arm, ARM_DX beside the boss and $75 above it; frame $F once
   it's falling. */
static void TaskBoss18Arm(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FRAME + 1, 0xE);
    wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 2);
    wr16(me + TASK_PRIO, 0x100);
    do {
        wr16(me + OBJ_X, (uint16_t)(rd16(BossAt) + rd16(me + ARM_DX)));
        wr16(me + OBJ_Y, (uint16_t)(rd16(BossAt + 2) - 0x75));
        if (rd8(BossFalling))
            wr8(me + OBJ_FRAME + 1, 0xF);
    } while (!ObjectStep());
    ObjectExit();
}

/* $74A6: the mouth, on the boss. Unless it hovers or is beaten, it opens
   every $1E..$5D frames (first after $1F4): BossBusy and shown for $13
   frames, a minion out at $F (facing left) and 5 (right), $20 lower. */
static void TaskBoss18Mouth(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FRAME + 1, 2);
    wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 2);
    wr16(me + TASK_PRIO, 0x100);
    wr16(me + E_TIMER, 0x1F4);
    do {
        wr16(me + OBJ_X, rd16(BossAt));
        wr16(me + OBJ_Y, rd16(BossAt + 2));
        uint16_t t = 0x14;
        if (!rd8(BossHover) && !rd8(BossBeaten)) {
            t = (uint16_t)(rd16(me + E_TIMER) - 1);
            wr16(me + E_TIMER, t);
            if (!t)
                wr16(me + E_TIMER, t = (uint16_t)((RandomNext() & 0x3F) + 0x1E));
        }
        if ((int16_t)t < 0x14) {
            wr8(BossBusy, 0xFF);
            wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) & ~4);
            if (t == 5 || t == 0xF) {
                uint32_t m = ObjectAlloc(0, TaskBossMinion); /* $53EA */
                wr16(m + OBJ_Y, (uint16_t)(rd16(m + OBJ_Y) + 0x20));
                wr8(m + OBJ_FLAGS, t == 5);
            }
        } else {
            wr8(BossBusy, 0);
            wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 4);
        }
    } while (!ObjectStep());
    ObjectExit();
}

/* $754A, $75D0: the boss's two eye parts, $11 and $20 above it: hit, the
   hit anim; beaten, still; else now and then (one in $80) an idle anim.
   The upper one also has an anim while the mouth is open. */
static void TaskBoss18Eye(int upper)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) | 2);
    wr16(me + TASK_PRIO, 0x100);
    wr8(me + OBJ_FRAME + 1, upper ? 3 : 8);
    do {
        wr16(me + OBJ_X, rd16(BossAt));
        wr16(me + OBJ_Y, (uint16_t)(rd16(BossAt + 2) - (upper ? 0x20 : 0x11)));
        if (rd8(BossPartHit))
            upper ? ObjectAnim(0x7650, 0x14) : ObjectAnim(0x75B2, 6);
        else if (upper && rd8(BossBusy))
            ObjectAnim(0x7646, 6);
        else if (rd8(BossBeaten))
            FrameSet(upper ? 6 : 9);
        else if (!rd16(me + OBJ_ANIM_TICKS) && !(RandomNext() & 0x7F))
            upper ? ObjectAnim(0x7653, 0xA) : ObjectAnim(0x75C0, 6);
    } while (!ObjectStep());
    ObjectExit();
}

static void TaskBoss18EyeLow(void) { TaskBoss18Eye(0); }
static void TaskBoss18EyeHigh(void) { TaskBoss18Eye(1); }

/* $70AC: after $96 ticks, in from above the top in the middle; its arms
   ($7440), eye parts and mouth out. Drawn QuakeY higher. Once it ends, the
   last enemy: the shots and minions end ($1410), $64 ticks, and the level's
   over. */
static void TaskBoss18(void)
{
    uint32_t me = CurrentTask;
    wr8(BossHalfRate, 0xFF);
    wr8(BossFalling, 0);
    wr8(BossHover, 0);
    ObjectWatch(EnemyEpoch);
    do
        Yield();
    while (!rd8(InGame));
    ObjFlags(2, 1);
    wr16(me + TASK_PRIO, 0xFF);
    WaitTicks(0x96);
    wr16(me + OBJ_X, 0x80);
    wr16(me + B_COOL, 0);
    wr32(me + B_PULL, 0);
    wr16(me + OBJ_Y, 0xFFC8);
    wr16(me + E_HITS, 0x1E);
    wr8(BossPartHit, 0), wr8(BossBeaten, 0);
    wr16(me + E_STATE, 0xE);
    wr32(me + OBJ_DX, 0);
    wr32(me + OBJ_DY, 0);
    wr16(ObjectSpawnChild(TaskBoss18Arm) + ARM_DX, 0x24);
    wr16(ObjectSpawnChild(TaskBoss18Arm) + ARM_DX, 0xFFDB);
    ObjectSpawnChild(TaskBoss18EyeLow);
    ObjectSpawnChild(TaskBoss18EyeHigh);
    ObjectSpawnChild(TaskBoss18Mouth);
    do {
        Boss18Think();
        uint16_t y = rd16(me + OBJ_Y);
        wr16(me + OBJ_Y, (uint16_t)(y - rd16(QuakeY)));
        BossAtSet();
        ObjectStep();
        wr16(me + OBJ_Y, y);
    } while (!ObjectExpired());
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) - 1));
    if (!rd16(EnemiesLeft)) { /* and down once more at $7170 */
        wr16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
        WaitTicks(0x64);
        if (!rd16(EnemiesLeft))
            wr8(LevelOver, 0xFF);
    }
    wr8(BossBusy, 0);
    wr8(BossHalfRate, 0);
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) - 1));
    ObjectExit();
}

/* The last boss stage's boss (kind $19, $6106), in four forms. Each beaten
   form lets out the next and the change's four parts ($63E2), which show
   BossPose's frame while it flickers. The first jumps about the floor ($F
   rod hits); the second flies at the players (8); the third hangs in the
   middle, now and then off elsewhere, two hands letting out kind $1B shots
   ($F); the last is a face whose mouth spits fireballs and whose eyes let
   rain fall ($28). Beating that one wins the game ($633C). */
#define BossPose (Vars + 0x189C) /* word: the change's pose, a byte into each part's frames; 0 none */
#define B_AUX 0x16C              /* each form's own: a flag, a count, or a part's frames */

static void TaskBoss19B(void);
static void TaskBoss19C(void);
static void TaskBoss19D(void);

/* One pixel of the word at a towards v. */
static void Toward(uint32_t a, int16_t v)
{
    int16_t c = (int16_t)rd16(a);
    if (c != v)
        wr16(a, (uint16_t)(c < v ? c + 1 : c - 1));
}

static void Boss19AtBoss(void)
{
    wr16(CurrentTask + OBJ_X, rd16(BossAt));
    wr16(CurrentTask + OBJ_Y, rd16(BossAt + 2));
}

/* $618C, $64F4, $683E, $6CAE: a form's end. */
static void Boss19End(void)
{
    wr8(BossBusy, 0);
    wr8(BossHalfRate, 0);
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) - 1));
    ObjectExit();
}

/* $630E: by dx, dy, x kept within 8..$F8. */
static void Boss19Move(void)
{
    uint32_t me = CurrentTask;
    wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + OBJ_DY));
    wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
    int16_t x = ObjX();
    if (x < 8)
        wr16(me + OBJ_X, 8);
    if (x > 0xF8)
        wr16(me + OBJ_X, 0xF8);
}

/* $6790: by dx, dy, dx pulled back in past 8 or $F8. */
static void Boss19Drift(void)
{
    uint32_t me = CurrentTask;
    wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + OBJ_DY));
    wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
    int16_t x = ObjX();
    if (x < 8)
        wr32(me + OBJ_DX, rd32(me + OBJ_DX) + 0x2000);
    if (x > 0xF8)
        wr32(me + OBJ_DX, rd32(me + OBJ_DX) - 0x2000);
}

/* $675E: the second form's spark where it's hit, $14 frames. */
static void TaskBoss19Spark(void)
{
    uint32_t me = CurrentTask;
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0);
    wr8(me + OBJ_FRAME + 1, 0xB);
    for (uint16_t n = 0x14; n; n--) {
        Boss19AtBoss();
        if (ObjectStep())
            break;
    }
    ObjectExit();
}

/* $62BE, $6706, $69E2, $6D76: a rod tip within dx, dy unless one just was:
   the flash and sound $C, a hit off, $A frames' cool-down; part sets
   BossPartHit, spark lets out $675E at the priority PlaySfx left in d0.
   Nonzero once no hits are left: state 9, $64 frames. */
static int Boss19Hit(uint16_t dx, uint16_t dy, int part, int spark)
{
    uint32_t me = CurrentTask;
    if (rd16(me + B_COOL)) {
        wr16(me + B_COOL, (uint16_t)(rd16(me + B_COOL) - 1));
        return 0;
    }
    uint32_t p = PlayerHolding(dx, dy);
    if (p) {
        wr32(me + OBJ_RECORD, p);
        uint16_t d0 = BossHitFlash();
        if (spark)
            ObjectAlloc((int16_t)d0, TaskBoss19Spark); /* $53EC with d0 as left */
        if (part)
            wr8(BossPartHit, 0xFF);
        if (rd16(me + E_HITS))
            wr16(me + E_HITS, (uint16_t)(rd16(me + E_HITS) - 1));
        wr16(me + B_COOL, 0xA);
    }
    if (rd16(me + E_HITS))
        return 0;
    wr8(BossPartHit, 0);
    wr8(BossBeaten, 0xFF);
    wr16(me + E_STATE, 9);
    wr16(me + E_TIMER, 0x64);
    return 1;
}

/* $6446: a part of the change at the boss, in the frame its table ($6406 +
   $10 a part) has for BossPose, hidden for $FF; until BossPose is 0. */
static void TaskBoss19Part(void)
{
    uint32_t me = CurrentTask;
    ObjectAnimStop();
    for (;;) {
        Boss19AtBoss();
        ObjFlags(0, 4);
        uint16_t pose = rd16(BossPose);
        if (!pose)
            break;
        uint8_t f = rd8(rd32(me + B_AUX) + pose);
        wr8(me + OBJ_FRAME + 1, f);
        if (f & 0x80)
            ObjFlags(4, 0);
        if (ObjectStep())
            break;
    }
    ObjectStep();
    ObjectExit();
}

/* $63E2: the change's four parts. */
static void Boss19Parts(void)
{
    for (uint32_t t = 0x6406; t < 0x6446; t += 0x10)
        wr32(ObjectSpawnChild(TaskBoss19Part) + B_AUX, t);
}

/* $61E6, $6598, $68E2: beaten: the next form, the change at pose, and this
   one expires ($50E6). */
static void Boss19Next(TaskFn next, uint16_t pose)
{
    ObjectSpawnChild(next);
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) + 1));
    wr16(BossPose, pose);
    Boss19Parts();
    wr16(CurrentTask + OBJ_WATCHED, (uint16_t)(rd16(CurrentTask + OBJ_WATCHED) - 1));
}

/* $652A, $6874, $6CDC: hidden, a pixel a frame towards (x, y), the change
   flickering with pose every 8 frames from $60 on; then shown in frame f,
   state next, $96 frames. */
static void Boss19ChangeIn(int16_t x, int16_t y, uint16_t pose, uint8_t f, uint16_t next)
{
    uint32_t me = CurrentTask;
    if (!TimerTick()) {
        wr16(BossPose, 0);
        ObjFlags(0, 4);
        wr8(me + OBJ_FRAME + 1, f);
        wr16(me + E_STATE, next);
        wr8(me + B_AUX, 0);
        wr16(me + E_TIMER, 0x96);
        return;
    }
    ObjFlags(4, 0);
    Toward(me + OBJ_Y, y);
    Toward(me + OBJ_X, x);
    uint16_t t = rd16(me + E_TIMER);
    if (t <= 0x60 && !(t & 7))
        wr16(BossPose, rd16(BossPose) ^ pose);
}

/* $619C: the first form. */
static void Boss19Think(void)
{
    uint32_t me = CurrentTask;
    switch (rd16(me + E_STATE)) {
    case 0xE: /* $61C2: blinking where it is */
        if (!TimerTick()) {
            wr16(me + E_STATE, 2);
            return;
        }
        if (!rd8(ObjectsHidden))
            wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) ^ 4);
        FrameSet(0);
        return;
    case 9: /* $61E6 */
        Boss19Next(TaskBoss19B, 9);
        return;
    case 2: { /* $6200: falling; on the floor, a jump at a player */
        BossTouch(0x18, 0x18);
        if (Boss19Hit(0x18, 0xC, 0, 0))
            return;
        int32_t dy = (int32_t)rd32(me + OBJ_DY) + 0x6000;
        wr32(me + OBJ_DY, (uint32_t)(dy > 0x40000 ? 0x40000 : dy));
        Boss19Move();
        if (ObjY() < 0xC0) {
            uint8_t f = (int16_t)rd16(me + OBJ_DY) >= 2 ? 1 : 0;
            FrameSet(rd16(me + B_COOL) ? 2 : f);
            return;
        }
        uint32_t p = PlayerPick(); /* $624E */
        wr32(me + E_TARGET, p);
        wr32(me + OBJ_DX, (int16_t)(rd16(p + P_X) - ObjX()) < 0 ? 0xFFFF0000u : 0x10000u);
        wr32(me + OBJ_DY, (uint32_t)-(int32_t)(((RandomNext() & 3) + 5) << 16));
        wr16(me + E_TIMER, 0xA);
        wr16(me + E_STATE, 1);
        return;
    }
    case 1: /* $628E: rising */
        BossTouch(0x18, 0x18);
        if (Boss19Hit(0x18, 0xC, 0, 0))
            return;
        Boss19Move();
        if (!TimerTick()) {
            wr16(me + E_STATE, 2);
            return;
        }
        FrameSet(rd16(me + B_COOL) ? 2 : 0);
        return;
    }
}

/* $6106: the first form, $96 ticks after the stage starts. */
static void TaskBoss19(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(EnemyEpoch);
    do
        Yield();
    while (!rd8(InGame));
    ObjFlags(2, 1);
    wr16(me + TASK_PRIO, 0);
    wr16(BossPose, 1);
    WaitTicks(0x96);
    wr32(me + E_TARGET, PlayerPick());
    wr16(me + B_COOL, 0);
    wr16(me + B_AUX, 0x80);
    wr16(me + OBJ_X, 0x88);
    wr16(me + OBJ_Y, 0x20);
    wr16(me + E_HITS, 0xF);
    wr8(BossPartHit, 0), wr8(BossBeaten, 0);
    wr16(me + E_STATE, 0xE);
    wr16(me + E_TIMER, 0x64);
    wr32(me + OBJ_DX, 0);
    wr32(me + OBJ_DY, 0);
    do {
        Boss19Think();
        BossAtSet();
    } while (!ObjectStep());
    Boss19End();
}

/* $6658: the second form back up from over its player. */
static void Boss19BUp(void)
{
    uint32_t me = CurrentTask;
    wr32(me + OBJ_DX, 0);
    wr32(me + OBJ_DY, 0xFFFC0000u);
    wr8(me + B_AUX, 0);
    wr16(me + E_STATE, 2);
    wr16(me + E_TIMER, 0x4B);
}

/* $662E, $66C4: drifting; anim's flap unless falling fast. */
static void Boss19BLook(uint32_t anim)
{
    uint32_t me = CurrentTask;
    Boss19Drift();
    if ((int16_t)rd16(me + OBJ_DY) > 1)
        FrameSet(0xA);
    else if (rd32(me + OBJ_ANIM_START) != anim)
        ObjectAnim(anim, 8);
}

/* $6504: the second form. */
static void Boss19BThink(void)
{
    uint32_t me = CurrentTask;
    switch (rd16(me + E_STATE)) {
    case 0xE: /* $652A */
        Boss19ChangeIn(0x88, 0x20, 0xB, 7, 2);
        return;
    case 9: /* $6598 */
        Boss19Next(TaskBoss19C, 0xA);
        return;
    case 1: { /* $65B2: low, at its player, then the other; up once over it */
        BossTouch(0x18, 0x20);
        if (!TimerTick()) {
            Boss19BUp();
            return;
        }
        if (rd16(me + E_TIMER) <= 0x14A) {
            uint16_t d = (uint16_t)(rd16(rd32(me + E_TARGET) + P_X) - ObjX());
            if ((int16_t)d < 0)
                d = (uint16_t)-d;
            if (d <= 4) {
                Boss19BUp();
                return;
            }
        }
        if (Boss19Hit(0x18, 0x18, 0, 1))
            return;
        if (ObjY() >= 0x50)
            wr32(me + OBJ_DY, rd32(me + OBJ_DY) - 0x1000);
        else {
            int32_t dy = (int32_t)rd32(me + OBJ_DY) + 0x4000;
            wr32(me + OBJ_DY, dy < 0 ? (uint32_t)dy : 0);
            if (!rd8(me + B_AUX)) {
                wr8(me + B_AUX, 0xFF);
                uint32_t p = PlayerOther(rd32(me + E_TARGET));
                wr32(me + E_TARGET, p);
                wr32(me + OBJ_DX, (int16_t)rd16(p + P_X) >= ObjX() ? 0x10000u : 0xFFFF0000u);
            }
        }
        Boss19BLook(0x6676);
        return;
    }
    case 2: /* $667C: down, then along the floor away from the middle */
        BossTouch(0x18, 0x20);
        if (!TimerTick()) {
            wr8(me + B_AUX, 0);
            wr16(me + E_STATE, 1);
            wr16(me + E_TIMER, 0x190);
            return;
        }
        if (Boss19Hit(0x18, 0x18, 0, 1))
            return;
        if (ObjY() > 0xAA) {
            wr32(me + OBJ_DY, 0);
            if (!rd8(me + B_AUX)) {
                wr8(me + B_AUX, 0xFF);
                wr32(me + OBJ_DX, ObjX() > 0x80 ? 0xFFFE8000u : 0x18000u);
            }
        } else
            wr32(me + OBJ_DY, rd32(me + OBJ_DY) + 0x3000);
        Boss19BLook(0x6700);
        return;
    }
}

/* $6498: the second form. */
static void TaskBoss19B(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(EnemyEpoch);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0);
    wr16(me + B_COOL, 0);
    wr16(me + E_HITS, 8);
    wr8(BossPartHit, 0), wr8(BossBeaten, 0);
    wr16(me + E_STATE, 0xE);
    wr16(me + E_TIMER, 0xC8);
    wr8(me + OBJ_FRAME + 1, 2);
    wr32(me + E_TARGET, PlayerPick());
    wr32(me + OBJ_DX, 0);
    wr32(me + OBJ_DY, 0);
    do {
        Boss19BThink();
        BossAtSet();
    } while (!ObjectStep());
    Boss19End();
}

/* $6B6E: until the change is over. */
static void Boss19WaitPose(void)
{
    do
        WaitFrame();
    while (rd16(BossPose));
}

/* $6A3E: the third form's halo, until the next change. */
static void TaskBoss19Halo(void)
{
    uint32_t me = CurrentTask;
    Boss19WaitPose();
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0);
    for (;;) {
        Boss19AtBoss();
        if (rd16(BossPose))
            break;
        if (rd32(me + OBJ_ANIM_START) != 0x6A7A)
            ObjectAnim(0x6A7A, 0xF);
        if (ObjectStep())
            break;
    }
    ObjectExit();
}

/* $6B18: five kind $1B minions out of a hand at (x + dx, y + dy), fanned
   from angle $28 by $C, at speed $100 by the sine table ($5A9C). */
static void Boss19Shots(int16_t dx, int16_t dy, uint8_t flags)
{
    uint16_t angle = 0x28;
    for (int n = 5; n; n--) {
        uint32_t o = ObjectAlloc(0, TaskBossMinion); /* $53EA */
        uint32_t a = angle & 0xFFu;
        angle = (uint16_t)(angle + 0xC);
        int16_t sin = (int16_t)rd16(0x5AB8 + a * 2), cos = (int16_t)rd16(0x5AB8 + ((a + 0x40) & 0xFFu) * 2);
        wr32(o + OBJ_DX, (uint32_t)(cos * 0x100));
        wr32(o + OBJ_DY, (uint32_t)(0x100 * sin));
        wr16(o + OBJ_X, (uint16_t)(rd16(o + OBJ_X) + dx));
        wr16(o + OBJ_Y, (uint16_t)(rd16(o + OBJ_Y) + dy));
        wr8(o + OBJ_FLAGS, rd8(o + OBJ_FLAGS) | flags);
        wr8(o + OBJ_FRAME, 0x1B);
    }
}

/* $6A96, $6B82: a hand of the third form: still in frame f; while the form
   is BossBusy, after $C8 frames its anim, and $28 frames on the shots. */
static void Boss19Hand(uint8_t f, uint32_t anim, int16_t dx, int16_t dy, uint8_t flags)
{
    uint32_t me = CurrentTask;
    Boss19WaitPose();
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0);
    wr16(me + B_AUX, 0);
    for (;;) {
        Boss19AtBoss();
        if (rd16(BossPose))
            break;
        if (!rd8(BossBusy)) {
            wr16(me + B_AUX, 0);
            FrameSet(f);
        } else if (!rd16(me + B_AUX))
            wr16(me + B_AUX, 0xC8);
        else {
            uint16_t n = (uint16_t)(rd16(me + B_AUX) - 1);
            wr16(me + B_AUX, n);
            if (n == 0x46)
                ObjectAnim(anim, 0xA);
            if (n == 0x1E)
                Boss19Shots(dx, dy, flags);
        }
        if (ObjectStep())
            break;
    }
    ObjectExit();
}

static void TaskBoss19HandL(void) { Boss19Hand(0x13, 0x6B10, -0x10, -2, 0); }  /* $6A96 */
static void TaskBoss19HandR(void) { Boss19Hand(0x10, 0x6BFC, 0x1C, -0x1A, 1); } /* $6B82 */

/* $6974: now and then a place $60 or more away (x $29..$D7, y $50..$90):
   state $C, $50 frames. */
static void Boss19Jump(void)
{
    uint32_t me = CurrentTask;
    if (RandomNext() & 0x3F)
        return;
    int16_t x, y;
    for (;;) {
        uint32_t r = RandomNext();
        x = (int16_t)(r >> 16 & 0xFF);
        uint16_t d1 = r & 0x3F;
        if (d1 <= 0x10)
            d1 = 0;
        y = (int16_t)(0x90 - d1);
        if (x <= 0x28 || x >= 0xD8)
            continue;
        uint16_t ax = (uint16_t)(x - ObjX()), ay = (uint16_t)(y - ObjY());
        if ((int16_t)ax < 0)
            ax = (uint16_t)-ax;
        if ((int16_t)ay < 0)
            ay = (uint16_t)-ay;
        if ((uint16_t)(ax + ay) >= 0x60)
            break;
    }
    wr16(me + OBJ_DX, (uint16_t)x);
    wr16(me + OBJ_DY, (uint16_t)y);
    wr16(me + OBJ_DX + 2, (uint16_t)x);
    wr16(me + OBJ_DY + 2, (uint16_t)y);
    wr16(me + E_STATE, 0xC);
    wr16(me + E_TIMER, 0x50);
}

/* $684E: the third form. */
static void Boss19CThink(void)
{
    uint32_t me = CurrentTask;
    switch (rd16(me + E_STATE)) {
    case 0xE: /* $6874 */
        Boss19ChangeIn(0x80, 0x90, 9, 0xC, 0xB);
        return;
    case 0xB: { /* $6900: still, the hands busy; now and then off elsewhere */
        BossTouch(0x20, 0x40);
        wr8(BossBusy, 0xFF);
        Boss19Hit(0x18, 0x40, 1, 0);
        uint16_t t = (uint16_t)(rd16(me + E_TIMER) - 1);
        wr16(me + E_TIMER, t);
        if ((int16_t)t < 0)
            Boss19Jump();
        FrameSet(0xC);
        return;
    }
    case 0xC: { /* $6922: flickering between here and there (OBJ_DX's and
                   OBJ_DY's top words), then there */
        wr8(BossBusy, 0);
        uint16_t t = (uint16_t)(rd16(me + E_TIMER) - 1);
        wr16(me + E_TIMER, t);
        if (!t) {
            wr16(me + OBJ_X, rd16(me + OBJ_DX + 2));
            wr16(me + OBJ_Y, rd16(me + OBJ_DY + 2));
            wr16(me + E_STATE, 0xB);
            wr16(me + E_TIMER, 0xFA);
            return;
        }
        FrameSet(0xC);
        if (!rd8(ObjectsHidden)) {
            uint16_t x = rd16(me + OBJ_X), y = rd16(me + OBJ_Y);
            wr16(me + OBJ_X, rd16(me + OBJ_DX));
            wr16(me + OBJ_DX, x);
            wr16(me + OBJ_Y, rd16(me + OBJ_DY));
            wr16(me + OBJ_DY, y);
        }
        return;
    }
    case 9: /* $68E2: its shots end too */
        wr16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
        Boss19Next(TaskBoss19D, 0xB);
        return;
    }
}

/* $67D6: the third form, with its halo and hands. */
static void TaskBoss19C(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(EnemyEpoch);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0);
    wr16(me + B_COOL, 0);
    wr16(me + E_HITS, 0xF);
    wr8(BossPartHit, 0), wr8(BossBeaten, 0);
    wr16(me + E_STATE, 0xE);
    wr16(me + E_TIMER, 0xC8);
    wr8(me + OBJ_FRAME + 1, 7);
    wr32(me + E_TARGET, PlayerPick());
    wr32(me + OBJ_DX, 0);
    wr32(me + OBJ_DY, 0);
    ObjectSpawnChild(TaskBoss19Halo);
    ObjectSpawnChild(TaskBoss19HandL);
    ObjectSpawnChild(TaskBoss19HandR);
    do {
        Boss19CThink();
        BossAtSet();
    } while (!ObjectStep());
    Boss19End();
}

/* $6F18: a raindrop: after its wait, from the top at a random x, falling
   faster to 4 pixels a frame until $F0. */
static void TaskBoss19Drop(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(ShotEpoch);
    WaitTicks((int16_t)rd16(me + B_AUX));
    wr8(me + OBJ_FRAME, 0x1B);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0xFF);
    if ((int8_t)RandomNext() < 0)
        ObjFlags(1, 0);
    ObjectAnim(0x6FA4, 5);
    wr16(me + OBJ_X, RandomNext() & 0xFF);
    wr16(me + OBJ_Y, 0xFFF8);
    wr32(me + OBJ_DY, 0);
    do {
        int32_t dy = (int32_t)rd32(me + OBJ_DY) + 0x2000;
        if (dy > 0x40000)
            dy = 0x40000;
        wr32(me + OBJ_DY, (uint32_t)dy);
        AddY32(dy);
        uint32_t p = PlayerTouching(0x14, 0x14);
        if (p)
            wr8(p + P_DYING, 0xFF);
        if (ObjectStep())
            break;
    } while (ObjY() <= 0xF0);
    ObjectExit();
}

/* $6EF6: eight raindrops, $B frames apart. */
static void Boss19Rain(void)
{
    for (uint16_t n = 8; n; n--)
        wr16(ObjectAlloc(0, TaskBoss19Drop) + B_AUX, (uint16_t)(n * 0xA + 1)); /* $53EA */
}

/* $7004: a fireball: after its wait, $3C higher, along its dx, dy; on the
   floor a pixel a frame along it until off the side. */
static void TaskBoss19Fireball(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(ShotEpoch);
    wr16(me + OBJ_Y, (uint16_t)(ObjY() - 0x3C));
    WaitTicks((int16_t)rd16(me + B_AUX));
    wr8(me + OBJ_FRAME, 0x1B);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0xFF);
    wr16(me + B_AUX, 0);
    do {
        uint16_t n = (uint16_t)(rd16(me + B_AUX) + 1);
        wr16(me + B_AUX, n);
        uint16_t f = n >> 3;
        if (f >= 3) {
            do
                f = RandomNext() & 3;
            while (!f);
            f = (uint16_t)(f + 2);
        }
        wr8(me + OBJ_FRAME + 1, (uint8_t)(f + 3));
        if (!rd8(ObjectsHidden))
            wr8(me + OBJ_FLAGS, rd8(me + OBJ_FLAGS) ^ 1);
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
        wr32(me + OBJ_Y, rd32(me + OBJ_Y) + rd32(me + OBJ_DY));
        uint32_t p = PlayerTouching(0x10, 0x10);
        if (p)
            wr8(p + P_DYING, 0xFF);
        if (ObjectStep())
            break;
        if (ObjY() > 0xC8) {
            wr32(me + OBJ_DX, (int16_t)rd16(me + OBJ_DX) < 0 ? 0xFFFF0000u : 0x10000u);
            wr32(me + OBJ_DY, 0);
        }
    } while (rd16(me + OBJ_X) < 0x100);
    ObjectExit();
}

/* $6FA8: six fireballs at its player, $C frames apart, then the other
   player next time. */
static void Boss19Fire(void)
{
    uint32_t me = CurrentTask;
    wr16(me + OBJ_DY, 1);
    uint32_t p = rd32(me + E_TARGET);
    wr32(me + OBJ_DX, (uint32_t)(int32_t)(int16_t)(rd16(p + P_X) - ObjX()) << 9);
    for (uint16_t n = 6; n; n--) {
        uint32_t o = ObjectAlloc(0, TaskBoss19Fireball); /* $53EA */
        wr32(o + E_TARGET, rd32(me + E_TARGET));
        wr32(o + OBJ_DX, rd32(me + OBJ_DX));
        wr32(o + OBJ_DY, rd32(me + OBJ_DY));
        wr16(o + B_AUX, (uint16_t)(n * 0xC + 1));
    }
    wr32(me + E_TARGET, PlayerOther(rd32(me + E_TARGET)));
}

/* $6DD2: the last form's mouth opening over $C8 frames, round again; it
   spits fireballs at $46. */
static void TaskBoss19Mouth(void)
{
    uint32_t me = CurrentTask;
    wr16(me + B_AUX, 0xC8);
    Boss19WaitPose();
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0);
    for (;;) {
        Boss19AtBoss();
        if (rd16(BossPose))
            break;
        uint16_t n = (uint16_t)((rd16(me + B_AUX) - 1) & 0xFF);
        wr16(me + B_AUX, n);
        uint8_t f = n > 0x8C ? 0x17 : n > 0x6E ? 0x18 : n > 0x50 ? 0x19 : 0x1A;
        if (n == 0x46)
            Boss19Fire();
        wr8(me + OBJ_FRAME + 1, f);
        if (ObjectStep())
            break;
    }
    ObjectExit();
}

/* $6E44: the last form's eyes: every $12C frames rain and a quake, the eyes
   shut over the frames before. Kept in the screen while unchanged. */
static void TaskBoss19Eyes(void)
{
    uint32_t me = CurrentTask;
    Boss19WaitPose();
    wr16(me + E_TIMER, 0xC8);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0);
    wr8(me + OBJ_FRAME + 1, 0x1B);
    for (;;) {
        Boss19AtBoss();
        if (rd16(BossPose))
            break;
        uint16_t t = (uint16_t)(rd16(me + E_TIMER) - 1);
        wr16(me + E_TIMER, t);
        if (!t) {
            Boss19Rain();
            Quake();
            wr16(me + E_TIMER, 0x12C);
        }
        uint16_t d = (uint16_t)(rd16(me + E_TIMER) - 3);
        uint8_t f = d < 0x14 ? 0x1D : d < 0x1E ? 0x1C : 0x1B;
        if (f == rd8(me + OBJ_FRAME + 1))
            ObjectVanish();
        else {
            ObjectReappear();
            wr8(me + OBJ_FRAME + 1, f);
        }
        if (ObjectStep())
            break;
    }
    ObjectReappear();
    ObjectExit();
}

/* $63BE: BossPose flickered with v every 8 ticks, $B times. */
static void Boss19Flicker(uint16_t v)
{
    wr16(CurrentTask + B_AUX, v);
    for (int n = 0xB; n; n--) {
        WaitTicks(8);
        wr16(BossPose, rd16(BossPose) ^ rd16(CurrentTask + B_AUX));
    }
}

/* $634C: the beaten boss changes a last time and falls to the floor, then
   its anim; after $C8 more frames it's gone. */
static void TaskBoss19Fall(void)
{
    uint32_t me = CurrentTask;
    wr16(SongRequest, 0);
    Boss19Parts();
    wr16(BossPose, 0xC);
    Boss19Flicker(7);
    Boss19Flicker(1);
    Boss19Flicker(3);
    wr16(BossPose, 0);
    wr8(me + OBJ_FRAME + 1, 1);
    wr32(me + OBJ_DY, 0);
    for (;;) {
        if (ObjectStep())
            goto out;
        wr32(me + OBJ_DY, rd32(me + OBJ_DY) + 0x2000);
        AddY32((int32_t)rd32(me + OBJ_DY));
        if (ObjY() >= 0xC0)
            break;
    }
    wr16(me + OBJ_Y, 0xC0);
    wr8(me + OBJ_FRAME + 1, 3);
    ObjectSteps(0x64);
    ObjectAnim(0x63DC, 0xA);
    ObjectSteps(0xC8);
out:
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) - 1));
    ObjectExit();
}

/* $633C: the game is won; the fall. */
static void Boss19Beaten(void)
{
    wr8(GameWon, 0xFF);
    wr16(EnemiesLeft, (uint16_t)(rd16(EnemiesLeft) + 1));
    ObjectSpawnChild(TaskBoss19Fall);
}

/* $6CBE: the last form. */
static void Boss19DThink(void)
{
    uint32_t me = CurrentTask;
    switch (rd16(me + E_STATE)) {
    case 0xE: /* $6CDC */
        Boss19ChangeIn(0x80, 0x70, 0xF, 0x16, 0xB);
        return;
    case 0xB: /* $6D62: still, in the screen */
        Boss19Hit(0x20, 0x60, 1, 0);
        FrameSet(0x16);
        ObjectVanish();
        return;
    case 9: /* $6D4A: its shots end, the fall, and $1F4 ticks on it's gone */
        wr16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
        ObjectReappear();
        Boss19Beaten();
        WaitTicks(0x1F4);
        wr16(me + OBJ_WATCHED, (uint16_t)(rd16(me + OBJ_WATCHED) - 1));
        return;
    }
}

/* $6C4A: the last form, with its mouth and eyes. */
static void TaskBoss19D(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(EnemyEpoch);
    ObjFlags(2, 0);
    wr16(me + TASK_PRIO, 0);
    wr16(me + B_COOL, 0);
    wr16(me + E_HITS, 0x28);
    wr8(BossPartHit, 0), wr8(BossBeaten, 0);
    wr16(me + E_STATE, 0xE);
    wr16(me + E_TIMER, 0xC8);
    wr8(me + OBJ_FRAME + 1, 0xC);
    wr32(me + E_TARGET, PlayerPick());
    wr32(me + OBJ_DX, 0);
    wr32(me + OBJ_DY, 0);
    ObjectSpawnChild(TaskBoss19Mouth);
    ObjectSpawnChild(TaskBoss19Eyes);
    do {
        Boss19DThink();
        BossAtSet();
    } while (!ObjectStep());
    Boss19End();
}

/* $82BE: an enemy, by type; until InGame they all wait. */
void TaskEnemy(void)
{
    uint8_t type = Kind();
    wr8(CurrentTask + OBJ_KIND, type);
    if (type == 0x16) {
        TaskBoss16();
        return;
    }
    if (type == 0x17) {
        TaskBoss17();
        return;
    }
    if (type == 0x18) {
        TaskBoss18();
        return;
    }
    if (type == 0x19) {
        TaskBoss19();
        return;
    }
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
    EnemyRun();
}
