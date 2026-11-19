#include "core.h"

/* Objects: VBL tasks in $18C-byte blocks, fields OBJ_* in ram.h. */

#define OBJ_SIZE 0x18C
#define ObjectsFrozen (Vars + 0x188A)

/* $5100 */
void ObjectWatch(uint32_t word)
{
    wr32(CurrentTask + OBJ_WATCH, word);
    wr16(CurrentTask + OBJ_WATCHED, rd16(word));
}

/* $50DA: nonzero once the watched word has changed. */
int ObjectExpired(void) { return rd16(CurrentTask + OBJ_WATCHED) != rd16(rd32(CurrentTask + OBJ_WATCH)); }

/* len bytes at off from the spawner's block, which for a $116-byte task
   reach past it, maybe into an ended task's stack (ResidueCopyHook). */
static void Inherit(uint32_t o, uint32_t me, uint32_t off, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++)
        wr8(o + off + i, rd8(me + off + i));
    if (ResidueCopyHook)
        ResidueCopyHook(o + off, me + off, len);
}

/* $53EC: a block on the VBL list, inheriting the spawner's watch, links,
   frame and position. */
uint32_t ObjectAlloc(int16_t prio, TaskFn entry)
{
    IntsOff();
    uint32_t o = SpawnTaskVbl(prio, OBJ_SIZE, entry), me = CurrentTask;
    if (!o)
        Untranslated("ObjectAlloc fails", 0x5464);
    wr32(o + OBJ_PARENT, 0);
    wr32(o + OBJ_CHILDREN, 0);
    wr32(o + OBJ_SIBLING, 0);
    wr32(o + OBJ_ANIM_START, 0);
    wr32(o + OBJ_ANIM, 0);
    wr16(o + OBJ_ANIM_TICKS, 0);
    wr16(o + OBJ_ANIM_LEFT, 0);
    wr32(o + OBJ_WATCH, rd32(me + OBJ_WATCH));
    wr16(o + OBJ_WATCHED, rd16(me + OBJ_WATCHED));
    Inherit(o, me, 0x15C, 8);
    wr8(o + OBJ_FLAGS, 0);
    wr8(o + 0x169, 0);
    Inherit(o, me, OBJ_FRAME, 2);
    Inherit(o, me, OBJ_X, 8);
    IntsOn();
    return o;
}

/* $5362: an object at 0, watching $140C(a6). */
uint32_t ObjectSpawn(TaskFn entry) { return ObjectSpawnPrio(0, entry); }

/* $5376: the same at priority prio. */
uint32_t ObjectSpawnPrio(int16_t prio, TaskFn entry)
{
    IntsOff();
    uint32_t o = ObjectAlloc(prio, entry); /* $53D4 for ObjectSpawn: would yield until it fits */
    wr32(o + OBJ_X, 0);
    wr32(o + OBJ_Y, 0);
    wr32(o + OBJ_WATCH, ObjectEpoch);
    wr16(o + OBJ_WATCHED, rd16(ObjectEpoch));
    IntsOn();
    return o;
}

/* $53D2: a child at 0 where the spawner is, the spawner's watch too. */
uint32_t ObjectSpawnChild(TaskFn entry) { return ObjectAlloc(0, entry); }

/* btst Dn,d2 with the row word in d2.w: past bit 15 it reads d2's upper
   half, which the task that ran before left (Yield saves no registers). */
int MapBit(uint16_t w, int16_t n)
{
    return ((uint32_t)LeftD2Hi << 16 | w) >> (n & 31) & 1;
}

/* $8C3E */
int CellsNear(uint32_t a, uint32_t b, int16_t dx, int16_t dy)
{
    int16_t x = (int16_t)(dx + ObjX());
    uint32_t r = sext16((uint16_t)(((int16_t)(dy + ObjY()) >> 4) * 2));
    uint16_t w = (uint16_t)(rd16(a + r) | rd16(b + r));
    int16_t right = (int16_t)(x + 6), left = (int16_t)(x - 6);
    if (right >= 0x100)
        right = 0xFF;
    if (left < 0)
        left = 0;
    return MapBit(w, (int16_t)(right >> 4)) || MapBit(w, (int16_t)(left >> 4));
}

