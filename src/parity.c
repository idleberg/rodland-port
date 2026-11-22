#include "parity.h"

#include <stdlib.h>
#include <string.h>

/* Names from re/symbols.txt; the port's ram.h isn't linked here. */
#define TaskListMain 0x20548u
#define TaskListVbl 0x2065Eu
#define TaskList3 0x20774u

/* Task block: saved sp at +$E, stack up to the priority at +$112. */
#define BLOCK_LEN 0x116u
#define STACK_LO 0xEu
#define STACK_HI 0x112u

/* Lowest supervisor sp, measured in master1 (ticket 09): SUPER_SP_TOP - $2A.
   No margin: a deeper run shows up as named stack bytes below it, so lower
   it then. */
#define SUPER_SP_LOW 0x22A90u

/* VblRegSave, $1458(a6): VblHandler saves the interrupted d0-a5 there. The
   port has no registers to save. */
#define VBL_REG_SAVE 0x208E0u
#define VBL_REG_SAVE_LEN 0x38u

/* VEC_L2_PORTS_CIAA: KeyboardInt ($B8F2) points it at $B95A, which ends
   the key's handshake on a CIA timer interrupt about 125us on and points it
   back. A key that came in just before a VBL leaves $B95A in that frame's
   dump (master13's $1966); only the CPU reads it, and the port's keyboard
   isn't an interrupt. */
#define VEC_L2 0x68u

/* The text routines' scratch (ADR 0008): cursor, screen offset and font at
   $18BC..$18C7(a6), and the $350E(a6) text buffer up to DemoMode. Which HUD
   draw left them is set by CPU time in the original. */
#define TEXT_STATE 0x20D44u
#define TEXT_STATE_LEN 0xCu
#define TEXT_BUF 0x22996u
#define TEXT_BUF_LEN 0xCu

static uint32_t be32(const uint8_t *m, uint32_t a)
{
    a &= CHIP_LEN - 1;
    return (uint32_t)m[a] << 24 | (uint32_t)m[(a + 1) & (CHIP_LEN - 1)] << 16 |
           (uint32_t)m[(a + 2) & (CHIP_LEN - 1)] << 8 | m[(a + 3) & (CHIP_LEN - 1)];
}

static void mask_range(uint8_t mask[CHIP_LEN], uint32_t lo, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++)
        mask[(lo + i) & (CHIP_LEN - 1)] = 1;
}

void parity_mask(const uint8_t *port, uint32_t track, uint32_t track_len, uint8_t mask[CHIP_LEN])
{
    static const uint32_t heads[3] = {TaskListMain, TaskListVbl, TaskList3};
    memset(mask, 0, CHIP_LEN);
    for (int i = 0; i < 3; i++) {
        uint32_t blk = heads[i];
        /* a null link or the cap stops a broken list in the port's RAM */
        for (uint32_t n = 0; blk && n < CHIP_LEN / BLOCK_LEN; n++) {
            mask_range(mask, blk + STACK_LO, STACK_HI - STACK_LO);
            if ((blk = be32(port, blk) & (CHIP_LEN - 1)) == heads[i])
                break;
        }
    }
    mask_range(mask, SUPER_SP_LOW, SUPER_SP_TOP - SUPER_SP_LOW);
    mask_range(mask, VBL_REG_SAVE, VBL_REG_SAVE_LEN);
    mask_range(mask, VEC_L2, 4);
    mask_range(mask, TEXT_STATE, TEXT_STATE_LEN);
    mask_range(mask, TEXT_BUF, TEXT_BUF_LEN);
    mask_range(mask, track, track_len);
}

/* Screen, $89C(a6): the screen's bitplanes. */
#define SCREEN_PTR 0x1FD24u

void blit_tail_mask(const InputLog *log, uint32_t frame, const uint8_t *port, const uint8_t *expected,
                    uint8_t mask[CHIP_LEN])
{
    int started = 0;
    for (uint32_t i = 0; log && i < log->nsyncs && !started; i++)
        started = log->syncs[i].addr == SYNC_SCREEN_BLIT && log->syncs[i].frame + 1 == frame;
    if (!started)
        return;
    uint32_t a = be32(port, SCREEN_PTR) & (CHIP_LEN - 1), end = a + SCREEN_BLIT_LEN;
    while (a < end && port[a & (CHIP_LEN - 1)] == expected[a & (CHIP_LEN - 1)])
        a++;
    for (; a < end; a++)
        mask[a & (CHIP_LEN - 1)] |= 4;
}

void residue_take(Residue *r, const uint8_t *port, uint32_t addr, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        uint32_t a = (addr + i) & (CHIP_LEN - 1);
        r->held[a] = 1, r->val[a] = port[a];
    }
}

void residue_take_task(Residue *r, const uint8_t *port, uint32_t blk)
{
    residue_take(r, port, blk + STACK_LO, STACK_HI - STACK_LO);
}

void residue_copy(Residue *r, const uint8_t *port, uint32_t dst, uint32_t src, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        uint32_t s = (src + i) & (CHIP_LEN - 1);
        if (r->held[s] && port[s] == r->val[s])
            residue_take(r, port, dst + i, 1);
    }
}

void residue_mask(const Residue *r, const uint8_t *port, uint8_t mask[CHIP_LEN])
{
    for (uint32_t a = 0; a < CHIP_LEN; a++)
        mask[a] |= (uint8_t)((r->held[a] && port[a] == r->val[a]) << 1);
}

static int by_addr(const void *a, const void *b)
{
    uint32_t x = ((const Symbol *)a)->addr, y = ((const Symbol *)b)->addr;
    return (x > y) - (x < y);
}

