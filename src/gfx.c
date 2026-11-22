#include "core.h"

/* Display-side routines: the blit queue, copper list swap, palette fades and
   the text routines. Each copper list struct (CopperList, CopperListOther)
   starts with its bitplane base, then the queue's write pointer at +4; the
   queue itself is at +$1B0 (COPPER_QUEUE), entries of size, modulo,
   offset, ended by 0. */

#define SpriteSkipL (Vars + 0x155E) /* SpriteDraw's bytes cut off at the left */
#define SpriteSkipR (Vars + 0x1560)
#define TextScreen (Vars + 0x18C0)
#define TextBitmap (Vars + 0x18C8) /* 2 planes, $380 apart, 32 bytes a row */
#define FONT 0x1B04u

static void CustomLong(uint16_t reg, uint32_t v)
{
    CustomWrite(reg, (uint16_t)(v >> 16));
    CustomWrite((uint16_t)(reg + 2), (uint16_t)v);
}

/* $C39E: d1 = BLTCON0/1, d2 = first/last word masks, a1..a4 = C, B, A, D
   pointers, d3..d6 = C, B, A, D modulos, d7 = BLTSIZE. */
void BlitStart(uint32_t con, uint32_t masks, uint32_t c, uint32_t b, uint32_t a, uint32_t d, uint16_t cmod,
               uint16_t bmod, uint16_t amod, uint16_t dmod, uint16_t size)
{
    CustomWrite(BLTADAT, 0xFFFF);
    CustomLong(BLTCON0, con);
    CustomLong(BLTAFWM, masks);
    CustomLong(BLTCPTH, c);
    CustomLong(BLTBPTH, b);
    CustomLong(BLTAPTH, a);
    CustomLong(BLTDPTH, d);
    CustomWrite(BLTCMOD, cmod);
    CustomWrite(BLTBMOD, bmod);
    CustomWrite(BLTAMOD, amod);
    CustomWrite(BLTDMOD, dmod);
    CustomWrite(BLTSIZE, size);
}

/* $C3CA: copies each queued rectangle of all 4 planes from src's bitplanes
   to dst's, then empties dst's queue. B is unused, so its modulo is
   whatever the original's d4 held; the port writes 0. */
static void BlitQueueRun(uint32_t src, uint32_t dst)
{
    LeftD2Hi = 0xFFFF; /* $C3D6: moveq #-1,d2 */
    uint32_t from = rd32(src), to = rd32(dst), q = dst + COPPER_QUEUE;
    uint16_t size;
    while ((size = rd16(q)) != 0) {
        uint16_t mod = rd16(q + 2);
        int16_t off = (int16_t)rd16(q + 4);
        q += 6;
        uint32_t a = from + (uint32_t)off, d = to + (uint32_t)off;
        for (int plane = 0; plane < 4; plane++, a += 0x1DC0, d += 0x1DC0)
            BlitStart(0x09F00000u, 0xFFFFFFFFu, to, from, a, d, 0x1DC0, 0, mod, mod, size);
    }
    wr16(dst + COPPER_QUEUE, 0);
    wr32(dst + 4, dst + COPPER_QUEUE);
}

/* $BCD6 */
static void BlitQueuePut(uint32_t list, uint16_t size, uint16_t mod, uint16_t off)
{
    uint32_t at = rd32(list + 4);
    wr16(at, size);
    wr16(at + 2, mod);
    wr16(at + 4, off);
    wr16(at + 6, 0);
    wr32(list + 4, at + 6);
}

/* $BCAE: queues one rectangle for both lists. */
void BlitQueueAdd(uint16_t size, uint16_t mod, uint16_t off)
{
    IntsOff();
    BlitQueuePut(CopperListA, size, mod, off);
    BlitQueuePut(CopperListB, size, mod, off);
    IntsOn();
}

/* $BCE8: yields until TaskRender has run both queues. */
void BlitQueueWait(void)
{
    while (rd32(CopperListA + 4) != CopperListA + COPPER_QUEUE || rd32(CopperListB + 4) != CopperListB + COPPER_QUEUE)
        Yield();
}