/* $5476: unlinks children and parent, then TaskExit. */
void ObjectExit(void)
{
    if (rd32(CurrentTask + OBJ_CHILDREN)) /* $534A */
        Untranslated("ObjectExit children", 0x5350);
    if (rd32(CurrentTask + OBJ_PARENT)) /* $5308 */
        Untranslated("ObjectExit parent", 0x530E);
    TaskExit();
}

/* $5618: frames from anim, ticks each. */
void ObjectAnim(uint32_t anim, uint16_t ticks)
{
    wr32(CurrentTask + OBJ_ANIM_START, anim);
    wr32(CurrentTask + OBJ_ANIM, anim);
    wr16(CurrentTask + OBJ_ANIM_TICKS, ticks);
    wr16(CurrentTask + OBJ_ANIM_LEFT, 1);
}

/* $55CA: the next frame when the ticks run out; $FF loops, $FE stops, any
   other end byte stops and expires the object ($50E6: its watched copy
   moved off). */
static void ObjectAnimStep(void)
{
    uint32_t o = CurrentTask;
    wr16(o + OBJ_ANIM_LEFT, (uint16_t)(rd16(o + OBJ_ANIM_LEFT) - 1));
    if (rd16(o + OBJ_ANIM_LEFT))
        return;
    wr16(o + OBJ_ANIM_LEFT, rd16(o + OBJ_ANIM_TICKS));
    if (!rd16(o + OBJ_ANIM_LEFT))
        return;
    uint32_t at = rd32(o + OBJ_ANIM);
    uint8_t f = rd8(at++);
    if (f & 0x80) {
        if (f != 0xFF) {
            if (f != 0xFE)
                wr16(o + OBJ_WATCHED, (uint16_t)(rd16(o + OBJ_WATCHED) - 1));
            wr16(o + OBJ_ANIM_LEFT, 0);
            wr16(o + OBJ_ANIM_TICKS, 0);
            return;
        }
        at = rd32(o + OBJ_ANIM_START);
        f = rd8(at++);
    }
    wr8(o + OBJ_FRAME + 1, f);
    wr32(o + OBJ_ANIM, at);
}

/* $54E6: the object's frame into the list being drawn. */
static void ObjectDraw(void)
{
    uint32_t o = CurrentTask;
    if (rd8(ObjectsHidden) || rd8(o + OBJ_FLAGS) & 4)
        return;
    uint32_t f = BankFrame(rd16(o + OBJ_FRAME));
    if (!f)
        return;
    if (rd8(o + OBJ_FLAGS) & 1)
        f = FrameMirrorGet(f);
    LeftD2Hi = 0; /* $5512: moveq #0,d2, the window's top */
    int16_t x = (int16_t)rd16(o + OBJ_X), y = (int16_t)rd16(o + OBJ_Y);
    int16_t bottom = rd8(BossStageOn) ? 0xD0 : 0xE0; /* $551E */
    uint32_t other = rd32(CopperListOther), shown = rd32(CopperList), screen = rd32(BlitSource);
    if (rd8(o + OBJ_FLAGS) & 0x20) { /* $5542: drawn into the screen too, that entry on the shown list */
        SpriteDraw(f, x, y, bottom, other);
        uint32_t from = rd32(screen + 4);
        SpriteDraw(f, x, y, bottom, screen);
        uint32_t n = rd32(screen + 4) - from;
        if (!n)
            return;
        wr32(screen + 4, from);
        wr16(from, 0); /* before the copy: the shown list gets a 0 size, which ends its queue */
        uint32_t to = rd32(shown + 4);
        wr32(shown + 4, to + n);
        for (; n; n -= 2, from += 2, to += 2)
            wr16(to, rd16(from));
        LeftA3 = shown;
        return;
    }
    if (rd8(o + OBJ_FLAGS) & 0x40) { /* $558A: its entry on the shown list and the screen too */
        uint32_t from = rd32(other + 4);
        SpriteDraw(f, x, y, bottom, other);
        uint32_t n = rd32(other + 4) - from, a = rd32(shown + 4), b = rd32(screen + 4);
        if (!n)
            return;
        wr32(shown + 4, a + n);
        wr32(screen + 4, b + n);
        for (; n; n -= 2, from += 2, a += 2, b += 2) {
            wr16(a, rd16(from));
            wr16(b, rd16(from));
        }
        wr16(a, 0);
        wr16(b, 0);
        LeftA3 = screen;
        return;
    }
    SpriteDraw(f, x, y, bottom, other);
}

