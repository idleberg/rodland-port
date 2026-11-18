#undef NDEBUG /* the checks must run in every build type */
#include "core.h"
#include "runner.h"

#include <assert.h>
#include <string.h>

/* Synthetic only: a reference run built by hand from empty task lists, no
   ADF. With no tasks a frame only ticks TickCount and writes the JoyPorts. */

static char Dir[512];
static Symbols Syms;
static InputFrame Frames[3] = {{.joy1 = 0x01, .joy0 = 0x02}, {.joy1 = 0x04, .joy0 = 0x08}};
static InputLog Log = {.frames = Frames, .nframes = 3};
static uint8_t Chip0[CHIP_LEN], Slice[TIER1_LEN];

static FILE *open_in(const char *name, const char *mode)
{
    char path[600];
    snprintf(path, sizeof path, "%s/%s", Dir, name);
    FILE *f = fopen(path, mode);
    assert(f);
    return f;
}

static void write_file(const char *name, const uint8_t *data, size_t len)
{
    FILE *f = open_in(name, "wb");
    assert(fwrite(data, 1, len, f) == len);
    fclose(f);
}

static void remove_in(const char *name)
{
    char path[600];
    snprintf(path, sizeof path, "%s/%s", Dir, name);
    remove(path);
}

/* 3 settled frames. Frame f has ticked f times and holds frame f-1's
   JoyPort bytes. plant, if nonzero, flips that address in frame 2. */
