#undef NDEBUG /* the checks must run in every build type */
#include "parity.h"

#include <assert.h>
#include <string.h>

/* Synthetic only: zeroed RAM with planted values. List heads and task
   block layout as in ram.h. */
#define TaskListMain 0x20548u
#define TaskListVbl 0x2065Eu
#define TaskList3 0x20774u
#define BLOCK0 0x25368u
#define BLOCK1 0x25480u

static uint8_t port[CHIP_LEN], mask[CHIP_LEN];

static void wr32(uint8_t *m, uint32_t a, uint32_t v)
{
    m[a] = (uint8_t)(v >> 24), m[a + 1] = (uint8_t)(v >> 16), m[a + 2] = (uint8_t)(v >> 8), m[a + 3] = (uint8_t)v;
}

/* Empty lists, then blk linked into head on its own. */
static void lists(uint8_t *m, uint32_t head, uint32_t blk)
{
    static const uint32_t heads[3] = {TaskListMain, TaskListVbl, TaskList3};
    for (int i = 0; i < 3; i++)
        wr32(m, heads[i], heads[i]), wr32(m, heads[i] + 4, heads[i]);
    wr32(m, head, blk), wr32(m, head + 4, blk);
    wr32(m, blk, head), wr32(m, blk + 4, head);
}

static void test_live_block_stack_is_masked(void)
{
    memset(port, 0, sizeof port);
    lists(port, TaskListVbl, BLOCK0);
    parity_mask(port, 0, 0, mask);
    assert(!mask[BLOCK0 + 0xD] && mask[BLOCK0 + 0xE] && mask[BLOCK0 + 0x111] && !mask[BLOCK0 + 0x112]);
    assert(mask[TaskListMain + 0xE] && !mask[TaskListMain + 0x112]); /* a head saves sp too */
    assert(!mask[BLOCK1 + 0xE]);                                       /* never linked */

    wr32(port, BLOCK0, 0); /* a broken list ends at a null link */
    parity_mask(port, 0, 0, mask);
    assert(mask[BLOCK0 + 0xE] && !mask[0xE]);
}

static void test_supervisor_stack_and_track_buffer_are_masked(void)
{
    memset(port, 0, sizeof port);
    lists(port, TaskListMain, BLOCK0);
    parity_mask(port, 0x70000, 0x3300, mask);
    /* $3632(a6) is $22ABA; the lowest sp measured in master1 is $22A90 */
    assert(!mask[0x229BC] && !mask[0x22A8F] && mask[0x22A90] && mask[0x22AB9] && !mask[0x22ABA]);
    assert(!mask[0x6FFFF] && mask[0x70000] && mask[0x732FF] && !mask[0x73300]);
}

/* A freed track buffer's bytes stay masked until the port writes them. */
static void test_freed_track_buffer_residue_is_masked(void)
{
    static Residue r;
    memset(&r, 0, sizeof r);
    memset(port, 0, sizeof port);
    lists(port, TaskListMain, BLOCK0);
    port[0x70010] = 0x5A;
    residue_take(&r, port, 0x70000, 0x3300);
    port[0x70001] = 0x12; /* the new owner writes this one */
    parity_mask(port, 0, 0, mask);
    residue_mask(&r, port, mask);
    assert(!mask[0x6FFFF] && mask[0x70000] && !mask[0x70001] && mask[0x70010] && mask[0x732FF] && !mask[0x73300]);
}

/* A copy of residue the port still holds is residue too (ObjectAlloc's
   spawner fields past a short block, master8's fireworks at $7C07); a byte
   the port has written since, or that never was residue, isn't. */
static void test_copied_residue_is_masked(void)
{
    static Residue r;
    memset(&r, 0, sizeof r);
    memset(port, 0, sizeof port);
    lists(port, TaskListMain, BLOCK0);
    port[0x40000] = 0x6F, port[0x40001] = 0xD8, port[0x40002] = 0x9A;
    residue_take(&r, port, 0x40000, 2);
    port[0x40001] = 0x11; /* written since */
    for (int i = 0; i < 3; i++)
        port[0x41000 + i] = port[0x40000 + i];
    residue_copy(&r, port, 0x41000, 0x40000, 3);
    parity_mask(port, 0, 0, mask);
    residue_mask(&r, port, mask);
    assert(mask[0x41000] && !mask[0x41001] && !mask[0x41002] && !mask[0x41003]);
}

