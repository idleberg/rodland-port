/* parity [--from <frame>] <log> <refdir>: checks the port against one
   reference run, from chip_<frame>.bin (hex, default 0). A run whose frame 0
   caught the main list mid-routine starts from a later settled frame.
   parity --boot <refdir>: checks the boot path against its frame-0 dump.
   parity --session <log> [--wav <file>]: replays a rodland session log from
   boot twice (no stop, the same RAM at the end and the same audio, not all
   silent, the log's frame count), writing the audio to a WAV if asked.
   Run from the repo root: symbols come from re/symbols.txt and the ADF from
   $ADF, else the fixture path. Never shipped. Exit codes in parity.h.
   parity --cost ...: any of the above, also timing each step and the
   DisplayRender after it, as the player pays them in one frame, and naming
   the worst frames (extra-frame-cost ticket 01). Headless.
   parity --budget <ms> <first>-<last> ...: --cost, and PARITY_DIFF if any
   frame from <first> to <last> (hex) costs more than <ms> (ticket 02). */
#include "core.h"
#include "display.h"
#include "runner.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *what, const char *detail)
{
    fprintf(stderr, "parity: %s%s\n", what, detail);
    return PARITY_ERROR;
}

/* --cost: one step's host time, and the display render after it. */
typedef struct {
    uint32_t at, frames;
    uint64_t step, render;
} Cost;
static Cost *Costs;
static size_t NCosts, CapCosts;

#define BUDGET_NS 20000000u /* a frame at 50 Hz */
#define WORST 12
/* --budget: the most a frame in [BudgetFirst, BudgetLast] may cost; 0 is none */
static uint64_t BudgetNs;
static uint32_t BudgetFirst, BudgetLast;

static void cost_step(uint32_t at, uint64_t ns)
{
    static uint32_t pixels[DISPLAY_W * DISPLAY_H];
    char err[DISPLAY_ERR_LEN];
    uint64_t t0 = host_ns();
    DisplayRender(ram, Cop1lc, pixels, err); /* a stop costs what it cost; parity reports stops */
    uint64_t render = host_ns() - t0;
    if (NCosts == CapCosts) {
        CapCosts = CapCosts ? 2 * CapCosts : 4096;
        if (!(Costs = realloc(Costs, CapCosts * sizeof *Costs))) {
            fputs("parity: out of memory\n", stderr);
            exit(PARITY_ERROR);
        }
    }
    Costs[NCosts++] = (Cost){at, Frame > at ? Frame - at : 1, ns, render};
}

/* Per frame the step ran: a load's frames are allowed their time. */
static uint64_t per_frame(const Cost *c) { return (c->step + c->render) / c->frames; }

static int by_cost(const void *a, const void *b)
{
    uint64_t x = per_frame(a), y = per_frame(b);
    return x < y ? 1 : x > y ? -1 : 0;
}

/* PARITY_DIFF if --budget's window went over it or was never reached */
static int cost_report(void)
{
    uint64_t step = 0, render = 0, worst = 0;
    size_t over = 0, in = 0;
    uint32_t worst_at = 0;
    for (size_t i = 0; i < NCosts; i++) {
        step += Costs[i].step, render += Costs[i].render;
        over += per_frame(&Costs[i]) > BUDGET_NS;
        if (BudgetNs && Costs[i].at >= BudgetFirst && Costs[i].at <= BudgetLast) {
            in++;
            if (per_frame(&Costs[i]) > worst)
                worst = per_frame(&Costs[i]), worst_at = Costs[i].at;
        }
    }
    int rc = PARITY_OK;
    if (BudgetNs) {
        printf("budget: frames %X..%X, worst %X at %.3f ms of %.3f ms\n", (unsigned)BudgetFirst,
               (unsigned)BudgetLast, (unsigned)worst_at, worst / 1e6, BudgetNs / 1e6);
        if (!in || worst > BudgetNs)
            rc = PARITY_DIFF;
    }
    if (!NCosts)
        return rc;
    printf("cost: %zu steps, mean step %.3f ms, mean render %.3f ms, %zu over %u ms a frame\n", NCosts,
           step / 1e6 / NCosts, render / 1e6 / NCosts, over, BUDGET_NS / 1000000);
    qsort(Costs, NCosts, sizeof *Costs, by_cost);
    puts("worst:  frame  frames  step ms  render ms");
    for (size_t i = 0; i < NCosts && i < WORST; i++)
        printf("     %8X  %6u  %7.3f  %9.3f\n", (unsigned)Costs[i].at, (unsigned)Costs[i].frames,
               Costs[i].step / 1e6, Costs[i].render / 1e6);
    return rc;
}