/* $BA14: copies a picture of width x height pixels, planes stride bytes
   apart in src, to the screen at $89C(a6) + off, 34 bytes a row; then
   calls then (if any) and queues the same rectangle for both lists. Only A
   and D are used: the port passes 0 for B and C. */
void PictureBlit(uint16_t off, uint16_t width, uint16_t height, uint16_t stride, uint32_t src, void (*then)(void))
{
    BlitQueueWait();
    uint16_t bytes = width >> 3, mod = (uint16_t)(0x22 - bytes);
    uint16_t size = (uint16_t)(height << 6) | bytes >> 1;
    uint32_t dst = rd32(Screen) + sext16(off);
    for (int plane = 0; plane < 4; plane++, src += stride, dst += 0x1DC0) {
        IntsOff();
        BlitStart(0x09F00000u, 0xFFFFFFFFu, 0, 0, src, dst, 0, 0, 0, mod, size);
        IntsOn();
    }
    if (then)
        then();
    SyncPoint(0xBA5A);
    BlitQueueAdd(size, mod, off);
}

/* $C6BE: BigGlyph draws over the screen into both lists' bitplanes. */
void TextToLists(void)
{
    wr32(PrintBack, rd32(Screen));
    wr32(PrintPlanesB, rd32(CopperListB));
    wr32(PrintPlanesA, rd32(CopperListA));
}

/* $C6D2: BigGlyph draws into the screen itself. */
void TextToScreen(void)
{
    uint32_t screen = rd32(Screen);
    wr32(PrintBack, screen);
    wr32(PrintPlanesB, screen);
    wr32(PrintPlanesA, screen);
}

/* Runs of (count, offset, count longs), ended by a 0 count, into both
   copper lists at +8+offset: the longs themselves, or with clear a no-op
   move to DMACON for each. */
static void CopperRuns(uint32_t at, int clear)
{
    uint16_t n;
    while ((n = rd16(at)) != 0) {
        uint32_t off = 8 + sext16(rd16(at + 2)), a = CopperListA + off, b = CopperListB + off;
        for (at += 4; n--; at += 4, a += 4, b += 4) {
            uint32_t v = clear ? 0x00960000u : rd32(at);
            wr32(a, v);
            wr32(b, v);
        }
    }
}

/* $DB2A */
void CopperWrite(uint32_t at) { CopperRuns(at, 0); }

/* $DB4A */
void CopperClear(uint32_t at) { CopperRuns(at, 1); }

/* $C292: frame f at (x, y), clipped to the play area, queued on list and
   cookie-cut into its bitplanes. The original takes the window in d2..d5;
   ObjectDraw, its one caller so far, passes the play area, its bottom
   $D0 in the boss stage. */
uint32_t LeftA3, LeftA4;
/* d2's upper half as the original leaves it, for the btsts that read past
   a word (MapBit). ponytail: set only at the writers the oracle saw last
   before $8C6A in master6 (SpriteDraw, ObjectDraw, BlitQueueRun, TileBlit,
   FlowersAnimate, PlaySfx, PlayerTerrain); another writer reached first in
   a later run shows up as a parity difference, so add it then. */
uint16_t LeftD2Hi;
/* d3 as the last TextGlyph left it (its colour pattern's last long) or the
   last SpriteDraw that blitted (its D modulo, the upper half clear). The
   VBL mostly catches the main list in TaskHud, after a text draw, and an
   object drawn earlier in the VBL list clears the upper half before
   PlayerTerrain's $AD36 reads it (master8's $5FCD; master11's $8101, the
   boss before player 1). ponytail: only these two are kept; a VBL that
   catches another task's d3 (TaskImageSum keeps its own) shows up as a
   parity difference, so add it then. */
uint32_t LeftD3;