int symbols_load(Symbols *s, FILE *symbols, char err[REFLOG_ERR_LEN])
{
    memset(s, 0, sizeof *s);
    uint32_t cap = 0;
    char line[256];
    while (fgets(line, sizeof line, symbols)) {
        unsigned long a;
        char name[64];
        if (line[0] == '#' || sscanf(line, "%lx %63s", &a, name) != 2)
            continue;
        if (s->n == cap) {
            Symbol *q = realloc(s->sym, (cap = cap ? cap * 2 : 256) * sizeof *q);
            if (!q) {
                symbols_free(s);
                snprintf(err, REFLOG_ERR_LEN, "out of memory");
                return -1;
            }
            s->sym = q;
        }
        s->sym[s->n].addr = (uint32_t)a;
        strcpy(s->sym[s->n++].name, name);
    }
    qsort(s->sym, s->n, sizeof *s->sym, by_addr);
    return 0;
}

void symbols_free(Symbols *s)
{
    free(s->sym);
    memset(s, 0, sizeof *s);
}

/* "Name+$off", "Name" or "$addr" when no symbol precedes it. */
static void name_addr(FILE *out, const Symbols *syms, uint32_t a)
{
    uint32_t lo = 0, hi = syms->n; /* first symbol above a */
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (syms->sym[mid].addr <= a)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo == 0)
        fprintf(out, "$%X", a);
    else if (a == syms->sym[lo - 1].addr)
        fputs(syms->sym[lo - 1].name, out);
    else
        fprintf(out, "%s+$%X", syms->sym[lo - 1].name, a - syms->sym[lo - 1].addr);
}

/* ponytail: a run prints at most this many bytes, then its length */
#define RUN_SHOWN 16u

static void print_bytes(FILE *out, const uint8_t *b, uint32_t n)
{
    for (uint32_t i = 0; i < n && i < RUN_SHOWN; i++)
        fprintf(out, " %02X", b[i]);
    if (n > RUN_SHOWN)
        fprintf(out, " .. ($%X bytes)", n);
}

uint32_t parity_diff(FILE *out, const Symbols *syms, const uint8_t *port, const uint8_t *expected,
                     uint32_t start, uint32_t len, const uint8_t *mask)
{
    uint32_t total = 0;
    for (uint32_t i = 0; i < len;) {
        if (port[i] == expected[i] || mask[start + i]) {
            i++;
            continue;
        }
        uint32_t run = i;
        while (i < len && port[i] != expected[i] && !mask[start + i])
            i++;
        total += i - run;
        if (!out)
            continue;
        name_addr(out, syms, start + run);
        fputs(": expected", out);
        print_bytes(out, expected + run, i - run);
        fputs(", actual", out);
        print_bytes(out, port + run, i - run);
        fputc('\n', out);
    }
    return total;
}

#define GAP_WARN 500u

int parity_frame(Parity *p, uint8_t *port, uint32_t frame)
{
    static uint8_t chip[CHIP_LEN], mask[CHIP_LEN]; /* ponytail: not reentrant, one compare at a time */
    if (frame >= p->trace->nframes) {
        fprintf(p->out, "frame %X is past the trace's %X frames\n", frame, p->trace->nframes);
        return PARITY_ERROR;
    }
    if (!trace_settled(p->trace, frame)) {
        if (++p->gap > p->longest_gap)
            p->longest_gap = p->gap;
        return PARITY_OK;
    }
    p->gap = 0;

    int tier = trace_has_chip(p->trace, frame) ? 2 : 1;
    uint32_t start = tier == 2 ? 0 : TIER1_START, len = tier == 2 ? CHIP_LEN : TIER1_LEN;
    if (tier == 2) {
        char path[600];
        trace_chip_path(p->trace->dir, frame, path, sizeof path);
        FILE *f = fopen(path, "rb");
        size_t got = f ? fread(chip, 1, CHIP_LEN, f) : 0;
        if (f)
            fclose(f);
        if (got != CHIP_LEN) {
            fprintf(p->out, "can't read %s\n", path);
            return PARITY_ERROR;
        }
    } else if (trace_tier1(p->trace, frame, chip)) {
        fprintf(p->out, "can't read frame %X from vars.bin\n", frame);
        return PARITY_ERROR;
    }

    parity_mask(port, p->track, p->track_len, mask);
    if (p->residue)
        residue_mask(p->residue, port, mask);
    if (tier == 2)
        blit_tail_mask(p->log, frame, port, chip, mask);
    if (parity_diff(NULL, p->syms, port + start, chip, start, len, mask)) {
        fprintf(p->out, "frame %X, tier %d, last good tier 2 frame ", frame, tier);
        if (p->has_good_chip)
            fprintf(p->out, "%X\n", p->last_good_chip);
        else
            fputs("none\n", p->out);
        parity_diff(p->out, p->syms, port + start, chip, start, len, mask);
        return PARITY_DIFF;
    }
    /* the original's garbage, which its logic may read (ADR 0015); not where
       another rule masks the port's own use of the byte (a live task's sp) */
    if (p->residue)
        for (uint32_t a = start; a < start + len; a++)
            if (mask[a] == 2)
                port[a] = chip[a - start], p->residue->held[a] = 0;
    p->compared++;
    if (tier == 2)
        p->has_good_chip = 1, p->last_good_chip = frame;
    return PARITY_OK;
}

int parity_finish(Parity *p, int status)
{
    fprintf(p->out, "coverage: %u/%u frames compared, longest unsettled gap %u\n", p->compared,
            p->trace->nframes, p->longest_gap);
    if (p->longest_gap > GAP_WARN)
        fprintf(p->out, "warning: an unsettled gap ran above %u frames\n", GAP_WARN);
    return status;
}
