#include "reflog.h"

#include "sha256.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static int fail(char err[REFLOG_ERR_LEN], const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, REFLOG_ERR_LEN, fmt, ap);
    va_end(ap);
    return -1;
}

/* A whole token of hex digits no larger than max. */
static int hex(const char *tok, uint32_t max, uint32_t *out)
{
    if (!tok || !*tok || strspn(tok, "0123456789abcdefABCDEF") != strlen(tok) || strlen(tok) > 8)
        return -1;
    unsigned long v = strtoul(tok, NULL, 16);
    if (v > max)
        return -1;
    *out = (uint32_t)v;
    return 0;
}

/* Makes room in *p for item n of size sz; capacity doubles at each power of two. */
int reflog_grow(void *p, uint32_t n, size_t sz)
{
    if (n & (n - 1))
        return 0;
    void *q = realloc(*(void **)p, (n ? (size_t)n * 2 : 1) * sz);
    if (!q)
        return -1;
    *(void **)p = q;
    return 0;
}

/* Header values: set once, not empty, and fit. */
static int set_text(char *dst, size_t cap, const char *rest)
{
    if (dst[0] || !rest || !*rest || strlen(rest) >= cap)
        return -1;
    strcpy(dst, rest);
    return 0;
}

static int parse_frame(InputLog *log, char *rest)
{
    uint32_t v[3];
    char *tok = strtok(rest, " ");
    for (int i = 0; i < 3; i++) {
        if (hex(tok, i == 2 ? 1 : 0xFF, &v[i]))
            return -1;
        tok = strtok(NULL, " ");
    }
    InputFrame *fr = &log->frames[log->nframes];
    memset(fr, 0, sizeof *fr);
    fr->joy1 = (uint8_t)v[0], fr->joy0 = (uint8_t)v[1], fr->ovr = (uint8_t)v[2];
    for (; tok; tok = strtok(NULL, " ")) {
        uint32_t k;
        if (fr->nkeys == INPUT_MAX_KEYS || hex(tok, 0xFF, &k))
            return -1;
        fr->keys[fr->nkeys++] = (uint8_t)k;
    }
    return 0;
}

