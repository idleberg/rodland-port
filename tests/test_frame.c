#undef NDEBUG /* the checks must run in every build type */
#include "core.h"
#include "disk.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static InputFrame Frames[16];
static InputLoad Loads[4];
static InputSync Syncs[4];
static InputLog Log = {.frames = Frames, .nframes = 16, .loads = Loads, .syncs = Syncs};
static InputSource Src;
static uint8_t Dump[RAM_SIZE];

static void reset(void)
{
    memset(ram, 0, RAM_SIZE);
    MemInit();
    TaskListsInit();
    memset(Frames, 0, sizeof Frames);
    Log.nloads = Log.nsyncs = 0;
    Src = (InputSource){.log = &Log};
    CoreAttachInput(&Src);
    Frame = 0;
}

static void test_empty_lists_settle(void)
{
    reset();
    assert(CoreStep() == STEP_SETTLED);
    assert(MainPasses == 2);
    assert(Frame == 1 && rd32(TickCount) == 1);
}

static void TaskRestless(void)
{
    for (;;) {
        Yield();
        Yield();
    }
}

static void test_restless_task_hits_cap(void)
{
    reset();
    SpawnTaskMain(0, 0x116, TaskRestless);
    assert(CoreStep() == STEP_CAPPED);
    assert(MainPasses == STEP_MAX_PASSES);
    assert(CoreStep() == STEP_CAPPED); /* not fatal */
    assert(Frame == 2);
}

/* A TaskHud stand-in: yields from three of TaskHud's sites in turn. */
static int HudRuns;
static void TaskHudLike(void)
{
    for (;;) {
        HudRuns++;
        YieldHud(0xAED0);
        YieldHud(0xAED6);
        YieldHud(0xAEDE);
    }
}

static uint32_t Target;
static uint32_t target(uint32_t frame)
{
    (void)frame;
    return Target;
}

/* Without a reference site TaskHud keeps every step unsettled, as it does
   the original's spare time: each step runs all its passes, so every HUD
   field is redrawn. */
static void test_hud_without_a_target_runs_to_the_cap(void)
{
    reset();
    HudTargetHook = NULL;
    SpawnTaskMain(0, 0x116, TaskHudLike);
    assert(CoreStep() == STEP_CAPPED);
    assert(MainPasses == STEP_MAX_PASSES && HudSite == 0xAED0); /* 64 = 21 * 3 + 1 */
}

/* With a target the step runs on until TaskHud sits at it, settled. */
static void test_step_ends_at_the_hud_target(void)
{
    reset();
    CoreSeedRam(NULL);
    HudTargetHook = target;
    Target = 0xAED0;
    HudRuns = 0;
    SpawnTaskMain(0, 0x116, TaskHudLike);
    assert(CoreStep() == STEP_SETTLED);
    assert(MainPasses == 4 && HudSite == 0xAED0 && HudRuns == 2);
    assert(StepSettled);

    /* after a settled step the main list is idle and TaskHud gets round
       every draw first: 7 yields at least, then on to the site */
    Target = 0xAED6;
    assert(CoreStep() == STEP_SETTLED);
    assert(MainPasses == 7 && HudSite == 0xAED6);
    assert(Frame == 2 && rd32(TickCount) == 2);
    Target = 0xAED6; /* already there: a whole cycle on is 9 */
    assert(CoreStep() == STEP_SETTLED);
    assert(MainPasses == 9 && HudSite == 0xAED6);

    /* after an unsettled one it was busy: the first time two passes agree
       with TaskHud there */
    StepSettled = 0;
    Target = 0xAEDE;
    assert(CoreStep() == STEP_SETTLED);
    assert(MainPasses == 4 && HudSite == 0xAEDE);
    HudTargetHook = NULL;
}

/* TaskHud's two-player draw, as the port has it: a split site between the
   halves, yielded at only while the step's target is that site. */
static void TaskHudSplitLike(void)
{
    for (;;) {
        YieldHud(0xAED6);
        HudSplit(0xAFFE);
        YieldHud(0xAEDE);
    }
}

/* A reference frame that caught TaskHud between a draw's two halves: the
   step stops there. After one such frame the next step takes 6 moves at
   least, a yield short of a round; after two in a row the main list was
   busy, and a first pass can do, the original only finishing the draw.
   Without the split as a target the halves run straight through. */
