#undef NDEBUG /* the checks must run in every build type */
#include "display.h"

#include <assert.h>
#include <string.h>

static uint8_t Ram[DISPLAY_RAM];
static uint32_t Out[DISPLAY_W * DISPLAY_H];
static char Err[DISPLAY_ERR_LEN];

static uint32_t At;
static void w16(uint32_t a, uint16_t v)
{
    Ram[a] = (uint8_t)(v >> 8);
    Ram[a + 1] = (uint8_t)v;
}
static void ins(uint16_t a, uint16_t b)
{
    w16(At, a);
    w16(At + 2, b);
    At += 4;
}
static void move_long(uint16_t reg, uint32_t v)
{
    ins(reg, (uint16_t)(v >> 16));
    ins((uint16_t)(reg + 2), (uint16_t)v);
}
static uint32_t px(int x, int y) { return Out[y * DISPLAY_W + x]; }

/* Rodland's setup in small: one plane, a 256-pixel fetch and an attached
   sprite pair right of it, like the HUD, and a palette change at line $90. */
static void test_frame(void)
{
    memset(Ram, 0, sizeof Ram);
    At = 0x1000;
    ins(0x100, 0x1200); /* BPLCON0: 1 plane */
    ins(0x104, 0x000F);
    ins(0x108, 0x0002);
    ins(0x08E, 0x3681);
    ins(0x090, 0x16C1);
    ins(0x092, 0x0038);
    ins(0x094, 0x00B0);
    move_long(0x0E0, 0x2000);
    ins(0x180, 0x0123);
    ins(0x182, 0x0F80);
    ins(0x1A2, 0x0ABC); /* COLOR17 */
    ins(0x1B2, 0x0DEF); /* COLOR25: attached, odd DATB and even DATA */
    ins(0x3001, 0xFF00);
    ins(0x140, 0x36C0); /* SPR0 at H $180, lines $36..$116 */
    ins(0x142, 0x1602);
    ins(0x148, 0x36C0);
    ins(0x14A, 0x1682); /* attached */
    move_long(0x120, 0x3000);
    move_long(0x124, 0x3400);
    ins(0x096, 0x8120);
    ins(0x9001, 0xFF00);
    ins(0x182, 0x00F0);
    ins(0xFFFF, 0xFFFE);

    /* Plane 1: first pixel of every row set, rows 34 bytes apart. */
    for (uint32_t row = 0; row < 224; row++)
        w16(0x2000 + row * 34, 0x8000);
    w16(0x3000, 0x8000);         /* sprite 0, line 0: pixel 0 in DATA */
    w16(0x3000 + 0x2C * 4, 0x4000); /* line $2C: pixel 1 */
    w16(0x3402 + 0x2C * 4, 0x4000); /* sprite 1 attached: DATB pixel 1 */

    assert(DisplayRender(Ram, 0x1000, Out, Err) == 0);
    int top = 0x36 - DISPLAY_TOP;
    assert(px(0, top - 1) == 0x112233); /* border above the window */
    assert(px(0, top) == 0xFF8800);
    assert(px(1, top) == 0x112233);
    assert(px(256, top) == 0xAABBCC); /* the sprite starts right of the fetch */
    assert(px(0, 0x90 - DISPLAY_TOP) == 0x00FF00);
    assert(px(257, top + 0x2C) == 0xDDEEFF);
    assert(px(0, 0x116 - DISPLAY_TOP) == 0x112233); /* border below */
}

static void test_unhandled_write_stops(void)
{
    memset(Ram, 0, sizeof Ram);
    At = 0x1000;
    ins(0x180, 0x0000);
    ins(0x040, 0x09F0); /* BLTCON0 at $1004 */
    ins(0xFFFF, 0xFFFE);
    assert(DisplayRender(Ram, 0x1000, Out, Err) == -1);
    assert(strstr(Err, "BLTCON0"));
    assert(strstr(Err, "$1004"));
}

int main(void)
{
    test_frame();
    test_unhandled_write_stops();
    return 0;
}