void SpriteDraw(uint32_t f, int16_t x, int16_t y, int16_t bottom, uint32_t list)
{
    enum { top = 0, left = 0, right = 0x100 };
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
    wr16(SpriteSkipL, skipl);
    wr16(SpriteSkipR, skipr);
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
    LeftD2Hi = 0xFFFF; /* $C316: moveq #-1,d2 */
    uint16_t off = (uint16_t)(((x >> 3) & ~1) + (int16_t)(y * 0x22));
    uint32_t dst = sext16(off) + sext16(skipl);
    uint16_t row = (uint16_t)(rd16(f + 0x10) * 2);
    uint32_t src = (uint32_t)cutt * sext16(row) + sext16(skipl); /* $C302: cutt rows down, mask too */
    uint32_t mask = src + rd32(f + 8);
    src += f + 0x16;
    uint16_t words = (uint16_t)((int16_t)(uint16_t)(row - skipl - skipr) >> 1);
    uint16_t shift = (uint16_t)(x & 0xF);
    uint32_t masks = 0xFFFFFFFFu;
    uint16_t smod = (uint16_t)(skipl + skipr);
    if (skipr || (int16_t)shift > (int16_t)rd16(f + 0x14)) { /* $C334: the shift spills into a word more */
        masks = 0xFFFF0000u;
        smod = (uint16_t)(smod - 2);
        words++;
    }
    shift = (uint16_t)(shift << 12);
    uint32_t con = (uint32_t)(shift | 0xFCA) << 16 | shift;
    uint16_t dmod = (uint16_t)(0x22 - words * 2);
    LeftD3 = dmod; /* $C352: moveq #$22,d3, then word subtractions */
    uint16_t size = (uint16_t)(((uint16_t)rows << 6) + words);
    uint16_t plane = rd16(f + 0x12);
    uint32_t q = rd32(list + 4);
    wr16(q, size);
    wr16(q + 2, dmod);
    wr16(q + 4, (uint16_t)dst);
    wr16(q + 6, 0);
    wr32(list + 4, q + 6);
    dst += rd32(list);
    LeftA3 = mask, LeftA4 = dst + 3 * 0x1DC0; /* a3, a4 as the original leaves them */
    for (int p = 0; p < 4; p++, dst += 0x1DC0, src += sext16(plane))
        BlitStart(con, masks, dst, src, mask, dst, dmod, smod, smod, dmod, size);
}

/* $C27E */
static void QueueClear(uint32_t list) { BlitQueuePut(list, 0x3811, 0, 0); }

/* $C252: queues a full clear for both lists, once the queues are empty. */
void QueueClearBoth(void)
{
    BlitQueueWait();
    IntsOff();
    QueueClear(CopperListA);
    QueueClear(CopperListB);
    IntsOn();
}

/* $BBE4: fills the screen at $89C(a6) through minterm con, queues the same
   copy of the play area for both lists, and waits for it. Only D is used,
   so the other pointers and modulos are the original's leftovers; the port
   writes 0. */
static void ScreenBlit(uint32_t con)
{
    BlitQueueWait();
    SyncPoint(0xBBE4);
    IntsOff();
    BlitStart(con, 0, 0, 0, 0, rd32(Screen), 0, 0, 0, 0, 0xE011);
    BlitQueueAdd(0x3811, 0, 0);
    IntsOn();
    BlitQueueWait();
}

/* $BBD6 */
void ScreenClear(void)
{
    wr8(ScreenCleared, 0xFF);
    ScreenBlit(0x01000000u);
}

/* $BBCA: every bit set, ScreenCleared left alone. */
void ScreenFill(void) { ScreenBlit(0x01FF0000u); }

/* $C0FA: an A-to-D copy of all 4 planes, 34-byte rows. C is the list
   struct the original's a1 holds; B and the C and B modulos are leftovers
   (the port writes 0). */
static void PlanesCopy(uint32_t c, uint32_t a, uint32_t d, uint16_t mod, uint16_t size)
{
    for (int p = 0; p < 4; p++, a += 0x1DC0, d += 0x1DC0)
        BlitStart(0x09F00000u, 0xFFFFFFFFu, c, 0, a, d, 0, 0, mod, mod, size);
}

/* $C0B4: scrolls the shown list's play area down n rows into the list
   being drawn, the n rows at src above it. */
void ScrollDownFrom(uint16_t n, uint32_t src)
{
    uint32_t other = rd32(CopperListOther), shown = rd32(CopperList);
    PlanesCopy(other, src, rd32(other), 2, (uint16_t)(n << 6 | 0x10));
    PlanesCopy(shown, rd32(shown), rd32(other) + sext16((uint16_t)(n * 34)), 2, (uint16_t)((0xE0 - n) << 6 | 0x10));
}