/* A replay's audio: FNV-1a over its PCM, whether any of it is sound, and
   the WAV to write it to, if any. */
typedef struct {
    uint64_t hash;
    int loud;
    FILE *wav;
} Audio;

static void put_le(uint8_t *at, uint32_t v, int n)
{
    for (int i = 0; i < n; i++)
        at[i] = (uint8_t)(v >> 8 * i);
}

/* The canonical 44-byte header of 16-bit stereo PCM at PAULA_RATE. */
static void wav_header(FILE *f, uint32_t frames)
{
    uint32_t data = frames * PAULA_FRAME_SAMPLES * 4;
    uint8_t h[44] = "RIFF\0\0\0\0WAVEfmt \20\0\0\0\1\0\2\0\0\0\0\0\0\0\0\0\4\0\20\0data";
    put_le(h + 4, 36 + data, 4);
    put_le(h + 24, PAULA_RATE, 4);
    put_le(h + 28, PAULA_RATE * 4, 4);
    put_le(h + 40, data, 4);
    fwrite(h, 1, sizeof h, f);
}

/* The last step's frames. Nonzero, having said why, if it ran more than the
   core keeps. */
static int audio_step(Audio *a)
{
    if (PcmFrames > CORE_PCM_FRAMES) {
        printf("frame %X: a step ran %u frames, the core keeps %u of their audio\n", (unsigned)Frame,
               (unsigned)PcmFrames, (unsigned)CORE_PCM_FRAMES);
        return 1;
    }
    for (uint32_t f = 0; f < PcmFrames; f++) {
        uint8_t le[sizeof Pcm[0]];
        for (int i = 0; i < 2 * PAULA_FRAME_SAMPLES; i++) {
            put_le(le + 2 * i, (uint16_t)Pcm[f][i], 2);
            a->loud |= Pcm[f][i] != 0;
        }
        for (size_t i = 0; i < sizeof le; i++)
            a->hash = (a->hash ^ le[i]) * 0x100000001B3u;
        if (a->wav)
            fwrite(le, 1, sizeof le, a->wav);
    }
    return 0;
}

/* The session log from boot, from cleared RAM and no tasks, to its end.
   Nonzero, having said why, on a stop or a frame count off the log's. */
static int replay(const InputLog *log, uint8_t *end, Audio *audio)
{
    memset(ram, 0, RAM_SIZE);
    TasksResume(); /* drops the last replay's coroutines */
    paula_free(&paula);
    paula = (Paula){0};
    *audio = (Audio){.hash = 0xCBF29CE484222325u, .wav = audio->wav};
    InputSource src = {.log = log};
    CoreAttachInput(NULL); /* not the last replay's, gone with its frame */
    CoreSeedRam(NULL);
    CoreBoot();
    if (audio_step(audio)) /* any frames the boot ran: Frame counts them */
        return 1;
    CoreAttachInput(&src);
    NCosts = 0; /* the last replay's costs */
    while (Frame < log->nframes) {
        uint32_t at = Frame;
        uint64_t t0 = host_ns();
        int step = CoreStep();
        if (step != STEP_STOPPED && RunnerStepHook) /* as parity_run does */
            RunnerStepHook(at, host_ns() - t0);
        if (step == STEP_STOPPED) {
            printf("frame %X, level %u: %s\n", (unsigned)Frame, (unsigned)rd16(LevelIndex), CoreStopReason());
            return 1;
        }
        if (audio_step(audio))
            return 1;
    }
    if (Frame != log->nframes) {
        printf("ended on frame %X, the log has %X\n", (unsigned)Frame, (unsigned)log->nframes);
        return 1;
    }
    memcpy(end, ram, RAM_SIZE);
    return 0;
}

/* A session log (rodland's), replayed twice: no stop, the same RAM at the
   end of both, the same audio, not all silent, and as many frames as the
   log. The first replay's audio goes to wav, if given. */
