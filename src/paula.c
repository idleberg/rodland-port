#include "paula.h"

#include <stdlib.h>

void paula_free(Paula *p) { free(p->log); }

static void latch(PaulaChannel *c)
{
    c->ptr = c->lc;
    c->remain = c->len ? c->len : 0x10000; /* LEN 0 is 65536 words */
}

static void set_dmacon(Paula *p, uint16_t value)
{
    if (value & DMAF_SETCLR)
        p->dmacon |= value & 0x1FFF; /* BBUSY, BZERO are read-only */
    else
        p->dmacon &= (uint16_t)~value;
    for (int n = 0; n < 4; n++) {
        PaulaChannel *c = &p->ch[n];
        int on = (p->dmacon & DMAF_MASTER) && (p->dmacon & 1 << n);
        if (on && !c->on) {
            latch(c);
            c->clock = 0;
            c->odd = 0;
        }
        c->on = on;
    }
}

int paula_write(Paula *p, uint16_t reg, uint16_t value)
{
    if (reg == DMACON) {
        set_dmacon(p, value);
    } else if (reg == INTENA || reg == INTREQ) {
        /* the driver's audio interrupt bits: accepted, ignored */
    } else if (reg >= AUD0LCH && reg <= AUD0DAT + 0x30 && !(reg & 1)) {
        PaulaChannel *c = &p->ch[(reg - AUD0LCH) >> 4];
        switch (reg & 0xF) {
        case 0x0: c->lc = (uint32_t)value << 16 | (c->lc & 0xFFFF); break;
        case 0x2: c->lc = (c->lc & 0xFFFF0000u) | value; break;
        case 0x4: c->len = value; break;
        case 0x6: c->per = value; break;
        case 0x8: c->vol = value; break;
        case 0xA: break; /* AUDxDAT: only DMA feeds it here */
        default: return 0;
        }
    } else {
        return 0;
    }

    if (p->log_len == p->log_cap) {
        p->log_cap = p->log_cap ? 2 * p->log_cap : 256;
        p->log = realloc(p->log, p->log_cap * sizeof *p->log);
        if (!p->log)
            abort();
    }
    p->log[p->log_len++] = (PaulaWrite){reg, value, p->frame};
    return 1;
}

/* PAL Paula clock in Hz. Clocks are kept scaled by 50 so a frame is a whole
   number of them. */
#define PAULA_CLOCK 3546895u

/* Moves c on by clocks (scaled by 50): a byte lasts PER clocks, and the
   word at ptr is done after its second. */
static void step(PaulaChannel *c, uint64_t clocks)
{
    uint64_t cost = 50u * c->per;
    c->clock += clocks;
    while (c->clock >= cost) {
        c->clock -= cost;
        c->odd ^= 1;
        if (c->odd)
            continue;
        c->ptr += 2;
        if (!--c->remain)
            latch(c);
    }
}

void paula_frame(Paula *p, const uint8_t *chip, int16_t *out)
{
    uint64_t at = 0; /* scaled clocks into the frame at sample s */
    for (int s = 0; s < PAULA_FRAME_SAMPLES; s++) {
        uint64_t next = (uint64_t)PAULA_CLOCK * (s + 1) / PAULA_FRAME_SAMPLES;
        int32_t side[2] = {0, 0};
        for (int n = 0; n < 4; n++) {
            PaulaChannel *c = &p->ch[n];
            /* ponytail: PER 0 stalls the channel silent; real Paula misbehaves below 124 */
            if (!c->on || !c->per)
                continue;
            if (out) {
                int8_t b = (int8_t)chip[(c->ptr + (uint32_t)c->odd) & (PAULA_CHIP_SIZE - 1)];
                side[n == 1 || n == 2] += b * (c->vol > 64 ? 64 : c->vol);
            }
            step(c, next - at);
        }
        if (out) {
            out[2 * s] = (int16_t)(side[0] * 2);
            out[2 * s + 1] = (int16_t)(side[1] * 2);
        }
        at = next;
    }
    p->frame++;
}