/* $C212: BlitSource's play area into the list being drawn, once the queue
   is empty. */
void PlayAreaRestore(void)
{
    BlitQueueWait();
    uint32_t src = rd32(BlitSource);
    PlanesCopy(src, rd32(src), rd32(rd32(CopperListOther)), 0, 0x3811);
}

#define SlideDone (Vars + 0x3525)

/* $C152: the shown list's play area step pixels left into the list being
   drawn (a descending copy, its edge at +$1E), then the strip it leaves at
   the right cookie-cut in from the new level's screen at column pos. The
   unused channels get the original's leftovers. */
static void SlideStep(uint16_t step, uint16_t pos)
{
    uint32_t shown = rd32(CopperList), other = rd32(CopperListOther);
    uint16_t sh = (uint16_t)((step & 0xF) << 12);
    uint32_t a = rd32(shown) + 0x1E, d = rd32(other) + 0x1E;
    for (int p = 0; p < 4; p++, a += 0x1DC0, d += 0x1DC0)
        BlitStart((uint32_t)(sh | 0x9F0) << 16 | (uint16_t)(sh + 2), 0xFFFFFFFFu, shown, 0, a, d, step, pos, 0xFFBE,
                  0xFFBE, 0x3810);
    a -= 0x1DC0;
    sh = (uint16_t)(((uint16_t)-(step + pos) & 0xF) << 12);
    uint32_t mask = ~(0xFFFFFFFFu >> step) >> ((pos & 0xF) + 0x10);
    uint32_t b = rd32(Screen) + sext16((uint16_t)((pos >> 4) * 2 - 2));
    d = rd32(other) + 0x1C;
    for (int p = 0; p < 4; p++, b += 0x1DC0, d += 0x1DC0)
        BlitStart((uint32_t)(sh | 0x7CA) << 16 | sh, mask, d, b, a, d, 0x1E, 0x1E, 0xFFBE, 0x1E, 0x3802);
}

/* $C13A: n steps of step pixels, a frame each (bra to its dbra: n, not n+1). */
static uint16_t SlideRun(uint16_t step, uint16_t n, uint16_t pos)
{
    for (; n; n--, pos = (uint16_t)(pos + step)) {
        SlideStep(step, pos);
        WaitFrame();
    }
    return pos;
}

/* $C116: the new level slides in from the right, 4 pixels a frame, then 2,
   then 1 (256 in all), and the play area is restored from it. */
void TaskSlideIn(void)
{
    uint16_t pos = SlideRun(4, 0x3D, 0);
    pos = SlideRun(2, 4, pos);
    SlideRun(1, 4, pos);
    PlayAreaRestore();
    wr8(SlideDone, 0xFF);
    TaskExit();
}

/* $C094: count steps of n rows, a frame each, src moving up n rows a step
   (bra to its dbra: count, not count+1). */
static uint32_t ScrollRun(uint16_t n, uint16_t count, uint32_t src)
{
    for (; count; count--) {
        src -= n * 34u;
        ScrollDownFrom(n, src);
        WaitFrame();
    }
    return src;
}

/* $C06E: the new level scrolls in from the top, its rows from the bottom
   of plane 0 up, 4 rows a frame, then 2, then 1 (224 in all), and the play
   area is restored from it. */
void TaskScrollIn(void)
{
    uint32_t src = ScrollRun(4, 0x35, rd32(Screen) + 0x1DC0);
    src = ScrollRun(2, 4, src);
    ScrollRun(1, 4, src);
    PlayAreaRestore();
    wr8(SlideDone, 0xFF);
    TaskExit();
}

/* $C04A (TaskSlideIn), $C050 (TaskScrollIn): task, waited for. */
void LevelSlideIn(TaskFn task)
{
    wr8(SlideDone, 0);
    SlideInWait(); /* the reference's PaletteSet can run into the next frame */
    SpawnTaskVbl(0, 0x116, task);
    do
        WaitFrame();
    while (!rd8(SlideDone));
}