/* $5CFA: a frame, then frames while ObjectsHidden; $5CFE without the first. */
static void ObjectStepShown(int step)
{
    if (step)
        ObjectStep();
    while (rd8(ObjectsHidden))
        ObjectStep();
}

/* $5CB8: drawn into the screen for a frame, then hidden: it stays there as
   background. */
void ObjectVanish(void)
{
    uint32_t o = CurrentTask;
    uint8_t f = rd8(o + OBJ_FLAGS);
    wr8(o + OBJ_FLAGS, f | 0x10);
    if (f & 0x10)
        return;
    ObjectStepShown(0);
    wr8(o + OBJ_FLAGS, rd8(o + OBJ_FLAGS) | 0x20);
    ObjectStepShown(1);
    wr8(o + OBJ_FLAGS, (rd8(o + OBJ_FLAGS) & ~0x20) | 4);
}

/* $5CD8: shown again, its place in the screen restored from the boss
   stage's second screen. */
void ObjectReappear(void)
{
    uint32_t o = CurrentTask;
    uint8_t f = rd8(o + OBJ_FLAGS);
    wr8(o + OBJ_FLAGS, f & ~0x10);
    if (!(f & 0x10))
        return;
    ObjectStepShown(0);
    wr8(o + OBJ_FLAGS, (rd8(o + OBJ_FLAGS) & ~4) | 0x40);
    ObjectStepShown(1);
    wr8(o + OBJ_FLAGS, rd8(o + OBJ_FLAGS) & ~0x40);
    ObjectStepShown(1);
}

/* $54BC: one frame of an object: animate, draw, priority by y, yield;
   while ObjectsFrozen, only drawn.
   Nonzero when its watched word has changed. */
int ObjectStep(void)
{
    while (rd8(ObjectsFrozen)) { /* $54B6: drawn where it stands, a frame at a time */
        ObjectDraw();
        Yield();
    }
    if (ObjectExpired())
        return 1;
    ObjectAnimStep();
    ObjectDraw();
    if (!(rd8(CurrentTask + OBJ_FLAGS) & 2))
        wr16(CurrentTask + TASK_PRIO, rd16(CurrentTask + OBJ_Y));
    Yield();
    return ObjectExpired();
}

/* $549E: up to n steps, fewer if the watched word moves. Nonzero when it
   has. */
int ObjectSteps(uint16_t n)
{
    while (n--)
        if (ObjectStep())
            break;
    return ObjectExpired();
}

/* $54B0: steps until the watched word moves. */
void ObjectStepUntil(void)
{
    while (!ObjectStep())
        ;
}

/* $8C04, $9BC8: onto a lift in use whose top is at its feet, within 4
   pixels up or down and 9 across; nonzero if so. */
int ObjectOnLift(void)
{
    uint32_t me = CurrentTask;
    wr8(me + OBJ_ON_LIFT, 0);
    for (uint32_t l = Lifts; l <= Lifts + 6; l += 6) {
        int16_t top = (int16_t)rd16(l + 4);
        if (!rd8(l) || top <= 0x10)
            continue;
        int16_t dy = (int16_t)(ObjY() + 0x18 - top), dx = (int16_t)(ObjX() - (int16_t)rd16(l + 2));
        if ((uint16_t)(dy < 0 ? -dy : dy) >= 5 || (uint16_t)(dx < 0 ? -dx : dx) >= 0xA)
            continue;
        wr16(me + OBJ_Y, (uint16_t)(top - 0x1C));
        wr8(me + OBJ_ON_LIFT, 0xFF);
        return 1;
    }
    return 0;
}

/* $5606 */
void ObjectAnimStop(void)
{
    wr32(CurrentTask + OBJ_ANIM_START, 0);
    wr32(CurrentTask + OBJ_ANIM, 0);
    wr16(CurrentTask + OBJ_ANIM_TICKS, 0);
    wr16(CurrentTask + OBJ_ANIM_LEFT, 0);
}

/* $4E4E: the "Loading" figure in the colours of whoever's in, walking
   until the level count moves on. */