static void make_run(uint32_t plant)
{
    memset(ram, 0, RAM_SIZE);
    MemInit();
    TaskListsInit();
    memcpy(Chip0, ram, CHIP_LEN);
    remove_in("chip_1.bin"); /* left by a failed run */
    remove_in("slow_first.bin");
    remove_in("slow_last.bin");
    write_file("chip_0.bin", Chip0, CHIP_LEN);
    FILE *txt = open_in("trace.txt", "w"), *vars = open_in("vars.bin", "wb");
    for (uint32_t f = 0; f < 3; f++) {
        memcpy(Slice, Chip0 + TIER1_START, TIER1_LEN);
        Slice[TickCount + 3 - TIER1_START] = (uint8_t)f;
        if (f) {
            Slice[JoyPort1 + 1 - TIER1_START] = Frames[f - 1].joy1;
            Slice[JoyPort0 + 1 - TIER1_START] = Frames[f - 1].joy0;
        }
        if (f == 2 && plant)
            Slice[plant - TIER1_START] ^= 0xFF;
        assert(trace_write_frame(txt, f, 0x5124, 1) == 0);
        assert(fwrite(Slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    }
    fclose(txt);
    fclose(vars);
}

/* Runs parity, returning its status; the report lands in Report. */
static char Report[4096];

static int run_from(uint32_t from)
{
    FILE *out = tmpfile();
    assert(out);
    int rc = parity_run(&Log, Dir, from, &Syms, out);
    rewind(out);
    Report[fread(Report, 1, sizeof Report - 1, out)] = '\0';
    fclose(out);
    return rc;
}

static int run(void) { return run_from(0); }

static void expect_text(const char *want)
{
    if (!strstr(Report, want)) {
        fprintf(stderr, "report:\n%s\ndoesn't contain \"%s\"\n", Report, want);
        assert(0);
    }
}

static void test_clean_run_passes(void)
{
    make_run(0);
    assert(run() == PARITY_OK);
    expect_text("coverage: 3/3 frames compared, longest unsettled gap 0\n");
}

static void test_difference_in_frame_2_is_named(void)
{
    make_run(Player1 + 2);
    assert(run() == PARITY_DIFF);
    expect_text("frame 2, tier 1, last good tier 2 frame 0\n"); /* chip_0.bin is tier 2 */
    expect_text("Player1+$2: expected FF, actual 00\n");
    expect_text("coverage: 2/3 frames compared");
}

static void test_difference_in_vbl_reg_save_is_ignored(void)
{
    make_run(0x208E0 + 0x10);
    assert(run() == PARITY_OK);
}

/* chip_0.bin with one never-run VBL task: its stack holds just its entry. */
static void test_untranslated_task_stops(void)
{
    make_run(0);
    memcpy(ram, Chip0, CHIP_LEN);
    uint32_t blk = AllocMem(0x116);
    wr32(TaskListVbl, blk), wr32(TaskListVbl + 4, blk);
    wr32(blk, TaskListVbl), wr32(blk + 4, TaskListVbl);
    wr32(blk + 0x10E, 0xC05E); /* a VBL task MainInit spawns, not translated yet */
    wr32(blk + TASK_SP, blk + 0x10E);
    write_file("chip_0.bin", ram, CHIP_LEN);
    assert(run() == PARITY_DIFF);
    expect_text("frame 0: untranslated: resume point at $C05E\n");
    expect_text("coverage: 1/3 frames compared");
}

/* The live track buffer is masked in tier 2. */
static void test_track_buffer_is_masked(void)
{
    static uint8_t chip1[CHIP_LEN];
    make_run(0);
    Chip0[DiskTrackBuf + 1] = 0x04; /* $40000 */
    write_file("chip_0.bin", Chip0, CHIP_LEN);
    memcpy(chip1, Chip0, CHIP_LEN);
    chip1[0x40000 + 0x32FF] = 0x44; /* raw MFM the port never writes */
    chip1[TickCount + 3] = 1;
    chip1[JoyPort1 + 1] = 0x01, chip1[JoyPort0 + 1] = 0x02;
    write_file("chip_1.bin", chip1, CHIP_LEN);
    Log.nframes = 2; /* vars.bin has no track buffer pointer for frame 2 */
    assert(run() == PARITY_OK);

    chip1[0x40000 + 0x3300] = 0x44; /* just past it */
    write_file("chip_1.bin", chip1, CHIP_LEN);
    assert(run() == PARITY_DIFF);
    expect_text("frame 1, tier 2");
    Log.nframes = 3;
    remove_in("chip_1.bin");
}

static void test_slow_ram_must_not_change(void)
{
    static const uint8_t first[4] = {1, 2, 3, 4}, last[4] = {1, 2, 3, 5};
    make_run(0);
    write_file("slow_first.bin", first, 4);
    write_file("slow_last.bin", first, 4);
    assert(run() == PARITY_OK);
    write_file("slow_last.bin", last, 4);
    assert(run() == PARITY_ERROR);
    expect_text("slow RAM changed between the first and last frames");
    remove_in("slow_first.bin");
    remove_in("slow_last.bin");
}

/* A run whose frame 0 caught the main list mid-routine starts from a later
   settled frame's dump instead. */
static void test_starts_from_a_later_dump(void)
{
    static uint8_t chip1[CHIP_LEN];
    make_run(0);
    memcpy(chip1, Chip0, CHIP_LEN);
    chip1[TickCount + 3] = 1;
    chip1[JoyPort1 + 1] = 0x01, chip1[JoyPort0 + 1] = 0x02;
    remove_in("chip_0.bin"); /* never read */
    assert(run_from(1) == PARITY_ERROR);
    expect_text("chip_1.bin");
    write_file("chip_1.bin", chip1, CHIP_LEN);
    assert(run_from(1) == PARITY_OK);
    expect_text("coverage: 2/3 frames compared");
    remove_in("chip_1.bin");
}

/* The frame-cost replay's seam: one call per step, with the frame it
   started on. 3 frames compared take 2 steps. */
static uint32_t Steps[8], NSteps;
static void count_step(uint32_t at, uint64_t ns)
{
    (void)ns;
    assert(NSteps < 8);
    Steps[NSteps++] = at;
}

static void test_step_hook_sees_every_step(void)
{
    make_run(0);
    NSteps = 0;
    RunnerStepHook = count_step;
    assert(run() == PARITY_OK);
    RunnerStepHook = NULL;
    assert(NSteps == 2 && Steps[0] == 0 && Steps[1] == 1);
}

static void test_missing_dump_is_harness_error(void)
{
    make_run(0);
    remove_in("chip_0.bin");
    assert(run() == PARITY_ERROR);
    expect_text("chip_0.bin");
}

/* argv[1]: an empty directory for the synthetic reference run */
int main(int argc, char **argv)
{
    assert(argc == 2);
    snprintf(Dir, sizeof Dir, "%s", argv[1]);
    FILE *f = tmpfile();
    fputs("00020C28 Player1 data\n00020C78 Player2 data\n", f);
    rewind(f);
    char err[REFLOG_ERR_LEN];
    assert(symbols_load(&Syms, f, err) == 0);
    fclose(f);
    test_clean_run_passes();
    test_difference_in_frame_2_is_named();
    test_difference_in_vbl_reg_save_is_ignored();
    test_untranslated_task_stops();
    test_track_buffer_is_masked();
    test_slow_ram_must_not_change();
    test_starts_from_a_later_dump();
    test_missing_dump_is_harness_error();
    test_step_hook_sees_every_step();
    symbols_free(&Syms);
    puts("ok");
    return 0;
}