/* $D3EE: rotates the 7 colour words, 4 bytes apart, ending at at. */
static void ColorRotate(uint32_t at)
{
    uint16_t last = rd16(at);
    for (int i = 0; i < 6; i++) {
        at -= 4;
        wr16(at + 4, rd16(at));
    }
    wr16(at, last);
}

/* $D3CE: every 8th frame, unless $34F8(a6) is negative. */
static void ColorCycle(void)
{
    int16_t n = (int16_t)rd16(ColorCycleCount);
    if (n < 0)
        return;
    n = (n + 1) & 7;
    wr16(ColorCycleCount, (uint16_t)n);
    if (n)
        return;
    ColorRotate(Vars + 0xF2);
    ColorRotate(Vars + 0x4FC);
}

/* $4A74, prio $8001 */
static void TaskRenderLoop(void)
{
    for (;;) {
        ColorCycle();
        if (!rd8(FrameSkip)) {
            BlitQueueRun(rd32(BlitSource), rd32(CopperListOther));
            BlitQueueRun(rd32(BlitSource2), rd32(BlitSource));
        }
        if (rd8(RenderInGame))
            FlowersAnimate();
        WaitFrame();
    }
}

/* $4A74 */
void TaskRender(void) { TaskRenderLoop(); }

/* After WaitFrame at $4AA2 */
void TaskRenderResume(uint32_t sp)
{
    (void)sp;
    TaskRenderLoop();
}

/* $527E: one bubble pass over a task list by priority. */
static void TaskListSort(uint32_t head)
{
    uint32_t prev, cur = head;
    for (;;) {
        prev = cur;
        cur = rd32(cur + TASK_NEXT);
        if (cur == head)
            return;
        if ((int16_t)rd16(cur + TASK_PRIO) >= (int16_t)rd16(prev + TASK_PRIO))
            continue;
        uint32_t n = rd32(cur + TASK_NEXT), p = rd32(cur + TASK_PREV);
        wr32(p + TASK_NEXT, n);
        wr32(n + TASK_PREV, p);
        wr32(cur + TASK_PREV, rd32(prev + TASK_PREV));
        wr32(prev + TASK_PREV, cur);
        wr32(cur + TASK_NEXT, prev);
        wr32(rd32(cur + TASK_PREV) + TASK_NEXT, cur);
        cur = prev;
    }
}

/* $4AA8, prio $7FFF: shows the list just drawn, then re-sorts the VBL list. */
static void TaskCopperSwapLoop(void)
{
    for (;;) {
        if (!rd8(FrameSkip)) {
            uint32_t shown = rd32(CopperListOther), other = rd32(CopperList);
            wr32(CopperList, shown);
            wr32(CopperListOther, other);
            CustomLong(0x080, shown + 8); /* COP1LC */
            TaskListSort(TaskListVbl);
        }
        WaitFrame();
    }
}

/* $4AA8 */
void TaskCopperSwap(void) { TaskCopperSwapLoop(); }

/* After WaitFrame at $4AD0 */
void TaskCopperSwapResume(uint32_t sp)
{
    (void)sp;
    TaskCopperSwapLoop();
}

/* $BC98: scales the low nibble of *c by $100 - by, into the top of *out. */
static void ColorScaleNibble(uint16_t *c, uint16_t *out, uint16_t by)
{
    uint16_t n = (uint16_t)((uint16_t)((*c & 0xF) * (uint16_t)(0x100 - by)) >> 8);
    *out |= n;
    *out = (uint16_t)(*out >> 4 | *out << 12);
    *c >>= 4;
}

/* $BC8A */
static uint16_t ColorScaleBy(uint16_t c, uint16_t by)
{
    uint16_t out = 0;
    for (int i = 0; i < 3; i++)
        ColorScaleNibble(&c, &out, by);
    return (uint16_t)(out >> 4 | out << 12);
}

/* $BC7A: towards white by $3506(a6); $BC86: towards black by $3508(a6). */
static uint16_t ColorTint(uint16_t c) { return (uint16_t)~ColorScaleBy((uint16_t)~c, rd16(FadeTint)); }
static uint16_t ColorScale(uint16_t c) { return ColorScaleBy(c, rd16(FadeDark)); }