static void test_vbl_register_save_is_masked(void)
{
    memset(port, 0, sizeof port);
    lists(port, TaskListMain, BLOCK0);
    parity_mask(port, 0, 0, mask);
    assert(!mask[0x208DF] && mask[0x208E0] && mask[0x20917] && !mask[0x20918]);
    /* VEC_L2_PORTS_CIAA, the keyboard handshake's (master13's $1966) */
    assert(!mask[0x67] && mask[0x68] && mask[0x6B] && !mask[0x6C]);
}

/* ADR 0008: whichever HUD draw ran last */
static void test_text_scratch_is_masked(void)
{
    memset(port, 0, sizeof port);
    lists(port, TaskListMain, BLOCK0);
    parity_mask(port, 0, 0, mask);
    assert(!mask[0x20D43] && mask[0x20D44] && mask[0x20D4F] && !mask[0x20D50]);
    assert(!mask[0x22995] && mask[0x22996] && mask[0x229A1] && !mask[0x229A2]); /* DemoMode */
}

/* ADR 0016: ScreenBlit's clear logged in the frame before (master15's
   $BBE4 at $8EAB, dump $8EAC): the real blitter's unreached tail of the
   rectangle is masked, the part it reached still compared; in any other
   frame, nothing. */
static void test_screen_blit_tail_is_masked(void)
{
    static uint8_t ref[CHIP_LEN];
    const uint32_t screen = 0x3417A, end = screen + SCREEN_BLIT_LEN;
    InputSync syncs[] = {{0x8EAB, 0x44EA}, {0x8EAB, SYNC_SCREEN_BLIT}};
    InputLog log = {0};
    log.syncs = syncs, log.nsyncs = 2;
    memset(port, 0, sizeof port);
    wr32(port, 0x1FD24, screen); /* Screen */
    memset(ref, 0, sizeof ref);
    memset(ref + end - 0x1C60, 0xFF, 0x1C60); /* not cleared yet */
    ref[screen - 1] = 0xFF;                    /* outside the rectangle */

    memset(mask, 0, sizeof mask);
    blit_tail_mask(&log, 0x8EAC, port, ref, mask);
    assert(!mask[screen - 1] && !mask[screen] && !mask[end - 0x1C61]);
    assert(mask[end - 0x1C60] && mask[end - 1] && !mask[end]);

    memset(mask, 0, sizeof mask);
    blit_tail_mask(&log, 0x8EAD, port, ref, mask); /* a frame later: the blit's done */
    blit_tail_mask(&log, 0x8EAB, port, ref, mask);
    blit_tail_mask(NULL, 0x8EAC, port, ref, mask);
    for (uint32_t a = screen; a < end; a++)
        assert(!mask[a]);
}

static FILE *text(const char *s)
{
    FILE *f = tmpfile();
    assert(f);
    fputs(s, f);
    rewind(f);
    return f;
}

/* Everything written to f, which is then closed. */
static const char *slurp(FILE *f)
{
    static char buf[4096];
    rewind(f);
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = '\0';
    fclose(f);
    return buf;
}

static void expect_text(const char *got, const char *want)
{
    if (!strstr(got, want)) {
        fprintf(stderr, "report:\n%s\ndoesn't contain \"%s\"\n", got, want);
        assert(0);
    }
}

static Symbols syms;

static void load_symbols(void)
{
    /* unsorted, like the real file */
    FILE *f = text("# address name kind\n"
                   "00020C78 Player2 data\n"
                   "00020C28 Player1 data\n"
                   "0001F488 Vars data\n");
    char err[REFLOG_ERR_LEN];
    assert(symbols_load(&syms, f, err) == 0);
    fclose(f);
}

