#include "capture.h"

#include <errno.h>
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
        else if (strncmp(l, "  D0 ", 5) == 0) {
            s->d0 = (uint32_t)strtoul(l + 5, NULL, 16);
            if ((r = strstr(l, "D1 ")) && r < end)
                s->d1 = (uint32_t)strtoul(r + 3, NULL, 16);
            if ((r = strstr(l, "D2 ")) && r < end)
                s->d2 = (uint32_t)strtoul(r + 3, NULL, 16);
        }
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

int capture_hit(Capture *c, uint32_t pc, uint8_t joy1, uint8_t joy0)
{
    if (reflog_grow(&c->pc, c->nhits, sizeof *c->pc))
        return -1;
    if (c->nhits) {
        if (reflog_grow(&c->log.frames, c->log.nframes, sizeof *c->log.frames))
            return -1;
        c->pending.joy1 = joy1, c->pending.joy0 = joy0;
        c->log.frames[c->log.nframes++] = c->pending;
    }
    memset(&c->pending, 0, sizeof c->pending);
    memcpy(c->pending.keys, c->keys, c->nkeys);
    c->pending.nkeys = c->nkeys;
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
    c->pending.ovr = vertb ? 1 : 0;
}

int capture_load(Capture *c, uint32_t frame, uint32_t vbls, uint32_t sector, uint32_t count)
{
    if (reflog_grow(&c->log.loads, c->log.nloads, sizeof *c->log.loads))
        return -1;
    c->log.loads[c->log.nloads++] = (InputLoad){frame, vbls, 0, sector, count};
    return 0;
}

int capture_sync(Capture *c, uint32_t frame, uint32_t addr)
{
    if (reflog_grow(&c->log.syncs, c->log.nsyncs, sizeof *c->log.syncs))
        return -1;
    c->log.syncs[c->log.nsyncs++] = (InputSync){frame, addr};
    return 0;
}

void capture_busy(const uint8_t *settled, const uint32_t *pc, InputLog *log)
{
    /* TaskHud caught by the VBL: its passes were running, the work done */
    Trace t = {.pc = (uint32_t *)pc, .settled = (uint8_t *)settled, .nframes = log->nframes};
    for (uint32_t i = 0; i < log->nloads; i++) {
        InputLoad *ld = &log->loads[i];
        uint32_t from = ld->frame + ld->vbls + 1, at = from;
        uint32_t end = i + 1 < log->nloads ? log->loads[i + 1].frame : log->nframes;
        /* a sync point reached first does the waiting (ADR 0009), unless
           the main list doesn't wait there */
        for (uint32_t s = 0; s < log->nsyncs; s++)
            if (log->syncs[s].addr != SYNC_BACKGROUND && log->syncs[s].frame >= from && log->syncs[s].frame < end)
                end = log->syncs[s].frame;
        while (at < end && at < log->nframes && !settled[at] && !trace_hud_site(&t, at))
            at++;
        /* a load entered before the main list settles waits out the gap
           itself; one entered in the settled frame comes after its dump */
        ld->busy = at < log->nframes && at <= end && (settled[at] || trace_hud_site(&t, at)) ? at - from : 0;
    }
}

int capture_remove_overlay(const char *home, const char *adf)
{
    const char *name = strrchr(adf, '/');
    name = name ? name + 1 : adf;
    size_t len = strlen(name);
    if (len > 4 && strcmp(name + len - 4, ".adf") == 0)
        len -= 4;
    char path[4096];
    int n = snprintf(path, sizeof path, "%s/Documents/FS-UAE/Save States/rodland/%.*s.sdf", home, (int)len, name);
    if (n < 0 || (size_t)n >= sizeof path) {
        errno = ENAMETOOLONG;
        return -1;
    }
    return remove(path) && errno != ENOENT ? -1 : 0;
}

int capture_split_args(char *text, char **argv, int max)
{
    int n = 0;
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (line[0] == '#')
            continue;
        if (n == max)
            return -1;
        argv[n++] = line;
    }
    return n;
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
    if (n) /* even unsettled: parity starts from chip_0.bin */
        pick[0] = 1;
    for (uint32_t m = 0; m < n; m += 50)
        pick_from(settled, n, m, pick);
    /* the hit after the return is the first state the load left behind */
    for (uint32_t i = 0; i < log->nloads; i++)
        pick_from(settled, n, log->loads[i].frame + log->loads[i].vbls + 1, pick);
}
