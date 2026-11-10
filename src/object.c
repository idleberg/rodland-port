#include "core.h"

/* Objects: VBL tasks in $18C-byte blocks. Past the task fields: +8 a word
   to watch and +$C its value at spawn (the object ends when it changes),
   +$116.. parent and child links, +$122 x and +$126 y (16.16), +$12A x
   speed, +$145 flags (bit 0 mirrored, 1 keep priority, 2 hidden, 5/6 other
   draws), +$146 bank and +$147 frame, +$148 animation cursor, +$14C its
   start, +$150 ticks left, +$154 ticks a frame. */

#define OBJ_SIZE 0x18C

/* $5100 */
static void ObjectWatch(uint32_t word)
{
    wr32(CurrentTask + 8, word);
    wr16(CurrentTask + 0xC, rd16(word));
}

/* $50DA: nonzero once the watched word has changed. */
static int ObjectExpired(void) { return rd16(CurrentTask + 0xC) != rd16(rd32(CurrentTask + 8)); }

/* $53EC: a block on the VBL list, inheriting the spawner's watch, links,
   frame and position. */
static uint32_t ObjectAlloc(int16_t prio, TaskFn entry)
{
    IntsOff();
    uint32_t o = SpawnTaskVbl(prio, OBJ_SIZE, entry), me = CurrentTask;
    if (!o)
        Untranslated("ObjectAlloc fails", 0x5464);
    static const uint16_t clear32[] = {0x116, 0x11A, 0x11E, 0x14C, 0x148};
    for (size_t i = 0; i < sizeof clear32 / sizeof *clear32; i++)
        wr32(o + clear32[i], 0);
    wr16(o + 0x154, 0);
    wr16(o + 0x150, 0);
    wr32(o + 8, rd32(me + 8));
    wr16(o + 0xC, rd16(me + 0xC));
    wr32(o + 0x15C, rd32(me + 0x15C));
    wr32(o + 0x160, rd32(me + 0x160));
    wr8(o + 0x145, 0);
    wr8(o + 0x169, 0);
    wr16(o + 0x146, rd16(me + 0x146));
    wr32(o + 0x122, rd32(me + 0x122));
    wr32(o + 0x126, rd32(me + 0x126));
    IntsOn();
    return o;
}

/* $5362: an object at 0, watching $140C(a6). */
uint32_t ObjectSpawn(TaskFn entry)
{
    IntsOff();
    uint32_t o = ObjectAlloc(0, entry); /* $53D4: would yield until it fits */
    wr32(o + 0x122, 0);
    wr32(o + 0x126, 0);
    wr32(o + 8, Vars + 0x140C);
    wr16(o + 0xC, rd16(Vars + 0x140C));
    IntsOn();
    return o;
}

/* $5476: unlinks children and parent, then TaskExit. */
static void ObjectExit(void)
{
    if (rd32(CurrentTask + 0x11A)) /* $534A */
        Untranslated("ObjectExit children", 0x5350);
    if (rd32(CurrentTask + 0x116)) /* $5308 */
        Untranslated("ObjectExit parent", 0x530E);
    TaskExit();
}

/* $5618: frames from anim, ticks each. */
static void ObjectAnim(uint32_t anim, uint16_t ticks)
{
    wr32(CurrentTask + 0x14C, anim);
    wr32(CurrentTask + 0x148, anim);
    wr16(CurrentTask + 0x154, ticks);
    wr16(CurrentTask + 0x150, 1);
}

/* $55CA: the next frame when the ticks run out; $FF loops. */
static void ObjectAnimStep(void)
{
    uint32_t o = CurrentTask;
    wr16(o + 0x150, (uint16_t)(rd16(o + 0x150) - 1));
    if (rd16(o + 0x150))
        return;
    wr16(o + 0x150, rd16(o + 0x154));
    if (!rd16(o + 0x150))
        return;
    uint32_t at = rd32(o + 0x148);
    uint8_t f = rd8(at++);
    if (f & 0x80) {
        if (f != 0xFF)
            Untranslated("ObjectAnimStep end", 0x55E4);
        at = rd32(o + 0x14C);
        f = rd8(at++);
    }
    wr8(o + 0x147, f);
    wr32(o + 0x148, at);
}

/* $C292: frame f at (x, y) within [top, bottom) and [left, right), queued
   on list and cookie-cut into its bitplanes. */