/* $BAB0: the 16 colours from pal into list's copper moves at +$A+off. */
static void PaletteWriteList(uint32_t list, uint16_t off, uint32_t pal)
{
    uint32_t at = list + 0xA + (uint32_t)(int16_t)off;
    for (int i = 0; i < 16; i++, pal += 2, at += 4)
        wr16(at, ColorScale(ColorTint(rd16(pal))));
}

/* $BA94 */
void PaletteSet(uint32_t pal)
{
    wr32(PaletteCurrent, pal);
    PaletteWriteList(CopperListA, 0x44, pal);
    PaletteWriteList(CopperListB, 0x44, pal);
}

/* $C40E: an empty queue */
static void QueueInit(uint32_t list)
{
    wr16(list + COPPER_QUEUE, 0);
    wr32(list + 4, list + COPPER_QUEUE);
}

/* $BB64: the copper list template from $24C4 at +8, then size + 2 bytes of
   bitplanes from +2 of a block, their 4 pointers into the list's moves. */
static void CopperListInit(uint32_t list, uint32_t size)
{
    QueueInit(list);
    for (uint32_t i = 0; i < 0xD4 * 2; i += 2)
        wr16(list + 8 + i, rd16(0x24C4 + i));
    uint32_t planes = AllocMemWait(size + 2) + 2;
    wr32(list, planes);
    for (uint32_t p = 0; p < 4; p++, planes += 0x1DC0) { /* $BACC */
        wr16(list + 0x2E + p * 8, (uint16_t)planes);
        wr16(list + 0x32 + p * 8, (uint16_t)(planes >> 16));
    }
}

/* $BB26: both copper lists and the screen, which is the source of both
   TaskRender copies; then copper DMA on. */
void CopperInit(void)
{
    wr32(CopperListOther, CopperListA);
    CopperListInit(CopperListA, COPPER_PLANES);
    wr32(CopperList, CopperListB);
    CopperListInit(CopperListB, COPPER_PLANES);
    wr32(BlitSource, Screen);
    wr32(BlitSource2, Screen);
    CopperListInit(Screen, 0x7810);
    CustomWrite(DMACON, 0x8080);
}

/* $BBA0: the boss stage's second screen at $CA6(a6), TaskRender's second
   copy's source. */
void BossScreenAlloc(void)
{
    wr32(BlitSource2, BossScreen);
    CopperListInit(BossScreen, COPPER_PLANES);
}

/* $BBB0 */
void BossScreenFree(void)
{
    wr32(BlitSource2, Screen);
    FreeMem(rd32(BossScreen) - 2, COPPER_PLANES + 2);
}

/* $BAFE: both lists' moves for the 8 HUD bitplanes, TextBitmap's, $380 apart. */
static void TextPlanesSet(uint32_t list)
{
    uint32_t planes = TextBitmap;
    for (uint32_t i = 0; i < 8; i++, planes += 0x380) {
        wr16(list + 0xD2 + i * 8, (uint16_t)planes);
        wr16(list + 0xD6 + i * 8, (uint16_t)(planes >> 16));
    }
}

/* $C474: the HUD's background at $104, its palette at +$10C+$A in both
   lists, its bitplanes, the background copied into them, and the colours. */
void TextInit(void)
{
    wr32(TextScreen, 0x104);
    PaletteWriteList(CopperListA, 0x10C, 0xC4AA); /* $BA9E */
    PaletteWriteList(CopperListB, 0x10C, 0xC4AA);
    TextPlanesSet(CopperListA);
    TextPlanesSet(CopperListB);
    for (uint32_t i = 0; i < 0x700 * 4; i += 4) /* $C496 */
        wr32(TextBitmap + i, rd32(0x104 + i));
    wr32(TextColours, 0xC55A);
}

/* $BC5E */
void PaletteRefresh(void) { PaletteSet(rd32(PaletteCurrent)); }

/* $BC44: steps $3508(a6) up by $18 a frame to $100, refreshing each time. */
void FadeOut(void)
{
    do {
        PaletteRefresh();
        SyncPoint(0xBC46);
        WaitFrame();
        wr16(FadeDark, (uint16_t)(rd16(FadeDark) + 0x18));
    } while (rd16(FadeDark) < 0x100);
    wr16(FadeDark, 0x100);
    PaletteRefresh();
}