int inputlog_read(FILE *f, InputLog *log, char err[REFLOG_ERR_LEN])
{
    memset(log, 0, sizeof *log);
    char line[512];
    for (unsigned no = 1; fgets(line, sizeof line, f); no++) {
        size_t len = strcspn(line, "\r\n");
        if (line[len] == '\0' && !feof(f)) {
            inputlog_free(log);
            return fail(err, "line %u: too long", no);
        }
        line[len] = '\0';
        char *sp = strchr(line, ' ');
        char *rest = sp ? sp + 1 : NULL;
        if (sp)
            *sp = '\0';

        const char *why = NULL;
        char gap[48];
        uint32_t frame = 0, vbls = 0, busy = 0;
        if (strcmp(line, "ADF") == 0) {
            if (set_text(log->adf_sha256, sizeof log->adf_sha256, rest) || strlen(rest) != 64 ||
                strspn(rest, "0123456789abcdef") != 64)
                why = "ADF needs a lowercase hex SHA-256, given once";
        } else if (strcmp(line, "FSUAE") == 0) {
            if (set_text(log->fsuae, sizeof log->fsuae, rest))
                why = "FSUAE needs a version, given once";
        } else if (strcmp(line, "REC") == 0) {
            if (set_text(log->rec, sizeof log->rec, rest))
                why = "REC needs a name, given once";
        } else if (strcmp(line, "F") == 0) {
            char *tail = rest ? strchr(rest, ' ') : NULL;
            if (tail)
                *tail++ = '\0';
            if (hex(rest, 0xFFFFFFFF, &frame))
                why = "bad frame number";
            else if (frame != log->nframes) {
                snprintf(gap, sizeof gap, "frame %X, expected %X", frame, log->nframes);
                why = gap;
            } else if (reflog_grow(&log->frames, log->nframes, sizeof *log->frames))
                why = "out of memory";
            else if (!tail || parse_frame(log, tail))
                why = "F needs <frame> <joy1> <joy0> <ovr 0|1> [<key>...], keys at most 16";
            else
                log->nframes++;
        } else if (strcmp(line, "L") == 0) {
            char *t[6];
            int n = 0;
            for (char *tok = rest ? strtok(rest, " ") : NULL; tok && n < 6; tok = strtok(NULL, " "))
                t[n++] = tok;
            uint32_t sector = 0, count = 0;
            if (n < 2 || n == 4 || n > 5 || hex(t[0], 0xFFFFFFFF, &frame) || hex(t[1], 0xFFFFFFFF, &vbls) ||
                (n > 2 && hex(t[2], 0xFFFFFFFF, &busy)) ||
                (n == 5 && (hex(t[3], 0xFFFF, &sector) || hex(t[4], 0xFFFF, &count))))
                why = "L needs <frame> <vbls> [<busy> [<sector> <count>]]";
            else if (frame >= log->nframes || (log->nloads && frame < log->loads[log->nloads - 1].frame))
                why = "L frame out of order";
            else if (reflog_grow(&log->loads, log->nloads, sizeof *log->loads))
                why = "out of memory";
            else
                log->loads[log->nloads++] = (InputLoad){frame, vbls, busy, sector, count};
        } else if (strcmp(line, "S") == 0) {
            char *a = rest ? strtok(rest, " ") : NULL, *b = a ? strtok(NULL, " ") : NULL;
            uint32_t addr;
            if (hex(a, 0xFFFFFFFF, &frame) || hex(b, 0xFFFFFF, &addr) || strtok(NULL, " "))
                why = "S needs <frame> <addr>";
            else if (frame >= log->nframes || (log->nsyncs && frame < log->syncs[log->nsyncs - 1].frame))
                why = "S frame out of order";
            else if (reflog_grow(&log->syncs, log->nsyncs, sizeof *log->syncs))
                why = "out of memory";
            else
                log->syncs[log->nsyncs++] = (InputSync){frame, addr};
        } else if (line[0]) {
            why = "unknown line";
        }
        if (why) {
            inputlog_free(log);
            return fail(err, "line %u: %s", no, why);
        }
    }
    if (!log->adf_sha256[0] || !log->fsuae[0] || !log->rec[0]) {
        inputlog_free(log);
        return fail(err, "header needs ADF, FSUAE and REC lines");
    }
    return 0;
}

int inputlog_write(FILE *f, const InputLog *log)
{
    fprintf(f, "ADF %s\nFSUAE %s\nREC %s\n", log->adf_sha256, log->fsuae, log->rec);
    uint32_t l = 0, s = 0;
    for (uint32_t i = 0; i < log->nframes; i++) {
        const InputFrame *fr = &log->frames[i];
        fprintf(f, "F %X %02X %02X %X", i, fr->joy1, fr->joy0, fr->ovr);
        for (int k = 0; k < fr->nkeys; k++)
            fprintf(f, " %02X", fr->keys[k]);
        fputc('\n', f);
        for (; l < log->nloads && log->loads[l].frame == i; l++) {
            const InputLoad *ld = &log->loads[l];
            fprintf(f, "L %X %X", ld->frame, ld->vbls);
            if (ld->count)
                fprintf(f, " %X %X %X", ld->busy, ld->sector, ld->count);
            else if (ld->busy)
                fprintf(f, " %X", ld->busy);
            fputc('\n', f);
        }
        for (; s < log->nsyncs && log->syncs[s].frame == i; s++)
            fprintf(f, "S %X %X\n", log->syncs[s].frame, log->syncs[s].addr);
    }
    return ferror(f) ? -1 : 0;
}

void inputlog_free(InputLog *log)
{
    free(log->frames);
    free(log->loads);
    free(log->syncs);
    memset(log, 0, sizeof *log);
}

int inputlog_check_adf(const InputLog *log, const uint8_t *adf, size_t len, char err[REFLOG_ERR_LEN])
{
    uint8_t h[32];
    char got[65];
    sha256(adf, len, h);
    for (int i = 0; i < 32; i++)
        snprintf(got + 2 * i, 3, "%02x", h[i]);
    if (strcmp(got, log->adf_sha256) == 0)
        return 0;
    return fail(err, "ADF SHA-256 is %s, the log was recorded on %s", got, log->adf_sha256);
}