static void test_step_at_a_split_draw(void)
{
    reset();
    CoreSeedRam(NULL);
    HudTargetHook = target;
    Target = 0xAED6;
    SpawnTaskMain(0, 0x116, TaskHudSplitLike);
    assert(CoreStep() == STEP_SETTLED && HudSite == 0xAED6);
    Target = 0xAFFE; /* after a settled step: 7 moves, the split counting */
    assert(CoreStep() == STEP_SETTLED);
    assert(HudSite == 0xAFFE && MainPasses == 7);
    Target = 0xAEDE; /* one split: 6 moves at least, AEDE at 1, 3, 5, 7 */
    assert(CoreStep() == STEP_SETTLED);
    assert(HudSite == 0xAEDE && MainPasses == 7);
    Target = 0xAFFE;
    assert(CoreStep() == STEP_SETTLED && HudSite == 0xAFFE && MainPasses == 8);
    Target = 0xAFFE; /* two in a row; AFFE at 3, then 6, not a whole 9 */
    assert(CoreStep() == STEP_SETTLED && HudSite == 0xAFFE && MainPasses == 6);
    Target = 0xAEDE; /* busy: the rest of the draw and its yield */
    assert(CoreStep() == STEP_SETTLED);
    assert(HudSite == 0xAEDE && MainPasses == 1);
    Target = 0xAEDE; /* settled again: a round, no split yields in it */
    assert(CoreStep() == STEP_SETTLED);
    assert(HudSite == 0xAEDE && MainPasses == 8);
    HudTargetHook = NULL;
}

static int Differs;
static int differs(uint32_t frame)
{
    (void)frame;
    return Differs;
}

/* After a split, as after a settled step, a step to another site goes the
   short way, and a round more only while HudLapHook says the reference's
   HUD differs there: master5's $1142 (one split, the short way) and $D4F
   (two, a round more). */
static int after_split(int splits, int differ)
{
    reset();
    CoreSeedRam(NULL);
    HudTargetHook = target;
    HudLapHook = differs;
    Differs = 0;
    Target = 0xAED6;
    SpawnTaskMain(0, 0x116, TaskHudSplitLike);
    assert(CoreStep() == STEP_SETTLED && HudSite == 0xAED6);
    for (int i = 0; i < splits; i++) {
        Target = 0xAFFE;
        assert(CoreStep() == STEP_SETTLED && HudSite == 0xAFFE);
    }
    Target = 0xAEDE, Differs = differ;
    assert(CoreStep() == STEP_SETTLED && HudSite == 0xAEDE);
    HudTargetHook = NULL, HudLapHook = NULL;
    return MainPasses;
}

static void test_step_after_a_split_laps_by_the_hud(void)
{
    /* one split: TaskHud held at it (master8's $5007), so AEDE at 1 and
       the pass agreeing; then 7 more and the pass agreeing */
    assert(after_split(1, 0) == 2 && after_split(1, 1) == 10);
    /* two: the first pass can end it; then 7 more and the pass agreeing */
    assert(after_split(2, 0) == 1 && after_split(2, 1) == 9);
}

static int LoadNow;
static void TaskLoadOnCue(void)
{
    for (;;) {
        if (LoadNow) {
            LoadNow = 0;
            DiskIo(0, 0, 0x8000, 0);
        }
        Yield();
    }
}

/* A load inside the step is busy time, even after a settled step: the
   first time TaskHud is there ends it. TaskHud gets to $AED6 in the pass
   the load starts in, and is held there (HudHold) while the next pass
   shows the rest settled, as the original's sat at that yield through the
   load (master5's $251). */
static void test_step_across_a_load_takes_the_first_hud_match(void)
{
    reset();
    CoreSeedRam(NULL);
    HudTargetHook = target;
    Target = 0xAED0;
    SpawnTaskMain(0, 0x116, TaskHudLike);
    SpawnTaskMain(1, 0x116, TaskLoadOnCue);
    assert(CoreStep() == STEP_SETTLED && MainPasses == 4 && Frame == 1);

    Loads[0] = (InputLoad){.frame = 1, .vbls = 3};
    Log.nloads = 1;
    LoadNow = 1;
    Target = 0xAED6;
    assert(CoreStep() == STEP_SETTLED);
    assert(Frame == 2 + 3 && MainPasses == 2 && HudSite == 0xAED6); /* not 4, a round later */
    HudTargetHook = NULL;
}

/* The first step from a dump the reference has settled: one pass can do,
   TaskHud yielding where it stood (the original's frame 0 to 1). */
static void test_first_step_from_a_settled_seed(void)
{
    reset();
    CoreSeedRam(NULL);
    StepSettled = 1;
    HudTargetHook = target;
    Target = 0xAED0;
    SpawnTaskMain(0, 0x116, TaskHudLike);
    assert(CoreStep() == STEP_SETTLED);
    assert(MainPasses == 1 && HudSite == 0xAED0);
    HudTargetHook = NULL;
}