/* $BC66, from after its WaitFrame: steps $3508(a6) down by $18 to 0. */
static void FadeInFrom(void)
{
    for (;;) {
        uint16_t was = rd16(FadeDark);
        wr16(FadeDark, (uint16_t)(was - 0x18));
        if (was <= 0x18)
            break;
        PaletteRefresh();
        SyncPoint(0xBC68);
        WaitFrame();
    }
    wr16(FadeDark, 0);
    PaletteRefresh();
}

void FadeIn(void)
{
    PaletteRefresh();
    SyncPoint(0xBC68);
    WaitFrame();
    FadeInFrom();
}

/* $BC6C, after FadeIn's WaitFrame */
void FadeInResume(uint32_t sp)
{
    FadeInFrom();
    Resume(sp + 4);
}

/* $C71A: one digit of value by unit, '0' turned to ' ' while *lead. Only the
   last digits the caller asked for are stored. */
static void NumberDigit(uint32_t *value, uint32_t unit, int *lead, int16_t *skip, uint32_t *to)
{
    uint8_t c = '0' - 1;
    for (;;) { /* sub.l; bcc */
        uint32_t was = *value;
        c++;
        *value -= unit;
        if (was < unit)
            break;
    }
    *value += unit;
    if (c == '0') {
        if (*lead)
            c = ' ';
    } else {
        *lead = 0;
    }
    if (--*skip < 0)
        wr8((*to)++, c);
}

/* $C6E4: the last digits of value as text at to, leading zeros as spaces.
   Returns the address after the last one. */
static uint32_t NumberFormat(uint32_t value, uint16_t digits, uint32_t to)
{
    static const uint32_t units[6] = {1000000, 100000, 10000, 1000, 100, 10};
    int lead = 1;
    int16_t skip = (int16_t)(7 - digits);
    for (int i = 0; i < 6; i++)
        NumberDigit(&value, units[i], &lead, &skip, &to);
    lead = 0;
    NumberDigit(&value, 1, &lead, &skip, &to);
    return to;
}

/* $C4CA: one cell of two 8-pixel characters into the HUD bitmap, over the
   background at TextScreen, through the colour pattern at TextColours. */
static void TextGlyph(uint8_t left, uint8_t right, uint16_t col, uint16_t row)
{
    uint32_t pat = rd32(TextColours), font = FONT;
    if (rd8(FontAlt))
        font += 0x3E0;
    uint32_t a1 = font + (uint32_t)((int8_t)left * 16), a2 = font + (uint32_t)((int8_t)right * 16);
    uint32_t off = (uint32_t)(int16_t)(uint16_t)(row << 5);
    off += (uint32_t)(int16_t)rd16(0xC54A + (uint32_t)(uint16_t)(col * 2));
    uint32_t dst = TextBitmap + off, bg = rd32(TextScreen) + off, prev = 0xFFFFFFFFu;
    for (int y = 0; y < 8; y++, a1 += 2, a2 += 2, dst += 4, bg += 4) {
        uint16_t w = (uint16_t)((rd16(a1) & 0xFF00) | (rd16(a2) & 0xFF));
        uint32_t px = (uint32_t)w << 16 | w;
        uint32_t shadow = (px & prev) >> 1 | 0x80008000u;
        prev = px;
        for (uint32_t plane = 0; plane < 0x700; plane += 0x380, pat += 4) {
            uint32_t p = rd32(pat), d = rd32(bg + plane) & shadow;
            wr32(dst + plane, ((d ^ p) & px) ^ p);
            LeftD3 = p; /* $C534: move.l (a0)+,d3 */
        }
    }
}

/* $C448: draws a cell and moves the cursor on, 4 cells a row, $1C rows. */
static void TextChar(uint8_t left, uint8_t right)
{
    TextGlyph(left, right, rd16(TextCol), rd16(TextRow));
    wr16(TextCol, (uint16_t)(rd16(TextCol) + 2));
    if (rd16(TextCol) < 8)
        return;
    wr16(TextCol, 0);
    wr16(TextRow, (uint16_t)(rd16(TextRow) + 1));
    if (rd16(TextRow) < 0x1C)
        return;
    wr16(TextRow, 0);
}