static void test_adjacent_differences_merge_into_named_run(void)
{
    static uint8_t want[CHIP_LEN];
    memset(port, 0, sizeof port);
    memset(want, 0, sizeof want);
    memset(mask, 0, sizeof mask);
    port[0x20C2C] = 0x01, port[0x20C2D] = 0x02; /* Player1+4, +5 */
    want[0x20C78] = 0x7F;                       /* Player2 */
    port[0x100] = 0xAA;                         /* below every symbol */
    FILE *out = tmpfile();
    assert(parity_diff(out, &syms, port, want, 0, CHIP_LEN, mask) == 4);
    const char *r = slurp(out);
    expect_text(r, "Player1+$4: expected 00 00, actual 01 02\n");
    expect_text(r, "Player2: expected 7F, actual 00\n");
    expect_text(r, "$100: expected 00, actual AA\n");

    /* only the slice given is compared, and masked bytes never are */
    mask[0x20C78] = 1;
    out = tmpfile();
    assert(parity_diff(out, &syms, port + 0x20C28, want + 0x20C28, 0x20C28, 0x100, mask) == 2);
    r = slurp(out);
    expect_text(r, "Player1+$4");
    assert(!strstr(r, "Player2") && !strstr(r, "$100"));
}

/* A zeroed reference run of n frames: settled where settled[i] is '1',
   with a tier 2 dump at each frame where chip[i] is '1'. */
static void make_trace(const char *dir, uint32_t n, const char *settled, const char *chip)
{
    static uint8_t zero[CHIP_LEN];
    char path[600];
    snprintf(path, sizeof path, "%s/trace.txt", dir);
    FILE *txt = fopen(path, "w");
    snprintf(path, sizeof path, "%s/vars.bin", dir);
    FILE *vars = fopen(path, "wb");
    assert(txt && vars);
    for (uint32_t i = 0; i < n; i++) {
        int s = i < strlen(settled) && settled[i] == '1';
        assert(trace_write_frame(txt, i, s ? 0x5124 : 0xAED6, s) == 0);
        assert(fwrite(zero, 1, TIER1_LEN, vars) == TIER1_LEN);
        trace_chip_path(dir, i, path, sizeof path);
        remove(path);
        if (i < strlen(chip) && chip[i] == '1') {
            FILE *f = fopen(path, "wb");
            assert(f && fwrite(zero, 1, CHIP_LEN, f) == CHIP_LEN);
            fclose(f);
        }
    }
    fclose(txt);
    fclose(vars);
}

static Trace trace;

static Parity start(const char *dir, FILE *out)
{
    char err[REFLOG_ERR_LEN];
    if (trace_open(&trace, dir, err)) {
        fprintf(stderr, "%s\n", err);
        assert(0);
    }
    Parity p;
    memset(&p, 0, sizeof p);
    p.trace = &trace, p.syms = &syms, p.out = out;
    return p;
}

static void test_unsettled_frames_are_counted_not_compared(const char *dir)
{
    make_trace(dir, 4, "1011", "1");
    FILE *out = tmpfile();
    Parity p = start(dir, out);
    memset(port, 0, sizeof port);
    port[0x22AA0] = 1; /* supervisor stack: masked in both tiers */
    assert(parity_frame(&p, port, 0) == PARITY_OK);
    port[0x20C28] = 1; /* frame 1 is unsettled */
    assert(parity_frame(&p, port, 1) == PARITY_OK);
    port[0x20C28] = 0;
    port[0x40000] = 1; /* heap: outside tier 1 */
    assert(parity_frame(&p, port, 2) == PARITY_OK);
    assert(parity_frame(&p, port, 3) == PARITY_OK);
    assert(parity_finish(&p, PARITY_OK) == 0);
    trace_close(&trace);
    const char *r = slurp(out);
    expect_text(r, "coverage: 3/4 frames compared, longest unsettled gap 1\n");
    assert(!strstr(r, "warning"));
}

