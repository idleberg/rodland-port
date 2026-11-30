/* rodland-capture [--late] <rec> <run> <last vsync>: replays a master FS-UAE
   recording twice and writes the input log and reference trace to
   work/ref/<run>/. <last vsync> is the record run's "amiga vsync counter = N";
   frames in vsyncs from N on are never captured.

   Run from the repo root (`mise run capture`). FS-UAE comes from $FSUAE_BIN and
   the ADF from $RODLAND_ADF, else the fixture path; FS-UAE is given the same ADF
   and the run's emu/<run>.fs-uae-args, as the recording was, and $KICKSTART_ROM
   if it's set (else emu/rodland.fs-uae's Kickstart).
   The debugger is driven over FS-UAE's stdin and stdout: each command is
   written once the previous prompt has been read.

   Pass 1 writes trace.txt and vars.bin; pass 2 replays again, takes the
   tier 2 dumps and the slow RAM dumps, and checks it saw the same frames.
   input.log comes last, with each load's busy count from pass 1's settled
   flags, and an S line for each sync point (reflog.h) the main list
   reached. --late accepts a recording that entered the debugger after
   VblHandler was installed (a test recording, not a master run). */
#include "capture.h"
#include "sha256.h"

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define FSUAE_VERSION "3.2.35"
#define VBL_HANDLER 0xBD08u
#define KEY_DECODED 0xB908u /* KeyDecoded: d0.b is the code, see re/notes.md */
#define OVERRUN_READ 0xBD4Au /* the instruction after $BD44's INTREQR read: d0 */
#define DISK_IO 0xE934u
#define INPUTEVENT_SPC_ENTERDEBUGGER 290 /* FS-UAE's inputevents.def */
#define JOY_PORTS 0x1F4FAu
#define SLOW_START 0xC00000u
#define SLOW_LEN 0x80000u
#define VERTB 0x20u /* INTREQR bit 5 */
#define PATH_LEN (PATH_MAX + 64) /* a realpath() result plus a suffix */
/* ponytail: one fixed limit per prompt; a working replay reaches its first
   prompt in well under a minute and the rest come every frame */
#define PROMPT_TIMEOUT 120
#define STR_(x) #x
#define STR(x) STR_(x)

static pid_t emu_pid;
static char emu_rec[PATH_LEN]; /* the fresh copy FS-UAE replays */