/* $C434: a NUL-ended string, two characters a cell. */
void TextPrint(uint32_t s)
{
    for (;;) {
        uint8_t left = rd8(s++);
        if (!left)
            return;
        uint8_t right = rd8(s++);
        if (!right) {
            TextChar(left, ' ');
            return;
        }
        TextChar(left, right);
    }
}

/* $C41A: value in its last digits, after a space if TextCol's bit 0 was set. */
void TextNumber(uint32_t value, uint16_t digits)
{
    uint32_t to = TextBuf;
    uint8_t flags = rd8(TextCol + 1);
    wr8(TextCol + 1, flags & 0xFE);
    if (flags & 1)
        wr8(to++, ' ');
    wr8(NumberFormat(value, digits, to), 0);
    TextPrint(TextBuf);
}

/* $C7A2 */
static uint8_t ToUpper(uint8_t c) { return c >= 'a' && c <= 'z' ? c & 0x5F : c; }

/* $C61A: one 8x8 character into the 4 planes at $18B0 and $18B4(a6), over
   the background at $18AC(a6), screens 34 bytes wide. */
static void BigGlyph(uint8_t c, uint16_t col, uint16_t row)
{
    c = ToUpper(c);
    uint32_t pat = rd32(PrintColours), glyph = FONT;
    if (rd8(FontAlt))
        glyph += 0x3E0;
    glyph += (uint32_t)((int8_t)c * 16);
    uint16_t off = (uint16_t)(col + (uint16_t)(row << 3) * 34);
    uint32_t bg = rd32(PrintBack) + (uint32_t)(int16_t)off;
    uint32_t d1 = rd32(PrintPlanesB) + (uint32_t)(int16_t)off, d2 = rd32(PrintPlanesA) + (uint32_t)(int16_t)off;
    uint8_t prev = 0xFF;
    for (int y = 0; y < 8; y++, bg += 34, d1 += 34, d2 += 34) {
        uint8_t px = rd8(glyph++), shadow = rd8(glyph++) & prev;
        shadow = (uint8_t)(shadow >> 1 | shadow << 7);
        prev = px;
        for (uint32_t plane = 0; plane < 4 * 0x1DC0; plane += 0x1DC0) {
            uint8_t p = rd8(pat++), d = (uint8_t)(((rd8(bg + plane) & shadow) ^ p) & px) ^ p;
            wr8(d1 + plane, d);
            wr8(d2 + plane, d);
        }
    }
}

/* $C76C: bit 7 set moves the cursor (bit 5: row), else draws and steps. */
void PrintChar(uint8_t c)
{
    if (c & 0x80) {
        c &= 0x7F;
        if (c & 0x20)
            wr16(PrintRow, c & 0xDF);
        else
            wr16(PrintCol, c);
        return;
    }
    PrintLateWait();
    BigGlyph(c, rd16(PrintCol), rd16(PrintRow));
    wr16(PrintCol, (uint16_t)(rd16(PrintCol) + 1));
    if (rd16(PrintDelay))
        WaitTicks((int16_t)rd16(PrintDelay));
}

/* $C76A */
void PrintSpace(void) { PrintChar(' '); }

/* $C73C: value's last digits through PrintString, from TextBuf. */
void PrintNumber(uint32_t value, uint16_t digits)
{
    wr8(NumberFormat(value, digits, TextBuf), 0);
    PrintString(TextBuf);
}

/* $C748: a NUL-ended string through PrintChar. With $3523(a6) set, fire
   (or $351C(a6)) cuts it short. */
void PrintString(uint32_t s)
{
    for (;;) {
        /* $C748: the VBL can catch the loop between characters or at the
           NUL (master16's $2986) */
        PrintLateWait();
        uint8_t c = rd8(s++);
        if (!c)
            break;
        PrintChar(c);
        if (rd8(PrintFireCuts) && (rd8(AttractAbort) || FireEdge()))
            break;
    }
    wr8(PrintFireCuts, 0);
}