void TaskLoading(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(LevelCount);
    wr16(me + OBJ_X, 0x80);
    wr16(me + OBJ_Y, 0x48);
    uint32_t p = Player1, q = Player2;
    if (rd8(TickCount + 3) & 1)
        p = Player2, q = Player1;
    if (!rd8(p))
        p = q;
    wr8(me + OBJ_FRAME, rd8(p + 4));
    ObjectAnim(0x4EC6, 0xA);
    wr32(me + OBJ_DX, 0);
    do {
        if (!(rd16(TickCount + 2) & 0x1FFF)) { /* $4E98: every $2000th tick it walks off, its way */
            ObjectAnim(0x4EDF, 5);
            wr32(me + OBJ_DX, rd8(me + OBJ_FLAGS) & 1 ? 0x10000u : 0xFFFF0000u);
        }
        wr32(me + OBJ_X, rd32(me + OBJ_X) + rd32(me + OBJ_DX));
    } while (!ObjectStep());
    ObjectExit();
}

/* $9AC8: once the level's enemies are gone, $C8 frames (a quarter of
   that with no bonuses out; none in a demo or with $3522(a6)), then the
   level is over. Ends early if the epoch moves on or it's over already. */
void TaskLevelEnd(void)
{
    ObjectWatch(ObjectEpoch);
    for (int16_t n = 0xC8;;) {
        WaitFrame();
        if (ObjectExpired() || rd8(LevelOver))
            TaskExit();
        if (rd16(EnemiesLeft))
            continue;
        if (rd8(DemoMode) || rd8(Vars + 0x3522))
            break;
        n = (int16_t)(n - (rd16(Vars + 0x15D6) ? 1 : 4)); /* bonuses out */
        if (n <= 0)
            break;
    }
    wr8(LevelOver, 0xFF);
    TaskExit();
}

/* $9A54, $9A5C: a message (frame $1500 or $1501) at the top or the middle
   of the play area, 3 steps. */
static void FlowersMessage(uint16_t frame, uint16_t y)
{
    wr16(CurrentTask + OBJ_FRAME, frame);
    wr16(CurrentTask + OBJ_Y, y);
    wr16(CurrentTask + OBJ_X, 0x7F);
    wr8(CurrentTask + OBJ_FLAGS, rd8(CurrentTask + OBJ_FLAGS) | 2);
    ObjectSteps(3);
    ObjectExit();
}
static void TaskFlowersMessage1(void) { FlowersMessage(0x1500, 0x50); }
static void TaskFlowersMessage2(void) { FlowersMessage(0x1501, 0x90); }

/* $99DC: the last flower picked, enemies left and no hurry yet: the two
   messages and song 3, everything frozen $28 ticks, then the enemies' shots
   end and the hurry pauses for ($46 - level) * 16 ticks; then the level's
   song, and $32 ticks on the hurry runs again and shots end once more. */
void TaskFlowersAll(void)
{
    ObjectWatch(ObjectEpoch);
    if (!rd8(HurryOn) && rd16(EnemiesLeft)) {
        ObjectSpawnPrio(0x1F4, TaskFlowersMessage1);
        ObjectSpawnPrio(0x1F4, TaskFlowersMessage2);
        wr16(SongRequest, 3);
        wr8(ObjectsFrozen, 0xFF);
        WaitTicks(0x28);
        wr8(ObjectsFrozen, 0);
        wr8(HurryPaused, 0xFF);
        wr16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
        WaitTicks((int16_t)((uint16_t)(0x46 - rd16(LevelIndex)) << 4));
        if (!ObjectExpired()) {
            wr16(SongRequest, rd16(SongLevel));
            WaitTicks(0x32);
            if (!ObjectExpired()) {
                wr8(HurryPaused, 0);
                wr16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
            }
        }
    }
    TaskExit();
}

/* $9A82: after $BB8 ticks (not counting while $1885(a6) is set), hurry
   ($9AA4): the enemies take their hurry look ($1884, EnemyLook), and $5DC
   ticks on their epoch moves on, which ends them. */
void TaskHurry(void)
{
    ObjectWatch(ObjectEpoch);
    for (uint16_t n = 0xBB8;;) {
        WaitFrame();
        if (ObjectExpired())
            TaskExit();
        if (!rd8(HurryPaused) && !--n)
            break;
    }
    wr8(HurryPaused, 0);
    wr8(HurryOn, 0xFF);
    for (uint16_t n = 0x5DC; n; n--) {
        WaitFrame();
        if (ObjectExpired())
            TaskExit();
    }
    wr16(EnemyEpoch, (uint16_t)(rd16(EnemyEpoch) + 1));
    TaskExit();
}
