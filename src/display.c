#include "display.h"

#include <stdio.h>
#include <string.h>

/* Copper registers, offsets from $DFF000. */
#define DIWSTRT 0x08E
#define DIWSTOP 0x090
#define DDFSTRT 0x092
#define DDFSTOP 0x094
#define DMACON 0x096
#define BPL1PTH 0x0E0
#define BPLCON0 0x100
#define BPLCON1 0x102
#define BPLCON2 0x104
#define BPL1MOD 0x108
#define BPL2MOD 0x10A
#define SPR0PTH 0x120
#define SPR0POS 0x140
#define COLOR00 0x180

#define PLANES 4  /* BPL1PT..BPL4PT, all Rodland sets */
#define LINES 0x12C /* the copper runs from line 0 to the frame's last */
#define MAX_INS 0x10000 /* a list with no END and no WAITs ahead */

typedef struct {
    const uint8_t *ram;
    uint16_t dmacon, bplcon0, bplcon2, mod[2], diwstrt, diwstop, ddfstrt, ddfstop;
    uint16_t color[32];
    uint32_t bplpt[PLANES];
    struct {
        uint32_t pt;
        uint16_t pos, ctl;
    } spr[8];
} Display;

static uint16_t rd16(const uint8_t *ram, uint32_t a)
{
    a &= DISPLAY_RAM - 2;
    return (uint16_t)(ram[a] << 8 | ram[a + 1]);
}

/* OCS names, for stops. */
static const char *RegName(uint16_t reg, char buf[12])
{
    static const char *fixed[0x80] = {
        "BLTDDAT", "DMACONR", "VPOSR", "VHPOSR", "DSKDATR", "JOY0DAT", "JOY1DAT", "CLXDAT", "ADKCONR",
        "POT0DAT", "POT1DAT", "POTGOR", "SERDATR", "DSKBYTR", "INTENAR", "INTREQR", "DSKPTH", "DSKPTL",
        "DSKLEN", "DSKDAT", "REFPTR", "VPOSW", "VHPOSW", "COPCON", "SERDAT", "SERPER", "POTGO", "JOYTEST",
        "STREQU", "STRVBL", "STRHOR", "STRLONG", "BLTCON0", "BLTCON1", "BLTAFWM", "BLTALWM", "BLTCPTH",
        "BLTCPTL", "BLTBPTH", "BLTBPTL", "BLTAPTH", "BLTAPTL", "BLTDPTH", "BLTDPTL", "BLTSIZE", 0, 0, 0,
        "BLTCMOD", "BLTBMOD", "BLTAMOD", "BLTDMOD", 0, 0, 0, 0, "BLTCDAT", "BLTBDAT", "BLTADAT", 0, 0, 0, 0,
        "DSKSYNC", "COP1LCH", "COP1LCL", "COP2LCH", "COP2LCL", "COPJMP1", "COPJMP2", "COPINS", "DIWSTRT",
        "DIWSTOP", "DDFSTRT", "DDFSTOP", "DMACON", "CLXCON", "INTENA", "INTREQ", "ADKCON",
    };
    static const char *aud[] = {"LCH", "LCL", "LEN", "PER", "VOL", "DAT"};
    static const char *spr[] = {"PTH", "PTL"}, *sprd[] = {"POS", "CTL", "DATA", "DATB"};
    static const char *bpl[] = {"BPLCON0", "BPLCON1", "BPLCON2", 0, "BPL1MOD", "BPL2MOD"};
    unsigned i = reg >> 1;
    const char *name = NULL;
    if (i < 0x50)
        name = fixed[i];
    else if (i < 0x70 && (i & 7) < 6)
        snprintf(buf, 12, "AUD%u%s", (i - 0x50) >> 3, aud[i & 7]), name = buf;
    else if (i >= 0x70 && i < 0x7C)
        snprintf(buf, 12, "BPL%u%s", ((i - 0x70) >> 1) + 1, spr[i & 1]), name = buf;
    else if (i >= 0x80 && i < 0x86)
        name = bpl[i - 0x80];
    else if (i >= 0x88 && i < 0x8E)
        snprintf(buf, 12, "BPL%uDAT", i - 0x87), name = buf;
    else if (i >= 0x90 && i < 0xA0)
        snprintf(buf, 12, "SPR%u%s", (i - 0x90) >> 1, spr[i & 1]), name = buf;
    else if (i >= 0xA0 && i < 0xC0)
        snprintf(buf, 12, "SPR%u%s", (i - 0xA0) >> 2, sprd[i & 3]), name = buf;
    else if (i >= 0xC0 && i < 0xE0)
        snprintf(buf, 12, "COLOR%02u", i - 0xC0), name = buf;
    return name ? name : "unused";
}

