#include "capture.h"

#include <stdlib.h>
#include <string.h>

void debug_parse_stop(const char *text, long vsync, DebugStop *s)
{
    memset(s, 0, sizeof *s);
    s->vsync = vsync;
    for (const char *l = text, *end; *l; l = *end ? end + 1 : end) {
        end = l + strcspn(l, "\n");
        unsigned long v, line;
        unsigned sum;
        int n = 0;
        char c;
        const char *r;
        if (sscanf(l, "%lu/%lu %c", &v, &line, &c) == 3 && c == '(')
            s->vsync = (long)v;
        else if (l[0] == '-' && sscanf(l, "- %8x%n", &sum, &n) == 1 && l + n == end && n == 10)
            s->vsync++;
        else if (strncmp(l, "Breakpoint at ", 14) == 0)
            s->bp = (uint32_t)strtoul(l + 14, NULL, 16);
        else if (strncmp(l, "  D0 ", 5) == 0)
            s->d0 = (uint32_t)strtoul(l + 5, NULL, 16);
        else if (strncmp(l, "  A4 ", 5) == 0 && (r = strstr(l, "A7 ")) && r < end)
            s->a7 = (uint32_t)strtoul(r + 3, NULL, 16);
    }
}

int debug_parse_mem(const char *text, uint32_t addr, uint8_t out[16])
{
    char want[10];
    snprintf(want, sizeof want, "%08X ", addr);
    const char *l = strstr(text, want);
    if (!l)
        return -1;
    l += 9;
    for (int i = 0; i < 8; i++) {
        unsigned w;
        int n;
        if (sscanf(l, "%4x%n", &w, &n) != 1 || n != 4)
            return -1;
        out[2 * i] = (uint8_t)(w >> 8), out[2 * i + 1] = (uint8_t)w;
        l += 5;
    }
    return 0;
}

void capture_init(Capture *c)
{
    memset(c, 0, sizeof *c);
}

void capture_free(Capture *c)
{
    inputlog_free(&c->log);
    free(c->pc);
    memset(c, 0, sizeof *c);
}

/* Doubles at each power of two, like reflog.c's. */
static int grow(void *p, uint32_t n, size_t sz)
{
    if (n & (n - 1))
        return 0;
    void *q = realloc(*(void **)p, (n ? (size_t)n * 2 : 1) * sz);
    if (!q)
        return -1;
    *(void **)p = q;
    return 0;
}

int capture_hit(Capture *c, uint32_t pc, uint8_t joy1, uint8_t joy0)
{
    if (grow(&c->pc, c->nhits, sizeof *c->pc))
        return -1;
    if (c->nhits) {
        if (grow(&c->log.frames, c->log.nframes, sizeof *c->log.frames))
            return -1;
        c->open.joy1 = joy1, c->open.joy0 = joy0;
        c->log.frames[c->log.nframes++] = c->open;
    }
    memset(&c->open, 0, sizeof c->open);
    memcpy(c->open.keys, c->keys, c->nkeys);
    c->open.nkeys = c->nkeys;
    c->nkeys = 0;
    c->pc[c->nhits++] = pc;
    return 0;
}

int capture_key(Capture *c, uint8_t code)
{
    if (c->nkeys == INPUT_MAX_KEYS)
        return -1;
    c->keys[c->nkeys++] = code;
    return 0;
}

void capture_overrun(Capture *c, int vertb)
{
    c->open.ovr = vertb ? 1 : 0;
}

int capture_load(Capture *c, uint32_t frame, uint32_t vbls)
{
    if (grow(&c->log.loads, c->log.nloads, sizeof *c->log.loads))
        return -1;
    c->log.loads[c->log.nloads++] = (InputLoad){frame, vbls};
    return 0;
}

static void pick_from(const uint8_t *settled, uint32_t n, uint32_t from, uint8_t *pick)
{
    while (from < n && !settled[from])
        from++;
    if (from < n)
        pick[from] = 1;
}

void capture_tier2(const uint8_t *settled, const InputLog *log, uint8_t *pick)
{
    uint32_t n = log->nframes;
    memset(pick, 0, n);
    if (n)
        pick[0] = 1;
    for (uint32_t m = 0; m < n; m += 50)
        pick_from(settled, n, m, pick);
    /* the hit after the return is the first state the load left behind */
    for (uint32_t i = 0; i < log->nloads; i++)
        pick_from(settled, n, log->loads[i].frame + log->loads[i].vbls + 1, pick);
}
