#undef NDEBUG /* the checks must run in every build type */
#include "blit.h"

#include <assert.h>
#include <string.h>

static uint8_t mem[0x80000];

static void w16(uint32_t a, uint16_t v) { mem[a] = (uint8_t)(v >> 8), mem[a + 1] = (uint8_t)v; }
static uint16_t r16(uint32_t a) { return (uint16_t)(mem[a] << 8 | mem[a + 1]); }

static void reg(Blitter *b, uint16_t r, uint32_t v)
{
    if (r >= BLTCPTH && r < BLTSIZE) { /* a pointer is two words */
        assert(blit_write(b, mem, r, (uint16_t)(v >> 16)));
        assert(blit_write(b, mem, (uint16_t)(r + 2), (uint16_t)v));
    } else {
        assert(blit_write(b, mem, r, (uint16_t)v));
    }
}

/* D = A, one row of 2 words; con0 picks the shift and channels. */
static void copy_a(Blitter *b, uint16_t con0, uint16_t con1, uint32_t a, uint32_t d)
{
    reg(b, BLTCON0, con0);
    reg(b, BLTCON1, con1);
    reg(b, BLTAPTH, a);
    reg(b, BLTDPTH, d);
    reg(b, BLTSIZE, 1 << 6 | 2);
}

static void test_shift_and_masks(void)
{
    Blitter b = {0};
    memset(mem, 0, sizeof mem);
    w16(0x1000, 0x1234), w16(0x1002, 0x5678);
    reg(&b, BLTAFWM, 0xFFFF), reg(&b, BLTALWM, 0xFFFF);
    copy_a(&b, 0x49F0, 0, 0x1000, 0x2000); /* ASH 4, A and D, D = A */
    assert(r16(0x2000) == 0x0123 && r16(0x2002) == 0x4567);

    b = (Blitter){0};
    reg(&b, BLTAFWM, 0x0FFF), reg(&b, BLTALWM, 0xFF00);
    copy_a(&b, 0x09F0, 0, 0x1000, 0x2000);
    assert(r16(0x2000) == 0x0234 && r16(0x2002) == 0x5600);
}

/* A shifted blit shifts zeros into its first word, whatever the blit before
   it ended on, as FS-UAE's blitter does. Within a blit, rows carry. */
static void test_shift_starts_clear(void)
{
    Blitter b = {0};
    memset(mem, 0, sizeof mem);
    w16(0x1000, 0x1234), w16(0x1002, 0x5678);
    reg(&b, BLTAFWM, 0xFFFF), reg(&b, BLTALWM, 0xFFFF);
    copy_a(&b, 0x09F0, 0, 0x1000, 0x2000); /* ends on $5678 */
    copy_a(&b, 0x49F0, 0, 0x1000, 0x3000);
    assert(r16(0x3000) == 0x0123 && r16(0x3002) == 0x4567);
}

/* Descending: pointers start at the last word, the shift goes left. */
static void test_descending(void)
{
    Blitter b = {0};
    memset(mem, 0, sizeof mem);
    w16(0x1000, 0x1234), w16(0x1002, 0x5678);
    reg(&b, BLTAFWM, 0xFFFF), reg(&b, BLTALWM, 0xFFFF);
    copy_a(&b, 0x49F0, 2, 0x1002, 0x2002);
    assert(r16(0x2002) == 0x6780 && r16(0x2000) == 0x2345);
}

/* D = A | C over 2 rows of 1 word, A skipping a word between rows. */
static void test_minterm_and_modulo(void)
{
    Blitter b = {0};
    memset(mem, 0, sizeof mem);
    w16(0x1000, 0xF000), w16(0x1004, 0x0F00);
    w16(0x3000, 0x000F), w16(0x3002, 0x00F0);
    reg(&b, BLTAFWM, 0xFFFF), reg(&b, BLTALWM, 0xFFFF);
    reg(&b, BLTCON0, 0x0BFA); /* A, C, D; LF = A | C */
    reg(&b, BLTCON1, 0);
    reg(&b, BLTAPTH, 0x1000), reg(&b, BLTCPTH, 0x3000), reg(&b, BLTDPTH, 0x2000);
    reg(&b, BLTAMOD, 2), reg(&b, BLTCMOD, 0), reg(&b, BLTDMOD, 0);
    reg(&b, BLTSIZE, 2 << 6 | 1);
    assert(r16(0x2000) == 0xF00F && r16(0x2002) == 0x0FF0);
}

int main(void)
{
    test_shift_and_masks();
    test_descending();
    test_shift_starts_clear();
    test_minterm_and_modulo();
    return 0;
}
