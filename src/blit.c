#include "blit.h"

#include <stdio.h>
#include <stdlib.h>

#define CHIP_MASK 0x7FFFEu
enum { C, B, A, D };

static uint16_t rd(const uint8_t *mem, uint32_t a)
{
    a &= CHIP_MASK;
    return (uint16_t)(mem[a] << 8 | mem[a + 1]);
}

static void wr(uint8_t *mem, uint32_t a, uint16_t v)
{
    a &= CHIP_MASK;
    mem[a] = (uint8_t)(v >> 8);
    mem[a + 1] = (uint8_t)v;
}

static uint16_t minterm(uint8_t lf, uint16_t a, uint16_t b, uint16_t c)
{
    uint16_t d = 0;
    for (int i = 0; i < 8; i++)
        if (lf & 1 << i)
            d |= (i & 4 ? a : (uint16_t)~a) & (i & 2 ? b : (uint16_t)~b) & (i & 1 ? c : (uint16_t)~c);
    return d;
}

/* Ascending, a word shifts right and takes the previous word's low bits;
   descending, it shifts left and takes the previous word's high bits. */
static uint16_t shift(uint16_t cur, uint16_t old, int sh, int desc)
{
    if (desc)
        return (uint16_t)(((uint32_t)cur << 16 | old) << sh >> 16);
    return (uint16_t)(((uint32_t)old << 16 | cur) >> sh);
}

static void run(Blitter *b, uint8_t *mem, uint16_t size)
{
    if (b->con1 & 0x19) { /* LINE, IFE, EFE */
        fprintf(stderr, "blit: line or fill mode, BLTCON1 $%04X\n", b->con1);
        exit(1);
    }
    int h = size >> 6 ? size >> 6 : 1024, w = size & 63 ? size & 63 : 64;
    int desc = b->con1 & 2, ash = b->con0 >> 12, bsh = b->con1 >> 12;
    int step = desc ? -2 : 2;
    int use[4] = {b->con0 & 0x200, b->con0 & 0x400, b->con0 & 0x800, b->con0 & 0x100};
    b->aold = b->bold = 0; /* each blit shifts in zeros first, as FS-UAE's does; rows carry */
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            for (int ch = C; ch <= A; ch++)
                if (use[ch]) {
                    uint16_t v = rd(mem, b->pt[ch]);
                    b->pt[ch] += (uint32_t)step;
                    *(ch == C ? &b->cdat : ch == B ? &b->bdat : &b->adat) = v;
                }
            uint16_t a = b->adat;
            if (x == 0)
                a &= b->afwm;
            if (x == w - 1)
                a &= b->alwm;
            uint16_t as = shift(a, b->aold, ash, desc), bs = shift(b->bdat, b->bold, bsh, desc);
            b->aold = a;
            b->bold = b->bdat;
            uint16_t d = minterm((uint8_t)b->con0, as, bs, b->cdat);
            if (use[D]) {
                wr(mem, b->pt[D], d);
                b->pt[D] += (uint32_t)step;
            }
        }
        for (int ch = C; ch <= D; ch++)
            if (use[ch])
                b->pt[ch] += (uint32_t)(desc ? -b->mod[ch] : b->mod[ch]);
    }
}

int blit_write(Blitter *b, uint8_t *mem, uint16_t reg, uint16_t value)
{
    if (reg >= BLTCPTH && reg < BLTSIZE) {
        uint32_t *p = &b->pt[(reg - BLTCPTH) >> 2];
        *p = reg & 2 ? (*p & 0xFFFF0000u) | (value & 0xFFFE) : (uint32_t)value << 16 | (*p & 0xFFFF);
        return 1;
    }
    if (reg >= BLTCMOD && reg <= BLTDMOD) {
        b->mod[(reg - BLTCMOD) >> 1] = (int16_t)(value & 0xFFFE);
        return 1;
    }
    switch (reg) {
    case BLTCON0: b->con0 = value; break;
    case BLTCON1: b->con1 = value; break;
    case BLTAFWM: b->afwm = value; break;
    case BLTALWM: b->alwm = value; break;
    case BLTSIZE: run(b, mem, value); break;
    case BLTCDAT: b->cdat = value; break;
    case BLTBDAT: b->bdat = value; break;
    case BLTADAT: b->adat = value; break;
    default: return 0;
    }
    return 1;
}