static int session(const InputLog *log, const char *wav)
{
    static uint8_t first[RAM_SIZE], second[RAM_SIZE];
    Audio a = {0}, b = {0};
    if (wav) {
        if (!(a.wav = fopen(wav, "wb")))
            return fail("can't write ", wav);
        wav_header(a.wav, log->nframes);
    }
    int bad = replay(log, first, &a);
    if (a.wav && fclose(a.wav))
        return fail("can't write ", wav);
    if (bad || replay(log, second, &b))
        return PARITY_DIFF;
    if (a.hash != b.hash) {
        puts("replays' audio differs");
        return PARITY_DIFF;
    }
    if (!a.loud) {
        puts("the session's audio is all silent");
        return PARITY_DIFF;
    }
    for (uint32_t at = 0; at < RAM_SIZE; at++)
        if (first[at] != second[at]) {
            printf("replays differ first at $%X: %02X, %02X\n", (unsigned)at, first[at], second[at]);
            return PARITY_DIFF;
        }
    printf("session: %X frames, replayed twice the same, audio too, ends on level %u\n", (unsigned)log->nframes,
           (unsigned)rd16(LevelIndex));
    return PARITY_OK;
}

int main(int argc, char **argv)
{
    uint32_t from = 0;
    if (argc > 1 && strcmp(argv[1], "--cost") == 0) {
        RunnerStepHook = cost_step;
        argc--, argv++;
    } else if (argc > 3 && strcmp(argv[1], "--budget") == 0) {
        char *ms, *dash, *end;
        BudgetNs = strtoul(argv[2], &ms, 10) * 1000000u;
        BudgetFirst = (uint32_t)strtoul(argv[3], &dash, 16);
        BudgetLast = (uint32_t)strtoul(*dash == '-' ? dash + 1 : dash, &end, 16);
        /* strtoul takes a sign and spaces: only digits may start each number */
        if (!isdigit((unsigned char)*argv[2]) || !isxdigit((unsigned char)*argv[3]) ||
            !isxdigit((unsigned char)dash[*dash == '-']) || !BudgetNs || *ms || *dash != '-' || *end ||
            BudgetLast < BudgetFirst)
            return fail("--budget: <ms> <first>-<last>, hex frames", "");
        RunnerStepHook = cost_step;
        argc -= 3, argv += 3;
    }
    if (argc > 2 && strcmp(argv[1], "--from") == 0) {
        char *end;
        from = (uint32_t)strtoul(argv[2], &end, 16);
        if (!*argv[2] || *end)
            return fail("--from: a hex frame, not ", argv[2]);
        argc -= 2, argv += 2;
    }
    int boot = argc == 3 && strcmp(argv[1], "--boot") == 0;
    int sess = (argc == 3 || argc == 5) && strcmp(argv[1], "--session") == 0;
    const char *wav = NULL;
    if (sess && argc == 5) {
        if (strcmp(argv[3], "--wav") != 0)
            return fail("--session: --wav <file>, not ", argv[3]);
        wav = argv[4];
        argc = 3;
    }
    if (argc != 3)
        return fail("usage: parity [--cost | --budget <ms> <first>-<last>] [--from <frame>] <log> <refdir> | parity --boot <refdir> | parity --session <log> [--wav <file>]", "");

    char err[REFLOG_ERR_LEN];
    Symbols syms;
    FILE *f = fopen("re/symbols.txt", "r");
    if (!f)
        return fail("can't open ", "re/symbols.txt");
    int rc = symbols_load(&syms, f, err);
    fclose(f);
    if (rc)
        return fail("re/symbols.txt: ", err);

    const char *path = getenv("ADF") ? getenv("ADF") : "rom/Rodland (1991)(Sales Curve)[cr CSL].adf";
    if (!(f = fopen(path, "rb")))
        return fail("can't open ", path);
    static uint8_t adf[901120 + 1];
    size_t len = fread(adf, 1, sizeof adf, f);
    fclose(f);
    if (CoreLoadAdf(adf, len, err))
        return fail("ADF: ", err);
    if (boot)
        return parity_boot(argv[2], &syms, stdout);

    InputLog log;
    const char *log_path = sess ? argv[2] : argv[1];
    if (!(f = fopen(log_path, "r")))
        return fail("can't open ", log_path);
    rc = inputlog_read(f, &log, err);
    fclose(f);
    if (rc || inputlog_check_adf(&log, adf, len, err))
        return fail("input log: ", err);
    rc = sess ? session(&log, wav) : parity_run(&log, argv[2], from, &syms, stdout);
    int over = cost_report();
    if (!rc)
        rc = over;
    inputlog_free(&log);
    symbols_free(&syms);
    return rc;
}