static int VblRuns;

static void TaskVblCount(void)
{
    for (;;) {
        VblRuns++;
        Yield();
    }
}

static void test_pause_freezes_tick(void)
{
    reset();
    SpawnTaskVbl(0, 0x116, TaskVblCount);
    VblRuns = 0;
    Frames[0].nkeys = 1;
    Frames[0].keys[0] = 0x19; /* P down */
    Frames[1].nkeys = 1;
    Frames[1].keys[0] = 0x99; /* P up */
    for (int i = 0; i < 3; i++)
        assert(CoreStep() == STEP_SETTLED);
    assert(rd8(Paused) == 0xFF);
    assert(rd32(TickCount) == 0 && VblRuns == 0);
    assert(Frame == 3);
    assert(rd16(LastKeyCode) == 0);           /* the release was consumed too */
    assert(!(rd8(KeyMatrix + 3) & 0x02));     /* $19 released */
    assert(paula.log_len == 4);               /* AUDxVOL zeroed */

    Frames[3].nkeys = 1;
    Frames[3].keys[0] = 0x19; /* unpause; this frame ticks */
    assert(CoreStep() == STEP_SETTLED);
    assert(rd8(Paused) == 0 && rd32(TickCount) == 1 && VblRuns == 1);
}

/* The original's dump at frame N is taken at VblHandler N's entry, after the
   keyboard interrupt, so frame N's keys are in by the time the step that
   ends at frame N returns. VblHandler N still acts on them. */
static void test_key_in_before_frame_compare(void)
{
    reset();
    Frames[1].nkeys = 1;
    Frames[1].keys[0] = 0x19; /* P down */
    assert(CoreStep() == STEP_SETTLED);
    assert(Frame == 1 && rd16(LastKeyCode) == 0x19 && rd8(KeyMatrix + 3) & 0x02);
    assert(!rd8(Paused));
    assert(CoreStep() == STEP_SETTLED);
    assert(rd8(Paused) == 0xFF && rd16(LastKeyCode) == 0);
}

static int MainRuns, MainRunsSeenByVbl[8];

static void TaskLoad(void)
{
    assert(DiskIo(0, 0, 0x8000, 0) == 0x1E); /* DiskMotorOff's call */
    for (;;)
        Yield();
}

static void TaskMainCount(void)
{
    for (;;) {
        MainRuns++;
        Yield();
    }
}

static void TaskVblWatch(void)
{
    for (;;) {
        MainRunsSeenByVbl[VblRuns++] = MainRuns;
        Yield();
    }
}

static uint32_t Waited[8];
static int NWaited;
static void waited(void) { Waited[NWaited++] = Frame; }

static void test_disk_io_runs_logged_vbls(void)
{
    reset();
    Loads[0] = (InputLoad){.frame = 0, .vbls = 3};
    Log.nloads = 1;
    SpawnTaskMain(0, 0x116, TaskLoad);
    SpawnTaskMain(1, 0x116, TaskMainCount);
    SpawnTaskVbl(0, 0x116, TaskVblWatch);
    VblRuns = MainRuns = 0;
    NWaited = 0;
    WaitedFrameHook = waited;
    assert(CoreStep() == STEP_SETTLED);
    WaitedFrameHook = NULL;
    assert(Frame == 4 && rd32(TickCount) == 4 && VblRuns == 4);
    /* each frame the load waited through, after its VBL: the player shows it */
    assert(NWaited == 3 && Waited[0] == 2 && Waited[2] == 4);
    /* the main list waited: TaskMainCount hadn't run yet in frames 1..3 */
    assert(MainRunsSeenByVbl[1] == 0 && MainRunsSeenByVbl[3] == 0);
    assert(MainRuns >= 2);
    assert(rd16(IntsOffNest) == 0);
    assert(Src.next_load == 1);
}

/* Entered in frame 0 for a load logged in frame 2: two frames of the
   original's CPU time first, then 3 VBLs of load and 4 busy ones. */
static void test_disk_io_waits_for_the_logged_frame_and_busy(void)
{
    reset();
    Loads[0] = (InputLoad){.frame = 2, .vbls = 3, .busy = 4};
    Log.nloads = 1;
    SpawnTaskMain(0, 0x116, TaskLoad);
    assert(CoreStep() == STEP_SETTLED);
    assert(Frame == 1 + 2 + 3 + 4 && rd32(TickCount) == Frame);
}

static void TaskLoadPack(void)
{
    DiskIo(0x37, 0x16, 0, 0x40000);
    for (;;)
        Yield();
}