void input_seek(InputSource *src, uint32_t frame)
{
    src->next_load = src->next_sync = src->next_bg = 0;
    while (src->next_load < src->log->nloads && src->log->loads[src->next_load].frame < frame)
        src->next_load++;
    while (src->next_sync < src->log->nsyncs && src->log->syncs[src->next_sync].frame < frame)
        src->next_sync++;
    src->next_bg = src->next_sync;
}

const InputFrame *input_frame(InputSource *src, uint32_t frame)
{
    if (src->log)
        return frame < src->log->nframes ? &src->log->frames[frame] : NULL;
    src->out = src->live;
    if (frame != src->live_frame) /* a key goes in once, like a logged one */
        src->out.nkeys = 0;
    InputLog *s = src->session;
    /* the last call for a frame is the one its VblHandler used: the step's
       KeysIn asks for the next frame before the frontend has set it */
    if (s && frame == s->nframes && reflog_grow(&s->frames, s->nframes, sizeof *s->frames) == 0)
        s->nframes++;
    if (s && frame < s->nframes)
        s->frames[frame] = src->out;
    return &src->out;
}

void input_session_load(InputSource *src, uint32_t frame, uint32_t sector, uint32_t count, uint32_t vbls)
{
    InputLog *s = src->session;
    if (s && reflog_grow(&s->loads, s->nloads, sizeof *s->loads) == 0)
        s->loads[s->nloads++] = (InputLoad){frame, vbls, 0, sector, count};
}

long input_load_vbls(InputSource *src, uint32_t frame, uint32_t sector, uint32_t count)
{
    if (src->next_load >= src->log->nloads)
        return -1;
    const InputLoad *ld = &src->log->loads[src->next_load];
    if (ld->frame < frame)
        return -1;
    if (ld->count && (ld->sector != sector || ld->count != count))
        return -2;
    src->next_load++;
    return (long)(ld->frame - frame + ld->vbls + ld->busy);
}

/* The set that closes the CPU-time drift in master1..6 and demo1 (ADR 0009,
   re/notes.md). FS-UAE has 20 breakpoint slots; capture uses four, and
   one more while DiskIo runs. */
const uint32_t SyncPoints[] = {
    SYNC_BACKGROUND, /* TaskImageSum: add.l d0,4(a5), after its loop: the main list doesn't wait */
    0xBA5A, /* PictureBlit: bra BlitQueueAdd, after the plane blits and then() */
    0x4E18, /* LoadingScreen: spawning TaskLoading, after "Loading" is printed */
    0x48BA, /* LevelSetup: bsr LevelCellPairs, after MapDraw and the ladders, before the spawns */
    0x48E0, /* after LevelSetup: the first SpawnTaskVbl back, TaskLevelEnd linked; a VBL in its allocation counts */
    0xBC68, /* FadeIn: bsr WaitFrame, after each step's PaletteRefresh */
    0x44EA, /* Attract: clr.w SongRequest, after HiScoreInit or the last demo */
    0xCA74, /* the high-score table: sf $34D0(a6), after its glyphs, before the reveal task */
    0xBC46, /* FadeOut: bsr WaitFrame, after each step's PaletteRefresh */
    0xBBE4, /* ScreenClear and ScreenFill, after their first BlitQueueWait, before the blit */
    0xCF78, /* ExtraBonus: lea ExtraLetterE, after its PaletteSet, before the letters */
    0xCFD0, /* ExtraBonus: lea ExtraBadge, after the first image sum, before the badge */
    0xCFF2, /* ExtraBonus: moveq #$32,d0, after the second image sum, before the wait */
    0xD06E, /* ExtraBonus: moveq #$10,d0, after its last PaletteRefresh, before BankUnref */
    0xD516, /* PictureShow: bsr CopperWrite, after a page's PaletteSet, before its image and text */
};
const int NSyncPoints = (int)(sizeof SyncPoints / sizeof *SyncPoints);