static void SpriteDraw(uint32_t f, int16_t x, int16_t y, int16_t top, int16_t bottom, int16_t left, int16_t right,
                       uint32_t list)
{
    x = (int16_t)(x - (int16_t)rd16(f + 4));
    y = (int16_t)(y - (int16_t)rd16(f + 6));
    int16_t width = (int16_t)rd16(f);
    if (x >= right || (int16_t)(x + width) <= left)
        return;
    int16_t cutl = (int16_t)(left - x), cutr = (int16_t)(width + x - right);
    if (cutl < 0)
        cutl = 0;
    if (cutr < 0)
        cutr = 0;
    uint16_t skipl = (uint16_t)(((uint16_t)cutl >> 4) * 2), skipr = (uint16_t)(((uint16_t)cutr >> 4) * 2);
    wr16(Vars + 0x155E, skipl);
    wr16(Vars + 0x1560, skipr);
    int16_t cutt = (int16_t)(top - y);
    if (cutt < 0)
        cutt = 0;
    int16_t rows = (int16_t)(bottom - y), height = (int16_t)rd16(f + 2);
    if (rows > height)
        rows = height;
    y = (int16_t)(y + cutt);
    rows = (int16_t)(rows - cutt);
    if (rows <= 0)
        return;
    uint16_t off = (uint16_t)(((x >> 3) & ~1) + (int16_t)(y * 0x22));
    uint32_t dst = (uint32_t)(int16_t)off + (uint32_t)(int16_t)skipl;
    uint16_t row = (uint16_t)(rd16(f + 0x10) * 2);
    if (cutt)
        Untranslated("SpriteDraw top clip", 0xC302); /* src += cutt rows */
    uint32_t src = (uint32_t)(int16_t)skipl;
    uint32_t mask = src + rd32(f + 8);
    src += f + 0x16;
    uint16_t words = (uint16_t)((int16_t)(uint16_t)(row - skipl - skipr) >> 1);
    uint16_t shift = (uint16_t)(x & 0xF);
    if (skipr || (int16_t)shift > (int16_t)rd16(f + 0x14))
        Untranslated("SpriteDraw extra word", 0xC334); /* last word masked, mod -2, a word more */
    uint32_t masks = 0xFFFFFFFFu;
    uint16_t smod = (uint16_t)(skipl + skipr);
    shift = (uint16_t)(shift << 12);
    uint32_t con = (uint32_t)(shift | 0xFCA) << 16 | shift;
    uint16_t dmod = (uint16_t)(0x22 - words * 2);
    uint16_t size = (uint16_t)(((uint16_t)rows << 6) + words);
    uint16_t plane = rd16(f + 0x12);
    uint32_t q = rd32(list + 4);
    wr16(q, size);
    wr16(q + 2, dmod);
    wr16(q + 4, (uint16_t)dst);
    wr16(q + 6, 0);
    wr32(list + 4, q + 6);
    dst += rd32(list);
    for (int p = 0; p < 4; p++, dst += 0x1DC0, src += (uint32_t)(int16_t)plane)
        BlitStart(con, masks, dst, src, mask, dst, dmod, smod, smod, dmod, size);
}

/* $54E6: the object's frame into the list being drawn. */
static void ObjectDraw(void)
{
    uint32_t o = CurrentTask;
    if (rd8(Vars + 0x1498) || rd8(o + 0x145) & 4)
        return;
    uint32_t f = BankFrame(rd16(o + 0x146));
    if (!f)
        return;
    if (rd8(o + 0x145) & 1)
        f = FrameMirrorGet(f);
    if (rd8(Vars + 0x351F))
        Untranslated("ObjectDraw short screen", 0x551E); /* bottom $D0 */
    int16_t bottom = 0xE0;
    if (rd8(o + 0x145) & 0x60)
        Untranslated("ObjectDraw both lists", rd8(o + 0x145) & 0x20 ? 0x5542 : 0x558A);
    SpriteDraw(f, (int16_t)rd16(o + 0x122), (int16_t)rd16(o + 0x126), 0, bottom, 0, 0x100, rd32(CopperListOther));
}

/* $54BC: one frame of an object: animate, draw, priority by y, yield.
   Nonzero when its watched word has changed. */
static int ObjectStep(void)
{
    if (rd8(Vars + 0x188A))
        Untranslated("ObjectStep frozen", 0x54B6);
    if (ObjectExpired())
        return 1;
    ObjectAnimStep();
    ObjectDraw();
    if (!(rd8(CurrentTask + 0x145) & 2))
        wr16(CurrentTask + TASK_PRIO, rd16(CurrentTask + 0x126));
    Yield();
    return ObjectExpired();
}

/* $4E4E: the "Loading" figure in the colours of whoever's in, walking
   until the level count moves on. */
void TaskLoading(void)
{
    uint32_t me = CurrentTask;
    ObjectWatch(Vars + 0x1414);
    wr16(me + 0x122, 0x80);
    wr16(me + 0x126, 0x48);
    uint32_t p = Player1, q = Player2;
    if (rd8(Vars + 0x140B) & 1)
        p = Player2, q = Player1;
    if (!rd8(p))
        p = q;
    wr8(me + 0x146, rd8(p + 4));
    ObjectAnim(0x4EC6, 0xA);
    wr32(me + 0x12A, 0);
    do {
        if (!(rd16(Vars + 0x140A) & 0x1FFF))
            Untranslated("TaskLoading turn", 0x4E98);
        wr32(me + 0x122, rd32(me + 0x122) + rd32(me + 0x12A));
    } while (!ObjectStep());
    ObjectExit();
}

/* $82BE: an enemy, by type; until InGame they all wait. */
void TaskEnemy(void)
{
    uint8_t type = rd8(CurrentTask + 0x146);
    wr8(CurrentTask + 0x16A, type);
    if (type >= 0x16 && type <= 0x19)
        Untranslated("TaskEnemy type", 0x6106);
    ObjectWatch(Vars + 0x1412);
    do
        Yield();
    while (!rd8(InGame));
    Untranslated("TaskEnemy", 0x82F8);
}

/* $9AC8: waits for the level's enemies to be gone. */
void TaskLevelEnd(void)
{
    ObjectWatch(Vars + 0x140C);
    do {
        WaitFrame();
        if (ObjectExpired() || rd8(Vars + 0x3521))
            Untranslated("TaskLevelEnd exit", 0x9B06);
    } while (rd16(Vars + 0x15D4));
    Untranslated("TaskLevelEnd", 0x9AEA);
}

/* $9A82: after $BB8 ticks (not counting while $1885(a6) is set), hurry. */
void TaskHurry(void)
{
    ObjectWatch(Vars + 0x140C);
    for (uint16_t n = 0xBB8;;) {
        WaitFrame();
        if (ObjectExpired())
            TaskExit();
        if (!rd8(Vars + 0x1885) && !--n)
            break;
    }
    Untranslated("TaskHurry", 0x9AA4);
}