static void test_disk_io_stops_on_another_load(void)
{
    reset();
    Loads[0] = (InputLoad){.frame = 0, .vbls = 3, .sector = 0x37, .count = 0x15};
    Log.nloads = 1;
    SpawnTaskMain(0, 0x116, TaskLoadPack);
    assert(CoreStep() == STEP_STOPPED);
    assert(strstr(CoreStopReason(), "reads sector $37 count $16"));
    assert(strstr(CoreStopReason(), "read sector $37 count $15"));
    assert(Src.next_load == 0);
    memcpy(Dump, ram, RAM_SIZE);
    CoreSeedRam(Dump); /* drops the stop */
}

static void TaskSync(void)
{
    SyncPoint(0xD302);
    for (;;)
        Yield();
}

/* Reached in frame 0, logged in frame 3: the original's CPU time, 3 VBLs
   with the main list waiting. */
static void test_sync_point_waits_for_the_logged_frame(void)
{
    reset();
    Syncs[0] = (InputSync){3, 0xD302};
    Log.nsyncs = 1;
    SpawnTaskMain(0, 0x116, TaskSync);
    SpawnTaskMain(1, 0x116, TaskMainCount);
    SpawnTaskVbl(0, 0x116, TaskVblWatch);
    VblRuns = MainRuns = 0;
    assert(CoreStep() == STEP_SETTLED);
    assert(Frame == 1 + 3 && rd32(TickCount) == Frame);
    assert(MainRunsSeenByVbl[1] == 0 && MainRunsSeenByVbl[3] == 0);
    assert(Src.next_sync == 1);

    reset(); /* the log's next sync is another point's */
    Syncs[0] = (InputSync){3, 0x4684};
    Log.nsyncs = 1;
    SpawnTaskMain(0, 0x116, TaskSync);
    assert(CoreStep() == STEP_STOPPED);
    assert(strstr(CoreStopReason(), "sync at $D302"));

    reset();
    memcpy(Dump, ram, RAM_SIZE);
    CoreSeedRam(Dump); /* drops the stop */
    CoreAttachInput(NULL); /* live play: no wait */
    SpawnTaskMain(0, 0x116, TaskSync);
    assert(CoreStep() == STEP_SETTLED && Frame == 1);
}

/* The original takes the pending VBL at the rte: no main-list passes in an
   overrun frame (master9's $4AD7), the step's result kept. */
static void test_overrun_sets_frame_skip(void)
{
    reset();
    wr8(InGame, 0xFF);
    HudRuns = 0;
    SpawnTaskMain(0, 0x116, TaskHudLike);
    Frames[0].ovr = 1;
    assert(CoreStep() == STEP_SETTLED); /* the result before any step */
    assert(rd8(FrameSkip) == 0xFF && MainPasses == 0 && HudRuns == 0);
    assert(CoreStep() == STEP_CAPPED && HudRuns > 0);
    assert(rd8(FrameSkip) == 0);
    Frames[2].ovr = 1;
    int runs = HudRuns;
    assert(CoreStep() == STEP_CAPPED && MainPasses == 0 && HudRuns == runs);
    Frames[3].ovr = 1;
    wr8(InGame, 0); /* not in game: the bit is ignored */
    CoreStep();
    assert(rd8(FrameSkip) == 0 && MainPasses > 0);
}

static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    rewind(f);
    uint8_t *buf = malloc(*len);
    size_t got = buf ? fread(buf, 1, *len, f) : 0;
    assert(got == *len);
    fclose(f);
    return buf;
}

static int WriteCalls;
static uint16_t WriteSector, WriteCount;
static uint32_t WriteSrc;
static void write_seen(uint16_t sector, uint16_t count, uint32_t src)
{
    WriteCalls++, WriteSector = sector, WriteCount = count, WriteSrc = src;
}