long input_sync_vbls(InputSource *src, uint32_t frame, uint32_t addr)
{
    if (!src->log->nsyncs)
        return 0;
    while (src->next_sync < src->log->nsyncs && src->log->syncs[src->next_sync].addr == SYNC_BACKGROUND)
        src->next_sync++;
    if (src->next_sync >= src->log->nsyncs)
        return frame < src->log->nframes ? (long)(src->log->nframes - frame) : 0;
    const InputSync *s = &src->log->syncs[src->next_sync];
    if (s->addr != addr || s->frame < frame)
        return -1;
    src->next_sync++;
    return (long)(s->frame - frame);
}

int input_sync_reached(InputSource *src, uint32_t frame, uint32_t addr)
{
    const InputLog *log = src->log;
    while (src->next_bg < log->nsyncs && log->syncs[src->next_bg].addr != addr)
        src->next_bg++;
    if (src->next_bg >= log->nsyncs || log->syncs[src->next_bg].frame > frame)
        return 0;
    src->next_bg++;
    return 1;
}

int trace_write_frame(FILE *txt, uint32_t frame, uint32_t pc, int settled)
{
    return fprintf(txt, "%X %X %d\n", frame, pc, settled ? 1 : 0) < 0 ? -1 : 0;
}

void trace_chip_path(const char *dir, uint32_t frame, char *buf, size_t len)
{
    snprintf(buf, len, "%s/chip_%X.bin", dir, frame);
}

void trace_close(Trace *t)
{
    free(t->pc);
    free(t->settled);
    if (t->vars)
        fclose(t->vars);
    memset(t, 0, sizeof *t);
}

static int trace_fail(Trace *t, char err[REFLOG_ERR_LEN], const char *what, unsigned no)
{
    trace_close(t);
    return fail(err, "trace.txt line %u: %s", no, what);
}

int trace_open(Trace *t, const char *dir, char err[REFLOG_ERR_LEN])
{
    memset(t, 0, sizeof *t);
    if (strlen(dir) >= sizeof t->dir)
        return fail(err, "trace dir path too long");
    strcpy(t->dir, dir);

    char path[600], line[128];
    snprintf(path, sizeof path, "%s/trace.txt", dir);
    FILE *txt = fopen(path, "r");
    if (!txt)
        return fail(err, "can't open %s", path);
    unsigned no = 1;
    for (; fgets(line, sizeof line, txt); no++) {
        char *a = strtok(line, " \r\n"), *b = a ? strtok(NULL, " \r\n") : NULL;
        char *c = b ? strtok(NULL, " \r\n") : NULL;
        uint32_t frame, pc, settled;
        if (hex(a, 0xFFFFFFFF, &frame) || hex(b, 0xFFFFFFFF, &pc) || hex(c, 1, &settled) ||
            strtok(NULL, " \r\n") || frame != t->nframes) {
            fclose(txt);
            return trace_fail(t, err, "needs <frame> <pc> <settled 0|1>, frames from 0 without gaps", no);
        }
        if (reflog_grow(&t->pc, t->nframes, sizeof *t->pc) || reflog_grow(&t->settled, t->nframes, 1)) {
            fclose(txt);
            return trace_fail(t, err, "out of memory", no);
        }
        t->pc[t->nframes] = pc;
        t->settled[t->nframes++] = (uint8_t)settled;
    }
    fclose(txt);

    snprintf(path, sizeof path, "%s/vars.bin", dir);
    t->vars = fopen(path, "rb");
    /* ponytail: long offsets cap vars.bin at 2 GB on Windows (~47 min of frames) */
    if (!t->vars || fseek(t->vars, 0, SEEK_END) || ftell(t->vars) != (long)t->nframes * (long)TIER1_LEN) {
        trace_close(t);
        return fail(err, "%s must hold %u frames of $%X bytes", path, t->nframes, TIER1_LEN);
    }
    return 0;
}

int trace_settled(const Trace *t, uint32_t frame)
{
    return frame < t->nframes && t->settled[frame];
}

int trace_tier1(Trace *t, uint32_t frame, uint8_t out[TIER1_LEN])
{
    if (frame >= t->nframes || !t->vars || fseek(t->vars, (long)frame * (long)TIER1_LEN, SEEK_SET))
        return -1;
    return fread(out, 1, TIER1_LEN, t->vars) == TIER1_LEN ? 0 : -1;
}

