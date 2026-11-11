#include "core.h"

/* Enemies ($82BE), as far as master1's first in-game frames run them:
   appearing, then walking the floors and turning at cell centres. Every
   other state, and the checks for rods, players, lifts and freezes that
   find nothing in those frames, stop as untranslated. */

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

/* $8D6C, $8CA4, $8EBC, $8C72: a rod's beam, a player holding or rodding
   it, a player it touches. Each one found stops: none in these frames. */
static void EnemyHits(void)
{
    for (uint32_t b = Beams; b <= Beams + 0x1A; b += 0x1A)
        if (rd8(b))
            Untranslated("EnemyHits beam", 0x8E2A);
    for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN) {
        if (rd8(p) && rd32(p + P_HOLD))
            Untranslated("EnemyHits held", 0x8DAE);
        if (rd8(p + P_HIT))
            Untranslated("EnemyHits touch", 0x8F0A);
        if (rd8(p) && rd8(p + P_FLAG2))
            Untranslated("EnemyHits carried", 0x8DF0);
    }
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

/* $8FAE: counts E_WAIT down; what it checks once that's out stops. */
static void EnemyWaitTick(void)
{
    uint16_t t = rd16(CurrentTask + E_WAIT);
    if (!t)
        Untranslated("EnemyWaitTick out", 0x8FBC);
    wr16(CurrentTask + E_WAIT, (uint16_t)(t - 1));
}

/* $9192: below speed $18, counts E_CHARGE down; a speed-up once it's out
   stops. */
static void EnemyChargeTick(void)
{
    if (Kind() == 0xD)
        Untranslated("EnemyChargeTick kind $D", 0x91FE);
    if (rd16(CurrentTask + E_SPEED) >= 0x18)
        return;
    if (rd16(EnemiesLeft) == 1)
        Untranslated("EnemyChargeTick last", 0x91B8);
    wr16(CurrentTask + E_CHARGE, (uint16_t)(rd16(CurrentTask + E_CHARGE) - 1));
    if (!rd16(CurrentTask + E_CHARGE))
        Untranslated("EnemyChargeTick out", 0x91B0);
}

/* $93D4 (left), $9398 (right): along the floor, unless at the edge or the
   floor ends a cell that way. */
static int EnemyGoAlong(int right)
{
    int16_t step = right ? 0x10 : -0x10;
    if (right ? ObjX() >= 0xF0 : ObjX() <= 0x10)
        return 0;
    if (!FloorNear(0, 0xF) && FloorNear(step, 0xF))
        Untranslated("EnemyGoAlong floor ends", right ? 0x93B4 : 0x93F0); /* then refuses */
    wr8(CurrentTask + E_DIR, right ? 2 : 0);
    wr16(CurrentTask + E_STATE, 0);
    ObjFlags(right ? 1 : 0, right ? 0 : 1);
    wr16(CurrentTask + E_TIMER, 4);
    return 1;
}

/* $934C (up, pc $935E), $9372 (down, pc $9384): onto a ladder, which
   stops. */
static int EnemyGoLadder(int16_t dy, uint32_t pc)
{
    if (Kind() != 8 && LadderNear(0, dy))
        Untranslated("EnemyGoLadder", pc);
    return 0;
}

/* $9324: dir, unless blocked or back the way it came. */
static int EnemyTry(uint16_t dir)
{
    dir &= 3;
    if (dir == rd8(CurrentTask + E_BLOCKED) || dir == (rd8(CurrentTask + E_DIR) ^ 2))
        return 0;
    switch (dir) {
    case 0: return EnemyGoAlong(0);
    case 1: return EnemyGoLadder(0xF, 0x935E);
    case 2: return EnemyGoAlong(1);
    default: return EnemyGoLadder(0x10, 0x9384);
    }
}

/* $9292: the four ways round from the one after trail. */
static void EnemyChooseDir(uint8_t trail)
{
    wr8(CurrentTask + E_BLOCKED, 0xFF);
    uint8_t k = Kind();
    if (k == 3 || k == 0xB)
        Untranslated("EnemyChooseDir kind 3/$B", 0x92A8);
    if (k == 0xF || k == 9 || k == 0xC)
        Untranslated("EnemyChooseDir kind $F/9/$C", 0x92DC);
    for (uint16_t i = 1; i <= 4; i++)
        if (EnemyTry((uint16_t)(trail + i)))
            return;
    Untranslated("EnemyChooseDir back", 0x9316);
}

/* $94FA: player 1's position, raised or lowered for kinds 3 and $A. */
static int16_t EnemyTargetY(void)
{
    if (Kind() == 3 || Kind() == 0xA)
        Untranslated("EnemyTargetY kind", 0x950E);
    return (int16_t)rd16(Player1 + P_Y);
}

/* $9236: every 4 frames at a cell centre on a floor, a new way from the
   cell's trail, which it then leaves its own way in. */
static void EnemyTurn(void)
{
    int16_t t = (int16_t)(rd16(CurrentTask + E_TIMER) - 1);
    wr16(CurrentTask + E_TIMER, (uint16_t)t);
    if (t >= 0 || ObjY() & 0xF || !FloorNear(0, 0x10) || (ObjX() + 8) & 0xE)
        return;
    if (EnemyTargetY() < ObjY()) /* $9468 */
        Untranslated("EnemyTurn towards", 0x9472);
    if (rd16(rd32(CurrentTask + E_TARGET) + P_Y) == (uint16_t)ObjY()) /* $940A */
        Untranslated("EnemyTurn level with", 0x9418);
    uint32_t cell = Trails + sext16((uint16_t)(((ObjX() + 8) >> 4) + ((ObjY() + 8) & 0xF0)));
    EnemyChooseDir(rd8(cell));
    wr8(cell, rd8(CurrentTask + E_DIR));
}

/* $83EE: state 0, along the floor at E_SPEED. */
static void EnemyWalk(void)
{
    EnemyLook();
    EnemyHits();
    EnemyLifts();
    if (EnemyFall()) { /* $8464 */
        if (Kind() == 8)
            Untranslated("EnemyWalk fall kind 8", 0x8478);
        ObjectAnimStop();
        wr8(CurrentTask + OBJ_FRAME + 1, 0xE);
        return;
    }
    EnemyWaitTick();
    EnemyChargeTick();
    int32_t dx = (int32_t)((uint32_t)rd16(CurrentTask + E_SPEED) << 16) >> 4;
    if (!(rd8(CurrentTask + OBJ_FLAGS) & 1))
        dx = -dx;
    wr32(CurrentTask + OBJ_X, rd32(CurrentTask + OBJ_X) + (uint32_t)dx);
    if (rd32(CurrentTask + OBJ_ANIM_START) != 0x84C3)
        ObjectAnim(0x84C3, (uint16_t)((int16_t)(0x24 - rd16(CurrentTask + E_SPEED)) >> 2));
    EnemyTurn();
}

/* $8398 */
static void EnemyThink(void)
{
    uint16_t s = rd16(CurrentTask + E_STATE);
    if (s)
        Untranslated("EnemyThink state", 0x83A4);
    EnemyWalk();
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