static int Stop(char *err, uint32_t at, uint16_t reg, uint16_t v, const char *why)
{
    char buf[12];
    snprintf(err, DISPLAY_ERR_LEN, "copper write %s ($%03X) = $%04X at $%X: %s", RegName(reg, buf), reg, v,
             (unsigned)at, why);
    return -1;
}

static void SetHi(uint32_t *p, uint16_t v) { *p = (uint32_t)v << 16 | (*p & 0xFFFF); }
static void SetLo(uint32_t *p, uint16_t v) { *p = (*p & 0xFFFF0000u) | v; }

static int Move(Display *d, uint16_t reg, uint16_t v, uint32_t at, char *err)
{
    if (reg >= COLOR00 && reg < COLOR00 + 0x40)
        d->color[(reg - COLOR00) >> 1] = v & 0xFFF;
    else if (reg >= BPL1PTH && reg < BPL1PTH + PLANES * 4)
        (reg & 2 ? SetLo : SetHi)(&d->bplpt[(reg - BPL1PTH) >> 2], v);
    else if (reg >= SPR0PTH && reg < SPR0PTH + 0x20)
        (reg & 2 ? SetLo : SetHi)(&d->spr[(reg - SPR0PTH) >> 2].pt, v);
    else if (reg >= SPR0POS && reg < SPR0POS + 0x40 && !(reg & 4))
        *(reg & 2 ? &d->spr[(reg - SPR0POS) >> 3].ctl : &d->spr[(reg - SPR0POS) >> 3].pos) = v;
    else if (reg == DMACON)
        d->dmacon = v & 0x8000 ? d->dmacon | (v & 0x7FFF) : d->dmacon & ~v;
    else if (reg == BPLCON0) {
        /* hires, HAM, dual playfield, interlace; 5 and 6 planes */
        if (v & 0x8C04 || (v >> 12 & 7) > PLANES)
            return Stop(err, at, reg, v, "mode not modelled");
        d->bplcon0 = v;
    } else if (reg == BPLCON1) {
        if (v)
            return Stop(err, at, reg, v, "scroll not modelled");
    } else if (reg == BPLCON2)
        d->bplcon2 = v;
    else if (reg == BPL1MOD || reg == BPL2MOD)
        d->mod[(reg - BPL1MOD) >> 1] = v;
    else if (reg == DIWSTRT)
        d->diwstrt = v;
    else if (reg == DIWSTOP)
        d->diwstop = v;
    else if (reg == DDFSTRT)
        d->ddfstrt = v;
    else if (reg == DDFSTOP)
        d->ddfstop = v;
    else
        return Stop(err, at, reg, v, "not modelled");
    return 0;
}

/* Runs the list from *pc until a WAIT for a later line or the END.
   Returns 0, 1 at the END, or -1 with the stop in err. */
static int Copper(Display *d, uint32_t *pc, unsigned line, unsigned *count, char *err)
{
    for (;;) {
        uint16_t a = rd16(d->ram, *pc), b = rd16(d->ram, *pc + 2);
        if (++*count > MAX_INS) {
            snprintf(err, DISPLAY_ERR_LEN, "copper list runs on past $%X", (unsigned)*pc);
            return -1;
        }
        if (!(a & 1)) {
            if (Move(d, a & 0x1FE, b, *pc, err))
                return -1;
        } else if (a == 0xFFFF && b == 0xFFFE) {
            return 1;
        } else {
            /* WAIT, mid-line ones and SKIP not modelled. V7 can't be masked
               and V8 isn't compared, as on the hardware. */
            if (b & 1 || (a & b & 0xFE)) {
                snprintf(err, DISPLAY_ERR_LEN, "copper %s $%04X $%04X at $%X: not modelled",
                         b & 1 ? "SKIP" : "mid-line WAIT", a, b, (unsigned)*pc);
                return -1;
            }
            unsigned mask = (b >> 8 & 0x7F) | 0x80;
            if ((line & mask) < (unsigned)(a >> 8 & mask))
                return 0;
        }
        *pc += 4;
    }
}

static uint32_t Rgb(uint16_t c)
{
    return (uint32_t)(c >> 8 & 0xF) * 0x110000u + (uint32_t)(c >> 4 & 0xF) * 0x1100u + (uint32_t)(c & 0xF) * 0x11u;
}