int trace_hud_differs(Trace *t, uint32_t frame, const uint8_t *ram)
{
    static uint8_t slice[TIER1_LEN]; /* ponytail: not reentrant, like parity_frame's buffers */
    if (trace_tier1(t, frame, slice))
        return 0;
    return memcmp(ram + HUD_BITMAP, slice + (HUD_BITMAP - TIER1_START), HUD_BITMAP_LEN) != 0;
}

int trace_has_chip(const Trace *t, uint32_t frame)
{
    char path[600];
    trace_chip_path(t->dir, frame, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    int whole = fseek(f, 0, SEEK_END) == 0 && ftell(f) == (long)CHIP_LEN;
    fclose(f);
    return whole;
}

uint32_t hud_site(uint32_t pc)
{
    static const uint32_t sites[] = {0xAED0, 0xAED6, 0xAEDE, 0xAEE6, 0xAEEE, 0xAEF6, 0xAEFE};
    if (pc < sites[0] || pc >= 0xAF04) /* TaskHud's range, HudDrawLevel after it */
        return 0;
    uint32_t at = sites[0];
    for (size_t i = 0; i < sizeof sites / sizeof *sites && sites[i] <= pc; i++)
        at = sites[i];
    return at;
}

static uint32_t be32_at(const uint8_t *m, uint32_t len, uint32_t a)
{
    return a <= len - 4 ? (uint32_t)m[a] << 24 | (uint32_t)m[a + 1] << 16 | (uint32_t)m[a + 2] << 8 | m[a + 3] : 0;
}

uint32_t hud_site_parked(const uint8_t *ram, uint32_t len, uint32_t head)
{
    /* +0 the next block, +$E the saved sp (ram.h's TASK_NEXT, TASK_SP);
       a bounded walk, so a corrupt list still ends */
    uint32_t blk = be32_at(ram, len, head);
    for (int n = 0; blk && blk != head && n < 256; n++, blk = be32_at(ram, len, blk)) {
        uint32_t site = hud_site(be32_at(ram, len, be32_at(ram, len, blk + 0xE)));
        if (site)
            return site;
    }
    return 0;
}

int hud_split(uint32_t site) { return site == 0xAF88 || site == 0xAFFE || site == 0xB076; }

/* The reference's tier 1 word at addr, at frame, is no more than n (the
   port's count before its own spawn); 0 without the frame's tier 1. */
static int ref_word_at_most(Trace *t, uint32_t frame, uint32_t addr, uint16_t n)
{
    static uint8_t slice[TIER1_LEN]; /* ponytail: not reentrant, nor are the rules below */
    if (trace_tier1(t, frame, slice))
        return 0;
    uint32_t at = addr - TIER1_START;
    return (uint16_t)(slice[at] << 8 | slice[at + 1]) <= n;
}

int trace_slide_in_late(Trace *t, uint32_t frame, uint16_t tasks)
{
    if (frame >= t->nframes || t->settled[frame])
        return 0;
    uint32_t pc = t->pc[frame];
    /* SpawnTask, or AllocMemWait and AllocMem under it: an earlier spawn's, unless it linked one more */
    if ((pc >= 0x520A && pc < 0x527E) || (pc >= 0x4F8C && pc < 0x4FF6))
        return ref_word_at_most(t, frame, TASK_COUNT, tasks);
    return (pc >= 0xBA94 && pc < 0xBCAE) || (pc >= 0xC04A && pc <= 0xC05E);
}

int trace_boss_setup_late(Trace *t, uint32_t frame, int palette)
{
    static uint8_t slice[TIER1_LEN]; /* ponytail: not reentrant, like ref_word_at_most's */
    if (frame >= t->nframes || t->settled[frame])
        return 0;
    uint32_t pc = t->pc[frame];
    if (!palette)
        return pc >= 0xBE8E && pc < 0xBF24;
    /* PaletteSet, PaletteWriteList; ColorTint, ColorScale, ColorScaleNibble;
       the bsr QueueClearBoth after it (master14's $30D0) */
    if (!(pc >= 0xBA94 && pc < 0xBACC) && !(pc >= 0xBC7A && pc < 0xBCAE) && pc != BOSS_QUEUE_CLEAR)
        return 0;
    /* FadeIn's steps call ColorScale too: past QueueClearBoth, CopperListA's queue holds its clear */
    return trace_tier1(t, frame, slice) ||
           be32_at(slice, TIER1_LEN, COPPER_LIST_A + 4 - TIER1_START) == COPPER_LIST_A + COPPER_QUEUE;
}

int trace_print_late(Trace *t, uint32_t frame, uint16_t col, uint16_t row)
{
    static uint8_t slice[TIER1_LEN]; /* ponytail: not reentrant, like ref_word_at_most's */
    if (frame >= t->nframes || t->settled[frame])
        return 0;
    uint32_t pc = t->pc[frame]; /* BigGlyph, FireEdge, or PrintString's loop */
    if (!(pc >= 0xC61A && pc < 0xC6BE) && !(pc >= 0x4AE2 && pc < 0x4B06) && !(pc >= 0xC748 && pc < 0xC76C))
        return 0;
    if (trace_tier1(t, frame, slice))
        return 0;
    uint32_t at = PRINT_COL - TIER1_START;
    return (uint16_t)(slice[at] << 8 | slice[at + 1]) == col && (uint16_t)(slice[at + 2] << 8 | slice[at + 3]) == row;
}

int trace_colours_late(Trace *t, uint32_t frame, uint32_t colours, uint16_t dark)
{
    static uint8_t slice[TIER1_LEN]; /* ponytail: not reentrant, like trace_print_late's */
    uint32_t at = PRINT_COLOURS - TIER1_START, fd = FADE_DARK - TIER1_START;
    for (uint32_t f = frame; f < frame + 0x40; f++) {
        if (trace_tier1(t, f, slice))
            return 0;
        if (be32_at(slice, TIER1_LEN, at) == colours && (uint16_t)(slice[fd] << 8 | slice[fd + 1]) == dark)
            return f > frame;
    }
    return 0;
}

int trace_unpack_late(Trace *t, uint32_t frame)
{
    return frame < t->nframes && !t->settled[frame] && t->pc[frame] >= 0xF170 && t->pc[frame] < 0xF2DA;
}

int trace_spawn_linked(Trace *t, uint32_t frame)
{
    return frame < t->nframes && !t->settled[frame] && t->pc[frame] >= 0x5270 && t->pc[frame] < 0x5276;
}

int trace_keys_early(Trace *t, uint32_t frame, uint16_t last)
{
    static uint8_t slice[TIER1_LEN]; /* ponytail: not reentrant, like trace_print_late's */
    if (trace_tier1(t, frame, slice))
        return 0;
    uint32_t at = LAST_KEY_CODE - TIER1_START;
    return (uint16_t)(slice[at] << 8 | slice[at + 1]) != last;
}

int trace_enemy_spawn_late(Trace *t, uint32_t frame, uint16_t spawned)
{
    if (frame >= t->nframes || t->settled[frame] || t->pc[frame] < 0x5E1A || t->pc[frame] >= 0x5E3C)
        return 0;
    return ref_word_at_most(t, frame, ENEMIES_LEFT, spawned);
}

int trace_setup_spawn_late(Trace *t, uint32_t frame, uint16_t tasks)
{
    if (frame >= t->nframes || t->settled[frame])
        return 0;
    uint32_t pc = t->pc[frame];
    if (!(pc >= 0x53A0 && pc < 0x53AC) && !(pc >= 0x5D34 && pc < 0x5E1A))
        return 0;
    return ref_word_at_most(t, frame, TASK_COUNT, tasks);
}

int trace_hud_past(const Trace *t, uint32_t frame)
{
    return frame && frame < t->nframes && t->settled[frame] && !hud_site(t->pc[frame]) && !t->settled[frame - 1] &&
           hud_split(t->pc[frame - 1]);
}

/* HudDrawLevel, HudDrawScores, HudDrawLives, HudDrawExtras, HudDrawPaused,
   HudDrawCheat (to PlayersInit): the yield before the draw's call, for a pc
   inside one; else 0. */
static uint32_t draw_yield(uint32_t pc)
{
    static const uint32_t draws[][2] = {{0xAF04, 0xAED0}, {0xAF82, 0xAEDE}, {0xAFF8, 0xAED6},
                                        {0xB070, 0xAEE6}, {0xB0F0, 0xAEEE}, {0xB14C, 0xAEF6}};
    if (pc < draws[0][0] || pc >= 0xB19E)
        return 0;
    uint32_t at = 0;
    for (size_t i = 0; i < sizeof draws / sizeof *draws && draws[i][0] <= pc; i++)
        at = draws[i][1];
    return at;
}

/* TaskImageSum's loop, a word a pass, and the level's and boss stage's
   waits for its end with AnyPlayerActive, a test a pass: a VBL there finds
   the main list cycling, as in Yield (master8's $7280 hadn't drawn the score
   that changed in it, master8-2's $6A2C the same). */
static int cycling(const Trace *t, uint32_t f)
{
    uint32_t pc = t->pc[f];
    return t->settled[f] || (pc >= 0x52D0 && pc < 0x52E2) || (pc >= 0x4940 && pc < 0x4950) ||
           (pc >= 0x4790 && pc < 0x47A0) || (pc >= 0x463A && pc < 0x464A);
}

int trace_cycling(Trace *t, uint32_t frame) { return frame < t->nframes && cycling(t, frame); }

/* The yield before site in TaskHud's round, wrapping past $AED0. */
static uint32_t yield_before(uint32_t site) { return site == 0xAED0 ? 0xAEFE : site == 0xAED6 ? 0xAED0 : site - 8; }

/* The VBL at f found the main list busy, TaskHud nowhere (a load, Unpack). */
static int main_list_busy(const Trace *t, uint32_t f)
{
    return !t->settled[f] && !draw_yield(t->pc[f]) && !cycling(t, f);
}

/* The next frame's site, or the yield before its draw when it's mid-draw. */
static uint32_t next_site(const Trace *t, uint32_t f)
{
    if (f + 1 >= t->nframes)
        return 0;
    uint32_t n = t->pc[f + 1];
    return t->settled[f + 1] ? hud_site(n) : draw_yield(n);
}

uint32_t trace_hud_site(const Trace *t, uint32_t frame)
{
    if (frame >= t->nframes)
        return 0;
    uint32_t pc = t->pc[frame];
    if (cycling(t, frame)) {
        /* in Yield or MainLoop after a cycling frame, or in TaskImageSum:
           TaskHud is between the last site and the next frame's, which bounds
           it from above (master8's $55CE had drawn EXTRA on its way to $55CF's
           $AED6), else at the last (master8's $8F8 hadn't drawn the lives that
           changed in it) */
        uint32_t f = frame, n;
        if (!t->settled[f] && (n = next_site(t, f)) != 0)
            return n;
        /* cycling with no site, the last of it before a stretch the main
           list is busy and TaskHud nowhere (a load, Unpack): the pass that
           starts it gives TaskHud a yield, and it gets no further than the
           site after, so it's a yield short of that (master13's $126F, in
           Yield, and $2205, in TaskImageSum's loop: the round past the level
           number went before the next level's, drawn after the load) */
        if (!hud_site(pc)) {
            uint32_t g = f + 1, busy_from;
            while (g < t->nframes && cycling(t, g) && !hud_site(t->pc[g]))
                g++;
            for (busy_from = g; g < t->nframes && main_list_busy(t, g);)
                g++;
            if (g > busy_from && g < t->nframes && t->settled[g] && (n = hud_site(t->pc[g])) != 0)
                return yield_before(n);
            /* settled right after such a stretch, the next frame settled at a
               site: the main list just got idle, TaskHud a yield short of it
               (master14's $241, after picture 1's Unpack: lives drawn in $242) */
            if (f && main_list_busy(t, f - 1) && f + 1 < t->nframes && t->settled[f + 1] && (n = hud_site(t->pc[f + 1])) != 0)
                return yield_before(n);
        }
        while (!hud_site(t->pc[f]) && f && cycling(t, f - 1) && !trace_hud_past(t, f)) {
            if ((n = next_site(t, f)) != 0)
                return n;
            f--;
        }
        /* in Yield or MainLoop just after a split, or in a cycling frame
           just after one (master12's $2061, TaskImageSum's loop): TaskHud
           past the draw */
        if (!f || hud_site(t->pc[f]) || t->settled[f - 1] || !hud_split(t->pc[f - 1]))
            return hud_site(t->pc[f]);
        uint32_t least = t->pc[f - 1] == 0xAF88 ? 0xAEE6 : t->pc[f - 1] == 0xAFFE ? 0xAEDE : 0xAEEE;
        /* the next frame settled at a site further on in the round (the
           sites ascend in round order): TaskHud already there (master12's
           $28FA, past the score that changed in its VBL) */
        n = f == frame && frame + 1 < t->nframes && t->settled[frame + 1] ? hud_site(t->pc[frame + 1]) : 0;
        return n > least ? n : least;
    }
    if (hud_split(pc))
        return pc;
    return draw_yield(pc);
}

/* The reference's HUD bitmap changed from frame to the next. */
static int hud_drawn_next(Trace *t, uint32_t frame)
{
    static uint8_t a[TIER1_LEN], b[TIER1_LEN]; /* ponytail: not reentrant, like trace_hud_differs' */
    if (trace_tier1(t, frame, a) || trace_tier1(t, frame + 1, b))
        return 0;
    return memcmp(a + (HUD_BITMAP - TIER1_START), b + (HUD_BITMAP - TIER1_START), HUD_BITMAP_LEN) != 0;
}

int trace_hud_bound(Trace *t, uint32_t frame)
{
    if (!frame || frame + 1 >= t->nframes || !cycling(t, frame) || !next_site(t, frame) ||
        (t->settled[frame + 1] && !hud_drawn_next(t, frame)))
        return 0;
    return !t->settled[frame] || (!hud_site(t->pc[frame]) && cycling(t, frame - 1) && !trace_hud_past(t, frame));
}

static int is_settled_routine(const char *name)
{
    return strcmp(name, "Yield") == 0 || strcmp(name, "MainLoop") == 0 ||
           strcmp(name, "TaskHud") == 0 || strncmp(name, "RunTaskList", 11) == 0;
}

int settled_load(Settled *s, FILE *symbols, char err[REFLOG_ERR_LEN])
{
    memset(s, 0, sizeof *s);
    uint32_t *addrs = NULL, n = 0;
    int yield = 0, mainloop = 0, runlist = 0;
    char line[256], name[128];
    while (fgets(line, sizeof line, symbols)) {
        unsigned long a;
        if (line[0] == '#' || sscanf(line, "%lx %127s", &a, name) != 2)
            continue;
        if (reflog_grow(&addrs, n, sizeof *addrs)) {
            free(addrs);
            return fail(err, "out of memory");
        }
        addrs[n++] = (uint32_t)a;
        if (!is_settled_routine(name))
            continue;
        if (s->n == (int)(sizeof s->lo / sizeof s->lo[0])) {
            free(addrs);
            return fail(err, "too many Yield, MainLoop, TaskHud or RunTaskList* symbols");
        }
        s->lo[s->n++] = (uint32_t)a;
        yield |= strcmp(name, "Yield") == 0;
        mainloop |= strcmp(name, "MainLoop") == 0;
        runlist |= strncmp(name, "RunTaskList", 11) == 0;
    }
    for (int i = 0; i < s->n; i++) {
        s->hi[i] = s->lo[i];
        for (uint32_t j = 0; j < n; j++)
            if (addrs[j] > s->lo[i] && (s->hi[i] == s->lo[i] || addrs[j] < s->hi[i]))
                s->hi[i] = addrs[j];
    }
    free(addrs);
    if (!yield || !mainloop || !runlist)
        return fail(err, "symbols need Yield, MainLoop and RunTaskList*");
    for (int i = 0; i < s->n; i++)
        if (s->hi[i] == s->lo[i])
            return fail(err, "no symbol after $%X to end its range", s->lo[i]);
    return 0;
}

int settled_pc(const Settled *s, uint32_t pc)
{
    for (int i = 0; i < s->n; i++)
        if (pc >= s->lo[i] && pc < s->hi[i])
            return 1;
    return 0;
}