static void test_difference_stops_with_report(const char *dir)
{
    make_trace(dir, 3, "111", "11");
    FILE *out = tmpfile();
    Parity p = start(dir, out);
    memset(port, 0, sizeof port);
    assert(parity_frame(&p, port, 0) == PARITY_OK);
    port[0x40000] = 9; /* heap, tier 2 */
    assert(parity_frame(&p, port, 1) == PARITY_DIFF);
    assert(parity_finish(&p, PARITY_DIFF) == 1);
    trace_close(&trace);
    const char *r = slurp(out);
    expect_text(r, "frame 1, tier 2, last good tier 2 frame 0\n");
    expect_text(r, "Player2+$1F388: expected 00, actual 09\n");
    expect_text(r, "coverage: 1/3 frames compared, longest unsettled gap 0\n");

    out = tmpfile();
    p = start(dir, out);
    memset(port, 0, sizeof port);
    port[0x20C29] = 5;
    assert(parity_frame(&p, port, 2) == PARITY_DIFF); /* tier 1, no good tier 2 yet */
    trace_close(&trace);
    r = slurp(out);
    expect_text(r, "frame 2, tier 1, last good tier 2 frame none\n");
    expect_text(r, "Player1+$1: expected 00, actual 05\n");
}

/* master10's $37F2: a new enemy read its E_BLOCKED from an ended task's
   stack, the original's $38 where the port held 0. */
static void test_held_residue_takes_the_reference_bytes(const char *dir)
{
    static Residue res;
    make_trace(dir, 2, "11", "11");
    FILE *out = tmpfile();
    Parity p = start(dir, out);
    p.residue = &res;
    memset(port, 0, sizeof port);
    memset(&res, 0, sizeof res);
    port[0x40000] = 0x38;
    residue_take(&res, port, 0x40000, 1);
    port[0x22AA0] = 5; /* another rule masks it too (the supervisor stack): the port's own, as a live TASK_SP */
    residue_take(&res, port, 0x22AA0, 1);
    assert(parity_frame(&p, port, 0) == PARITY_OK);
    assert(port[0x40000] == 0); /* the reference's */
    assert(port[0x22AA0] == 5);
    port[0x40000] = 0x38; /* no longer residue: compared */
    assert(parity_frame(&p, port, 1) == PARITY_DIFF);
    trace_close(&trace);
}

static void test_long_unsettled_gap_warns(const char *dir)
{
    make_trace(dir, 502, "1", "");
    FILE *out = tmpfile();
    Parity p = start(dir, out);
    memset(port, 0, sizeof port);
    for (uint32_t i = 0; i < 502; i++)
        assert(parity_frame(&p, port, i) == PARITY_OK);
    assert(parity_finish(&p, PARITY_OK) == 0);
    trace_close(&trace);
    const char *r = slurp(out);
    expect_text(r, "coverage: 1/502 frames compared, longest unsettled gap 501\n");
    expect_text(r, "warning: an unsettled gap ran above 500 frames\n");
}

static void test_frame_past_trace_is_harness_error(const char *dir)
{
    make_trace(dir, 1, "1", "");
    FILE *out = tmpfile();
    Parity p = start(dir, out);
    memset(port, 0, sizeof port);
    assert(parity_frame(&p, port, 0) == PARITY_OK);
    assert(parity_frame(&p, port, 1) == PARITY_ERROR);
    assert(parity_finish(&p, PARITY_ERROR) == 2);
    trace_close(&trace);
    expect_text(slurp(out), "frame 1 is past the trace's 1 frames\n");
}

/* argv[1]: an empty directory for the synthetic trace */
int main(int argc, char **argv)
{
    load_symbols();
    assert(argc == 2);
    test_live_block_stack_is_masked();
    test_supervisor_stack_and_track_buffer_are_masked();
    test_freed_track_buffer_residue_is_masked();
    test_copied_residue_is_masked();
    test_vbl_register_save_is_masked();
    test_text_scratch_is_masked();
    test_screen_blit_tail_is_masked();
    test_adjacent_differences_merge_into_named_run();
    test_unsettled_frames_are_counted_not_compared(argv[1]);
    test_difference_stops_with_report(argv[1]);
    test_held_residue_takes_the_reference_bytes(argv[1]);
    test_long_unsettled_gap_warns(argv[1]);
    test_frame_past_trace_is_harness_error(argv[1]);
    symbols_free(&syms);
    return 0;
}