/* Also stops FS-UAE: it would otherwise run on without its debugger. */
static int die(const char *fmt, ...)
{
    if (emu_pid > 0) {
        kill(emu_pid, SIGTERM);
        waitpid(emu_pid, NULL, 0);
        remove(emu_rec);
    }
    va_list ap;
    va_start(ap, fmt);
    fputs("capture: ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    exit(1);
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

/* --- FS-UAE over pipes --- */

static FILE *emu_in, *emu_out;
static char *buf;
static size_t buf_cap;

/* A replay that stops short of the debugger (seen: stuck in the cracktro)
   would otherwise hang the driver for good. */
static void on_timeout(int sig)
{
    (void)sig;
    static const char msg[] = "capture: no debugger prompt from FS-UAE in " STR(PROMPT_TIMEOUT) " s: the replay stalled\n";
    write(2, msg, sizeof msg - 1);
    kill(emu_pid, SIGTERM);
    unlink(emu_rec);
    _exit(1);
}

/* Reads until the debugger prompt: a '>' at the start of a line. Command
   output follows the prompt on its line, so the text starts mid-line, but
   nothing a command prints starts with '>'. */
static const char *emu_prompt(void)
{
    size_t n = 0;
    int c, bol = 1;
    alarm(PROMPT_TIMEOUT);
    while ((c = fgetc(emu_out)) != EOF) {
        if (c == '>' && bol)
            break;
        if (n + 2 > buf_cap && !(buf = realloc(buf, buf_cap = buf_cap * 2 + 4096)))
            die("out of memory");
        buf[n++] = (char)c;
        bol = c == '\n';
    }
    alarm(0);
    if (c == EOF)
        die("FS-UAE exited before its debugger prompt");
    buf[n] = '\0';
    /* a host input event in playback truncates the recording and FS-UAE
       records from there (recording.c, fs_uae_record_input_event) */
    const char *ev = strstr(buf, "record input event");
    if (ev)
        die("FS-UAE took a host input event, so the replay left the recording (%.*s). "
            "Keep the FS-UAE window unfocused and hands off mouse and keyboard.",
            (int)strcspn(ev, "\n"), ev);
    return buf;
}

static const char *emu_cmd(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(emu_in, fmt, ap);
    va_end(ap);
    fputc('\n', emu_in);
    fflush(emu_in);
    return emu_prompt();
}

static void emu_mem(uint32_t addr, uint8_t out[16])
{
    if (debug_parse_mem(emu_cmd("m %x 1", addr), addr, out))
        die("no memory line for $%X in: %s", addr, buf);
}

/* emu/<run>.fs-uae-args, as `mise run record` passed them: port 0's mode
   decides whether JOY0DAT reads the replayed stick or a mouse */
#define MAX_RUN_ARGS 16
static char *run_args[MAX_RUN_ARGS];
static int nrun_args;
static char kickstart[PATH_LEN]; /* "--kickstart_file=..." from $KICKSTART_ROM, else empty */

static void load_run_args(const char *run)
{
    static char text[4096];
    char path[PATH_LEN];
    snprintf(path, sizeof path, "emu/%s.fs-uae-args", run);
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    size_t n = fread(text, 1, sizeof text - 1, f);
    if (!feof(f))
        die("%s is over %zu bytes", path, sizeof text - 1);
    fclose(f);
    text[n] = '\0';
    if ((nrun_args = capture_split_args(text, run_args, MAX_RUN_ARGS)) < 0)
        die("%s has over %d options", path, MAX_RUN_ARGS);
}

static void emu_start(const char *fsuae, const char *rec, const char *adf)
{
    int to[2], from[2];
    if (pipe(to) || pipe(from))
        die("pipe: %s", strerror(errno));
    char record[PATH_LEN], floppy[PATH_LEN];
    snprintf(record, sizeof record, "--record=%s", rec);
    snprintf(floppy, sizeof floppy, "--floppy_drive_0=%s", adf);
    /* an earlier run's high-score save would be read back; the port reads the clean ADF */
    if (!getenv("HOME") || capture_remove_overlay(getenv("HOME"), adf))
        die("can't remove FS-UAE's floppy overlay: %s", getenv("HOME") ? strerror(errno) : "$HOME isn't set");
    if ((emu_pid = fork()) < 0)
        die("fork: %s", strerror(errno));
    if (emu_pid == 0) {
        dup2(to[0], 0);
        dup2(from[1], 1);
        close(to[1]);
        close(from[0]);
        /* interrupts: Paula is emulated as recorded but nothing plays, which
           would only stutter at every breakpoint */
        char *args[9 + MAX_RUN_ARGS] = {(char *)fsuae, "emu/rodland.fs-uae", record, floppy,
                                        "--initial_input_grab=0", "--automatic_input_grab=0",
                                        "--uae_sound_output=interrupts"};
        memcpy(args + 7, run_args, nrun_args * sizeof *run_args);
        if (*kickstart)
            args[7 + nrun_args] = kickstart;
        execvp(fsuae, args);
        fprintf(stderr, "capture: can't run %s: %s\n", fsuae, strerror(errno));
        _exit(127);
    }
    close(to[0]);
    close(from[1]);
    signal(SIGALRM, on_timeout);
    emu_in = fdopen(to[1], "w");
    emu_out = fdopen(from[0], "r");
}

static void emu_quit(void)
{
    fputs("q\n", emu_in);
    fclose(emu_in);
    while (fgetc(emu_out) != EOF)
        ;
    fclose(emu_out);
    waitpid(emu_pid, NULL, 0);
}

static int is_sync_point(uint32_t addr)
{
    for (int i = 0; i < NSyncPoints; i++)
        if (SyncPoints[i] == addr)
            return 1;
    return 0;
}

/* --- one replay --- */

typedef struct {
    const char *fsuae, *rec, *adf, *dir;
    int late;
    long last_vsync;
    /* pass 2 only: the frames pass 1 found, and which get tier 2 */
    uint32_t nframes;
    const uint8_t *tier2;
} Pass;

static void copy_file(const char *from, const char *to)
{
    FILE *a = fopen(from, "rb"), *b = a ? fopen(to, "wb") : NULL;
    if (!b)
        die("can't copy %s to %s", from, to);
    char block[65536];
    size_t n;
    while ((n = fread(block, 1, sizeof block, a)) > 0)
        fwrite(block, 1, n, b);
    fclose(a);
    if (fclose(b))
        die("can't write %s", to);
}

/* Replays a fresh copy of the recording into c. Pass 1 dumps tier 1 for
   every hit into <dir>/t1/; pass 2 takes the tier 2 and slow RAM dumps. */
static void replay(const Pass *p, int pass, Capture *c)
{
    char *copy = emu_rec, abs[PATH_MAX];
    if (!realpath(p->dir, abs)) /* FS-UAE needs --record absolute */
        die("can't open %s", p->dir);
    snprintf(copy, sizeof emu_rec, "%s/pass%d.rec", abs, pass);
    copy_file(p->rec, copy); /* FS-UAE appends to it on exit */
    emu_start(p->fsuae, copy, p->adf);
    capture_init(c);

    DebugStop st;
    uint8_t m[16];
    debug_parse_stop(emu_prompt(), -1, &st);
    long vsync = st.vsync, hit_vsync = -1;
    emu_mem(0x6C, m);
    if (be32(m) == VBL_HANDLER && !p->late)
        die("%s entered the debugger after VblHandler ($BD08) was installed, so frame 0 isn't in it.\n"
            "Re-record with left Cmd+D during the bootblock or cracktro (ticket 09), or pass --late "
            "to capture a test recording anyway.", p->rec);
    emu_cmd("f %x", VBL_HANDLER);

    int started = 0;
    struct {
        uint32_t ret, a7;   /* return address and sp at entry; ret 0 when idle */
        uint32_t frame, hits; /* the frame it was called in, c->nhits then */
        uint32_t sector, count; /* D1.w and D2.w at entry */
    } disk = {0};
    for (;;) {
        debug_parse_stop(emu_cmd("g"), vsync, &st);
        vsync = st.vsync;
        if (st.bp == VBL_HANDLER) {
            /* frame 0 is the first entry with $6C pointing at VblHandler */
            if (!started) {
                emu_mem(0x6C, m);
                if (be32(m) != VBL_HANDLER)
                    continue;
                started = 1;
                emu_cmd("f %x", KEY_DECODED);
                emu_cmd("f %x", OVERRUN_READ);
                emu_cmd("f %x", DISK_IO);
                for (int i = 0; i < NSyncPoints; i++)
                    emu_cmd("f %x", SyncPoints[i]);
            }
            /* after the recording's end the vsync lines stop: count hits */
            hit_vsync = hit_vsync < 0 || st.vsync > hit_vsync ? st.vsync : hit_vsync + 1;
            /* the recording ends in vsync last_vsync - 1 (see re/notes.md);
               a load can carry the next hit past it */
            if (hit_vsync >= p->last_vsync)
                break;
            uint32_t k = c->nhits;
            emu_mem(st.a7, m); /* SR word, then the interrupted PC */
            uint32_t pc = be32(m + 2);
            emu_mem(JOY_PORTS, m);
            if (m[0] || m[2])
                die("frame %X: JoyPort high bytes %02X %02X aren't 0", k, m[0], m[2]);
            if (capture_hit(c, pc, m[1], m[3]))
                die("out of memory");
            if (pass == 1) {
                emu_cmd("S %s/t1/%X.bin %x %x", p->dir, k, TIER1_START, TIER1_LEN);
            } else if (k < p->nframes) {
                if (p->tier2[k])
                    emu_cmd("S %s/chip_%X.bin 0 %x", p->dir, k, CHIP_LEN);
                if (k == 0)
                    emu_cmd("S %s/slow_first.bin %x %x", p->dir, SLOW_START, SLOW_LEN);
                if (k == p->nframes - 1)
                    emu_cmd("S %s/slow_last.bin %x %x", p->dir, SLOW_START, SLOW_LEN);
            }
            /* the last hit inside the recording: the frame it opens would
               be closed by a hit past the end, so don't run on */
            if (hit_vsync + 1 >= p->last_vsync)
                break;
        } else if (st.bp == KEY_DECODED) {
            if (capture_key(c, (uint8_t)st.d0))
                die("frame %X: more than %d key codes", c->nhits, INPUT_MAX_KEYS);
        } else if (st.bp == OVERRUN_READ) {
            capture_overrun(c, st.d0 & VERTB);
        } else if (st.bp == DISK_IO) {
            /* DiskIo has several exits and never yields: catch the return
               with a temporary breakpoint on the return address */
            if (disk.ret)
                die("DiskIo entered again before it returned");
            emu_mem(st.a7, m);
            disk.ret = be32(m), disk.a7 = st.a7, disk.frame = c->nhits - 1, disk.hits = c->nhits;
            disk.sector = st.d1 & 0xFFFF, disk.count = st.d2 & 0xFFFF;
            /* toggling a permanent breakpoint would remove it */
            if (disk.ret == VBL_HANDLER || disk.ret == KEY_DECODED || disk.ret == OVERRUN_READ ||
                disk.ret == DISK_IO || is_sync_point(disk.ret))
                die("DiskIo returns to $%X, which already has a breakpoint", disk.ret);
            emu_cmd("f %x", disk.ret);
        } else if (is_sync_point(st.bp)) {
            if (capture_sync(c, c->nhits - 1, st.bp))
                die("out of memory");
        } else if (st.bp && st.bp == disk.ret) {
            if (st.a7 != disk.a7 + 4)
                die("DiskIo's return address $%X reached with sp $%X, entered with $%X", disk.ret, st.a7, disk.a7);
            emu_cmd("f %x", disk.ret);
            if (capture_load(c, disk.frame, c->nhits - disk.hits, disk.sector, disk.count))
                die("out of memory");
            disk.ret = 0;
        } else if (!st.bp && strstr(buf, "event: " STR(INPUTEVENT_SPC_ENTERDEBUGGER) " state: 1")) {
            /* Cmd+D pressed while recording (master5's vsync 7349): the
               replay plays it back; whether it stops depends on breakpoint timing */
            continue;
        } else {
            die("unexpected debugger stop: %s", buf);
        }
    }
    emu_quit();
    remove(copy);
    emu_pid = 0;
    if (!started)
        die("no VblHandler entry before vsync %ld", p->last_vsync);
}

static void mkdir_p(const char *path)
{
    char tmp[PATH_LEN];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *s = tmp + 1; ; s++)
        if (*s == '/' || !*s) {
            char end = *s;
            *s = '\0';
            if (mkdir(tmp, 0755) && errno != EEXIST)
                die("can't create %s: %s", tmp, strerror(errno));
            if (!(*s = end))
                break;
        }
}

static void fsuae_version(const char *fsuae)
{
    char cmd[PATH_LEN], v[64] = "";
    snprintf(cmd, sizeof cmd, "'%s' --version", fsuae);
    FILE *f = popen(cmd, "r");
    if (!f || !fgets(v, sizeof v, f))
        die("can't run %s --version", fsuae);
    pclose(f);
    v[strcspn(v, "\r\n")] = '\0';
    if (strcmp(v, FSUAE_VERSION) != 0)
        die("FS-UAE is %s, reference runs need %s", v, FSUAE_VERSION);
}

int main(int argc, char **argv)
{
    Pass p = {0};
    if (argc > 1 && strcmp(argv[1], "--late") == 0)
        p.late = 1, argc--, argv++;
    char *end;
    if (argc != 4 || (p.last_vsync = strtol(argv[3], &end, 10)) <= 0 || *end)
        die("usage: rodland-capture [--late] <rec> <run> <last vsync>");
    const char *run = argv[2];
    if (!*run || strspn(run, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.") != strlen(run) ||
        run[0] == '.')
        die("run name: letters, digits, '_', '-' and '.' only");
    load_run_args(run);

    p.fsuae = getenv("FSUAE_BIN") ? getenv("FSUAE_BIN") : "fs-uae";
    fsuae_version(p.fsuae);
    char rec[PATH_MAX], adf[PATH_MAX], dir[PATH_LEN], path[PATH_LEN + 32];
    const char *adf_path = getenv("RODLAND_ADF") ? getenv("RODLAND_ADF") : "rom/rodland.adf";
    if (!realpath(argv[1], rec))
        die("can't open %s", argv[1]);
    if (!realpath(adf_path, adf))
        die("can't open %s", adf_path);
    p.rec = rec, p.adf = adf;
    if (getenv("KICKSTART_ROM")) {
        char kick[PATH_MAX];
        if (!realpath(getenv("KICKSTART_ROM"), kick))
            die("can't open %s", getenv("KICKSTART_ROM"));
        snprintf(kickstart, sizeof kickstart, "--kickstart_file=%s", kick);
    }

    char err[REFLOG_ERR_LEN];
    Settled settled;
    FILE *f = fopen("re/symbols.txt", "r");
    if (!f)
        die("can't open re/symbols.txt (run from the repo root)");
    if (settled_load(&settled, f, err))
        die("re/symbols.txt: %s", err);
    fclose(f);

    /* the header: ADF hash, FS-UAE version, .rec name */
    InputLog head = {0};
    static uint8_t disk[901120 + 1];
    if (!(f = fopen(adf, "rb")))
        die("can't open %s", adf);
    size_t len = fread(disk, 1, sizeof disk, f);
    fclose(f);
    uint8_t h[32];
    sha256(disk, len, h);
    for (int i = 0; i < 32; i++)
        snprintf(head.adf_sha256 + 2 * i, 3, "%02x", h[i]);
    snprintf(head.fsuae, sizeof head.fsuae, "%s", FSUAE_VERSION);
    snprintf(head.rec, sizeof head.rec, "%s", strrchr(rec, '/') + 1);

    snprintf(dir, sizeof dir, "work/ref/%s", run);
    p.dir = dir;
    snprintf(path, sizeof path, "%s/t1", dir);
    mkdir_p(path);

    /* pass 1: input log, trace.txt, tier 1; the log is written once the
       settled flags give each load's busy count */
    Capture one;
    replay(&p, 1, &one);
    uint32_t n = one.log.nframes;
    if (!n)
        die("no whole frame before vsync %ld", p.last_vsync);
    memcpy(one.log.adf_sha256, head.adf_sha256, sizeof head.adf_sha256);
    memcpy(one.log.fsuae, head.fsuae, sizeof head.fsuae);
    memcpy(one.log.rec, head.rec, sizeof head.rec);
    uint8_t *flags = malloc(n), *pick = malloc(n), *slice = malloc(TIER1_LEN);
    if (!flags || !pick || !slice)
        die("out of memory");
    snprintf(path, sizeof path, "%s/trace.txt", dir);
    FILE *txt = fopen(path, "w");
    snprintf(path, sizeof path, "%s/vars.bin", dir);
    FILE *vars = fopen(path, "wb");
    if (!txt || !vars)
        die("can't write the trace in %s", dir);
    for (uint32_t k = 0; k < one.nhits; k++) {
        snprintf(path, sizeof path, "%s/t1/%X.bin", dir, k);
        if (k < n) {
            flags[k] = (uint8_t)settled_pc(&settled, one.pc[k]);
            trace_write_frame(txt, k, one.pc[k], flags[k]);
            if (!(f = fopen(path, "rb")) || fread(slice, 1, TIER1_LEN, f) != TIER1_LEN)
                die("tier 1 dump %s is missing or short", path);
            fclose(f);
            fwrite(slice, 1, TIER1_LEN, vars);
        }
        remove(path);
    }
    snprintf(path, sizeof path, "%s/t1", dir);
    rmdir(path);
    if (fclose(txt) | fclose(vars))
        die("can't write the trace in %s", dir);

    /* pass 2: tier 2 at frames chosen from pass 1's settled flags */
    capture_tier2(flags, &one.log, pick);
    p.nframes = n, p.tier2 = pick;
    Capture two;
    replay(&p, 2, &two);
    if (two.log.nframes != n || two.log.nloads != one.log.nloads || two.log.nsyncs != one.log.nsyncs ||
        memcmp(two.log.frames, one.log.frames, n * sizeof *one.log.frames) ||
        memcmp(two.log.loads, one.log.loads, one.log.nloads * sizeof *one.log.loads) ||
        memcmp(two.log.syncs, one.log.syncs, one.log.nsyncs * sizeof *one.log.syncs) ||
        memcmp(two.pc, one.pc, n * sizeof *one.pc))
        die("pass 2 didn't replay pass 1's frames: the replay isn't deterministic");
    capture_busy(flags, one.pc, &one.log);
    while (one.log.nsyncs && one.log.syncs[one.log.nsyncs - 1].frame >= n) /* hit in the unclosed last frame */
        one.log.nsyncs--;
    snprintf(path, sizeof path, "%s/input.log", dir);
    if (!(f = fopen(path, "w")) || inputlog_write(f, &one.log) || fclose(f))
        die("can't write %s", path);

    uint32_t nsettled = 0, ndumps = 0;
    for (uint32_t k = 0; k < n; k++)
        nsettled += flags[k], ndumps += pick[k];
    printf("capture: %s: %u frames (%u settled), %u loads, %u tier 2 dumps in %s\n", head.rec, n, nsettled,
           one.log.nloads, ndumps, dir);
    capture_free(&one);
    capture_free(&two);
    free(flags);
    free(pick);
    free(slice);
    return 0;
}