/* One line's pixels and DMA. ponytail: a sprite shows once, from its POS/CTL
   to VSTOP, with no new POS/CTL fetched there: Rodland's sprites stop at the
   window's last line, so a second one couldn't show. */
static void Line(Display *d, unsigned line, uint32_t *row)
{
    unsigned vstart = d->diwstrt >> 8, vstop = d->diwstop >> 8 | (d->diwstop & 0x8000 ? 0 : 0x100);
    unsigned hstart = d->diwstrt & 0xFF, hstop = (d->diwstop & 0xFF) | 0x100;
    int dma = d->dmacon & 0x200, inside = line >= vstart && line < vstop;
    int bpl = dma && d->dmacon & 0x100 && inside, sprites = dma && d->dmacon & 0x20;
    unsigned planes = bpl ? d->bplcon0 >> 12 & 7 : 0, words = ((unsigned)(d->ddfstop - d->ddfstrt) >> 3) + 1;
    /* One playfield: Denise takes sprite priority from PF2P (FS-UAE's
       denise_sprite_colour), not PF1P. */
    unsigned fetch = d->ddfstrt * 2u + 17, pf2p = d->bplcon2 >> 3 & 7;
    uint16_t sa[8] = {0}, sb[8] = {0};
    unsigned sx[8] = {0};
    for (int s = 0; s < 8; s++) {
        unsigned pos = d->spr[s].pos, ctl = d->spr[s].ctl;
        unsigned v0 = pos >> 8 | (ctl & 4) << 6, v1 = ctl >> 8 | (ctl & 2) << 7;
        if (!sprites || line < v0 || line >= v1)
            continue;
        sa[s] = rd16(d->ram, d->spr[s].pt);
        sb[s] = rd16(d->ram, d->spr[s].pt + 2);
        sx[s] = ((pos & 0xFF) << 1 | (ctl & 1)) + 1; /* the sprite's first pixel, in window positions */
        d->spr[s].pt += 4;
    }
    for (unsigned x = 0; row && x < DISPLAY_W; x++) {
        unsigned h = DISPLAY_LEFT + x, c = 0;
        if (!inside || h < hstart || h >= hstop) {
            row[x] = Rgb(d->color[0]);
            continue;
        }
        unsigned i = h - fetch;
        if (h >= fetch && i < words * 16)
            for (unsigned p = 0; p < planes; p++)
                c |= (unsigned)(rd16(d->ram, d->bplpt[p] + (i >> 4) * 2) >> (15 - (i & 15)) & 1) << p;
        for (unsigned n = 0; n < 4; n++) {
            unsigned e = 0, o = 0, ie = h - sx[2 * n], io = h - sx[2 * n + 1];
            if (h >= sx[2 * n] && ie < 16)
                e = (sb[2 * n] >> (15 - ie) & 1) << 1 | (sa[2 * n] >> (15 - ie) & 1);
            if (h >= sx[2 * n + 1] && io < 16)
                o = (sb[2 * n + 1] >> (15 - io) & 1) << 1 | (sa[2 * n + 1] >> (15 - io) & 1);
            unsigned s = d->spr[2 * n + 1].ctl & 0x80 ? (o << 2 | e) : e ? 4 * n + e : o ? 4 * n + o : 0;
            if (s && (n < pf2p || !c)) { /* the pairs in front of the playfield */
                c = 16 + s;
                break;
            }
        }
        row[x] = Rgb(d->color[c]);
    }
    for (unsigned p = 0; p < planes; p++)
        d->bplpt[p] += words * 2 + d->mod[p & 1];
}

int DisplayRender(const uint8_t ram[DISPLAY_RAM], uint32_t cop1lc, uint32_t out[DISPLAY_W * DISPLAY_H],
                  char err[DISPLAY_ERR_LEN])
{
    Display d;
    memset(&d, 0, sizeof d);
    d.ram = ram;
    d.dmacon = 0x280; /* DMAEN and COPEN: the copper is running */
    uint32_t pc = cop1lc;
    unsigned count = 0;
    int end = 0;
    for (unsigned line = 0; line < LINES; line++) {
        if (!end && (end = Copper(&d, &pc, line, &count, err)) < 0)
            return -1;
        Line(&d, line, line >= DISPLAY_TOP ? out + (line - DISPLAY_TOP) * DISPLAY_W : NULL);
    }
    return 0;
}