static void test_fixture_disk(const char *path)
{
    size_t len;
    uint8_t *adf = read_file(path, &len);
    if (!adf) {
        printf("skip: no ADF at %s\n", path);
        return;
    }
    char err[REFLOG_ERR_LEN];
    uint8_t *bad = malloc(len);
    memcpy(bad, adf, len);
    bad[0x70800 + 0x1000] ^= 0x01; /* inside a runtime pack's packed data */
    assert(CoreLoadAdf(bad, len, err) == -1);
    printf("flipped pack byte: %s\n", err);
    memcpy(bad, adf, len);
    /* the cracktro's hunk file, where other cracks differ: CSL's packed
       stream starts at +$10C and runs $1E68 + 12 bytes, ending before +$2000 */
    memset(bad + DISK_CRACKTRO_OFFSET, 0, 0x2000);
    assert(CoreLoadAdf(bad, len, err) == 0);

    int rc = CoreLoadAdf(adf, len, err);
    if (rc)
        fprintf(stderr, "%s\n", err);
    assert(rc == 0);

    reset();
    CoreSeedRam(NULL);
    assert(rd32(0x60) == 0xAE3B9CE3u && rd32(0x3A6A) == 0xAE3B9CE3u && rd32(SavedVec60) == 0xAE3B9CE3u);

    CoreAttachInput(NULL);
    wr16(DiskHeadPos, 0xFFFF);
    assert(DiskIo(0x6DF, 1, 0, 0x30000) == 0);
    assert(memcmp(ram + 0x30000, adf + 0xDBE00, 512) == 0);
    assert(rd16(DiskHeadPos) == 0x6DF / 11);
    assert(Frame == 10 + 0x6DF / 11 / 2); /* nominal: one track read, seek from track 0 */

    memset(ram + 0x30000, 0, 512);
    assert(DiskIo(0x6DF, 1, 1, 0x30000) == 0); /* a write, no hook: no-op, success */
    for (int i = 0; i < 512; i++)
        assert(ram[0x30000 + i] == 0);

    DiskWriteHook = write_seen;
    WriteCalls = 0;
    assert(DiskIo(0x6DF, 1, 0x8001, 0x30000) == 0); /* the hook gets the write */
    assert(WriteCalls == 1 && WriteSector == 0x6DF && WriteCount == 1 && WriteSrc == 0x30000);
    for (int i = 0; i < 512; i++)
        assert(ram[0x30000 + i] == 0);
    assert(DiskIo(0x6DF, 1, 0x8000, 0x30000) == 0); /* a read doesn't call it */
    assert(DiskIo(0x6E0, 1, 0x8001, 0x30000) == 0x1E); /* nor a bad write */
    assert(WriteCalls == 1);
    DiskWriteHook = NULL;
    free(bad);
    free(adf);
}

static void TaskUntranslated(void)
{
    Untranslated("BankFreeAll", 0xB43E);
}

static void test_untranslated_stops(void)
{
    reset();
    SpawnTaskMain(0, 0x116, TaskUntranslated);
    assert(CoreStep() == STEP_STOPPED);
    assert(strcmp(CoreStopReason(), "untranslated: BankFreeAll at $B43E") == 0);
    assert(CoreStep() == STEP_STOPPED);
}

/* A dump with one VBL task parked in WaitTicks until tick 3, called from
   $4A80: the stack holds WaitTicks's return into itself, the target tick,
   then the caller's return. */
static void test_dump_task_resumes_in_wait_ticks(void)
{
    reset();
    uint32_t blk = SpawnTaskVbl(0, 0x116, TaskVblCount), sp = blk + 0x112 - 12;
    wr32(sp, 0x5164);
    wr32(sp + 4, 3);
    wr32(sp + 8, 0x4A80);
    wr32(blk + TASK_SP, sp);
    memcpy(Dump, ram, RAM_SIZE);

    CoreSeedRam(Dump);
    assert(!CoreStopReason()); /* the stop from before is dropped with the old tasks */
    VblRuns = 0;
    assert(CoreStep() == STEP_SETTLED);
    assert(CoreStep() == STEP_SETTLED);
    assert(CoreStep() == STEP_STOPPED); /* tick 3: the wait returns to $4A80 */
    assert(strcmp(CoreStopReason(), "untranslated: resume point at $4A80") == 0);
    assert(VblRuns == 0); /* TaskVblCount's coroutine went with the reseed */
}

int main(int argc, char **argv)
{
    test_empty_lists_settle();
    test_restless_task_hits_cap();
    test_hud_without_a_target_runs_to_the_cap();
    test_step_ends_at_the_hud_target();
    test_step_at_a_split_draw();
    test_step_after_a_split_laps_by_the_hud();
    test_first_step_from_a_settled_seed();
    test_step_across_a_load_takes_the_first_hud_match();
    test_pause_freezes_tick();
    test_key_in_before_frame_compare();
    test_disk_io_runs_logged_vbls();
    test_disk_io_waits_for_the_logged_frame_and_busy();
    test_disk_io_stops_on_another_load();
    test_sync_point_waits_for_the_logged_frame();
    test_overrun_sets_frame_skip();
    test_fixture_disk(argc > 1 ? argv[1] : "rom/Rodland (1991)(Sales Curve)[cr CSL].adf");
    test_untranslated_stops(); /* a stop is final until a reseed */
    test_dump_task_resumes_in_wait_ticks();
    puts("ok");
    return 0;
}
