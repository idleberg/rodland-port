#define _POSIX_C_SOURCE 200809L /* clock_gettime, and snprintf kept visible on macOS */
#include "runner.h"

#include "core.h"

#include <string.h>
#include <time.h>

void (*RunnerStepHook)(uint32_t at, uint64_t ns);

uint64_t host_ns(void)
{
    struct timespec t;
#ifdef _WIN32
    timespec_get(&t, TIME_UTC); /* MSVC has no clock_gettime; wall clock is close enough for step timing */
#else
    clock_gettime(CLOCK_MONOTONIC, &t);
#endif
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

#define TRACK_LEN 0x3300u

/* The track buffer is masked from the first DiskRead through it (or from a
   compare that finds DiskTrackBuf set, for a dump taken with one) until an
   allocation overlaps it: DiskMotorOff frees it with its MFM left in place.
   Then each byte stays masked while the port holds the value it had then
   (Residue, ADR 0010). */
static uint32_t Track;
static Residue Res;

/* A read through another buffer: the last one, freed with its MFM in place
   and never allocated over, becomes residue too (master8's $70E18 at $5327) */
static void TrackRead(uint32_t track)
{
    if (Track && Track != track)
        residue_take(&Res, ram, Track, TRACK_LEN);
    Track = track;
}

static void TaskEnded(uint32_t blk) { residue_take_task(&Res, ram, blk); }
static void ResidueCopied(uint32_t dst, uint32_t src, uint32_t len) { residue_copy(&Res, ram, dst, src, len); }

static void TrackAlloc(uint32_t addr, uint32_t size)
{
    if (Track && addr < Track + TRACK_LEN && Track < addr + size) {
        residue_take(&Res, ram, Track, TRACK_LEN);
        Track = 0;
    }
}

static int read_chip(const char *refdir, uint32_t frame, uint8_t chip[CHIP_LEN], FILE *out)
{
    char path[600];
    trace_chip_path(refdir, frame, path, sizeof path);
    FILE *f = fopen(path, "rb");
    size_t got = f ? fread(chip, 1, CHIP_LEN, f) : 0;
    if (f)
        fclose(f);
    if (got == CHIP_LEN)
        return 0;
    fprintf(out, "can't read %s\n", path);
    return -1;
}

/* Both slow RAM dumps absent, or alike byte for byte. */
static int slow_ram_same(const char *refdir)
{
    char path[600];
    snprintf(path, sizeof path, "%s/slow_first.bin", refdir);
    FILE *a = fopen(path, "rb");
    snprintf(path, sizeof path, "%s/slow_last.bin", refdir);
    FILE *b = fopen(path, "rb");
    int same = !a && !b;
    if (a && b) {
        int x, y;
        do
            x = fgetc(a), y = fgetc(b);
        while (x == y && x != EOF);
        same = x == y;
    }
    if (a)
        fclose(a);
    if (b)
        fclose(b);
    return same;
}

/* The reference's TaskHud site (ADR 0012). */
static Trace *HudTrace;
static uint32_t TraceHudSite(uint32_t frame)
{
    return trace_hud_site(HudTrace, frame);
}
static int TraceHudLap(uint32_t frame) { return trace_hud_differs(HudTrace, frame, ram); }
static int TraceHudPast(uint32_t frame) { return trace_hud_past(HudTrace, frame); }
static int TraceHudBound(uint32_t frame) { return trace_hud_bound(HudTrace, frame); }
static int TraceSlideInLate(uint32_t frame, uint16_t tasks) { return trace_slide_in_late(HudTrace, frame, tasks); }
static int TraceBossSetupLate(uint32_t frame, int palette) { return trace_boss_setup_late(HudTrace, frame, palette); }
static int TracePrintLate(uint32_t frame, uint16_t col, uint16_t row)
{
    return trace_print_late(HudTrace, frame, col, row);
}
static int TraceColoursLate(uint32_t frame, uint32_t colours, uint16_t dark)
{
    return trace_colours_late(HudTrace, frame, colours, dark);
}
static int TraceUnpackLate(uint32_t frame) { return trace_unpack_late(HudTrace, frame); }
static int TraceKeysEarly(uint32_t frame, uint16_t last) { return trace_keys_early(HudTrace, frame, last); }
static int TraceSpawnLinked(uint32_t frame) { return trace_spawn_linked(HudTrace, frame); }
static int TraceCycling(uint32_t frame) { return trace_cycling(HudTrace, frame); }
static int TraceEnemySpawnLate(uint32_t frame, uint16_t spawned)
{
    return trace_enemy_spawn_late(HudTrace, frame, spawned);
}
static int TraceSetupSpawnLate(uint32_t frame, uint16_t tasks) { return trace_setup_spawn_late(HudTrace, frame, tasks); }

/* The frames up to Frame not yet compared: after a step, and before each
   VBL the main list waits through inside one (a sync point's or a load's),
   so a frame the reference settled in is checked then, not after the step
   (master9's $72FB, inside LoadingScreen's $4E18 wait). */
static Parity *Run;
static const InputLog *RunLog;
static uint32_t RunNext;
static int RunStatus;
static void compare_pending(void)
{
    for (; RunStatus == PARITY_OK && RunNext <= Frame && RunNext < RunLog->nframes; RunNext++) {
        if (rd32(DiskTrackBuf))
            Track = rd32(DiskTrackBuf);
        Run->track = Track, Run->track_len = Track ? TRACK_LEN : 0;
        RunStatus = parity_frame(Run, ram, RunNext);
    }
}

int parity_run(const InputLog *log, const char *refdir, uint32_t from, const Symbols *syms, FILE *out)
{
    static uint8_t chip[CHIP_LEN];
    char err[REFLOG_ERR_LEN];
    Trace trace;
    if (trace_open(&trace, refdir, err)) {
        fprintf(out, "%s\n", err);
        return PARITY_ERROR;
    }
    if (!slow_ram_same(refdir)) {
        fputs("slow RAM changed between the first and last frames\n", out);
        trace_close(&trace);
        return PARITY_ERROR;
    }
    if (read_chip(refdir, from, chip, out)) {
        trace_close(&trace);
        return PARITY_ERROR;
    }

    Parity p;
    memset(&p, 0, sizeof p);
    p.trace = &trace, p.syms = syms, p.out = out, p.residue = &Res, p.log = log;
    memset(&Res, 0, sizeof Res);
    InputSource src = {.log = log};
    input_seek(&src, from);
    CoreSeedRam(chip);
    StepSettled = trace_settled(&trace, from);
    HudTrace = &trace;
    HudTargetHook = TraceHudSite;
    HudLapHook = TraceHudLap;
    HudPastHook = TraceHudPast;
    HudBoundHook = TraceHudBound;
    SlideInLateHook = TraceSlideInLate;
    EnemySpawnLateHook = TraceEnemySpawnLate;
    SetupSpawnLateHook = TraceSetupSpawnLate;
    BossSetupLateHook = TraceBossSetupLate;
    PrintLateHook = TracePrintLate;
    ColoursLateHook = TraceColoursLate;
    UnpackLateHook = TraceUnpackLate;
    KeysEarlyHook = TraceKeysEarly;
    SpawnLinkedHook = TraceSpawnLinked;
    BusyOverHook = TraceCycling;
    CoreAttachInput(&src);
    Frame = from;
    Track = 0;
    AllocHook = TrackAlloc;
    DiskReadHook = TrackRead;
    TaskExitHook = TaskEnded;
    ResidueCopyHook = ResidueCopied;

    Run = &p, RunLog = log, RunNext = from, RunStatus = PARITY_OK;
    WaitingFrameHook = compare_pending;
    for (;;) {
        compare_pending();
        if (RunStatus != PARITY_OK || RunNext >= log->nframes)
            break;
        uint32_t at = Frame;
        uint64_t t0 = host_ns();
        int step = CoreStep();
        if (step != STEP_STOPPED && RunnerStepHook)
            RunnerStepHook(at, host_ns() - t0);
        if (RunStatus != PARITY_OK)
            break;
        if (step == STEP_STOPPED) {
            fprintf(out, "frame %X: %s\n", at, CoreStopReason());
            RunStatus = PARITY_DIFF;
        } else if (step == STEP_CAPPED) {
            fprintf(out, "frame %X: the main list didn't settle in %d passes\n", at, STEP_MAX_PASSES);
        }
    }
    WaitingFrameHook = NULL;
    int status = RunStatus;
    AllocHook = NULL;
    DiskReadHook = NULL;
    TaskExitHook = NULL;
    ResidueCopyHook = NULL;
    HudTargetHook = NULL;
    HudLapHook = NULL;
    HudPastHook = NULL;
    HudBoundHook = NULL;
    SlideInLateHook = NULL;
    EnemySpawnLateHook = NULL;
    SetupSpawnLateHook = NULL;
    BossSetupLateHook = NULL;
    PrintLateHook = NULL;
    ColoursLateHook = NULL;
    UnpackLateHook = NULL;
    KeysEarlyHook = NULL;
    SpawnLinkedHook = NULL;
    BusyOverHook = NULL;
    CoreAttachInput(NULL);
    status = parity_finish(&p, status);
    trace_close(&trace);
    return status;
}

/* Boot residue (ADR 0013): what Kickstart, the cracktro, the bootblock and
   Copylock left in memory the game hasn't written by frame 0. Below $100
   that is everything but the three vectors it sets; above, the bodies of
   the heap's free blocks, as the port's free list has them, and the two
   copper lists' bitplanes, which TaskRender's first restore draws. */
static void boot_residue_mask(uint8_t mask[CHIP_LEN])
{
    static const uint32_t lists[2] = {CopperListA, CopperListB};
    memset(mask, 1, 0x100);
    memset(mask + 0x60, 0, 4); /* the Copylock key */
    memset(mask + 0x68, 0, 8); /* KeyboardInt, VblHandler */
    for (uint32_t blk = rd32(FreeListChip); blk; blk = rd32(blk))
        memset(mask + blk + 8, 1, rd32(blk + 4) - 8);
    for (int i = 0; i < 2; i++)
        memset(mask + (rd32(lists[i]) & (CHIP_LEN - 1)), 1, COPPER_PLANES);
}

int parity_boot(const char *refdir, const Symbols *syms, FILE *out)
{
    static uint8_t chip[CHIP_LEN], mask[CHIP_LEN];
    char err[REFLOG_ERR_LEN];
    Trace trace;
    if (trace_open(&trace, refdir, err)) {
        fprintf(out, "%s\n", err);
        return PARITY_ERROR;
    }
    if (read_chip(refdir, 0, chip, out)) {
        trace_close(&trace);
        return PARITY_ERROR;
    }
    memset(ram, 0, RAM_SIZE);
    CoreSeedRam(NULL);
    HudTrace = &trace;
    HudTargetHook = TraceHudSite; /* TaskHud's draws before the first VBL are CPU time */
    CoreBoot(); /* ponytail: a stop here exits 1 from CoreStop, see sched.c */
    HudTargetHook = NULL;
    trace_close(&trace);
    parity_mask(ram, 0, 0, mask);
    boot_residue_mask(mask);
    if (!parity_diff(NULL, syms, ram, chip, 0, CHIP_LEN, mask)) {
        fputs("boot: matches chip_0.bin\n", out);
        return PARITY_OK;
    }
    fputs("boot: differs from chip_0.bin\n", out);
    parity_diff(out, syms, ram, chip, 0, CHIP_LEN, mask);
    return PARITY_DIFF;
}
