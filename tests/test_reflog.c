#undef NDEBUG /* the checks must run in every build type */
#include "reflog.h"
#include "sha256.h"

#include <assert.h>
#include <string.h>

static FILE *text(const char *s)
{
    FILE *f = tmpfile();
    assert(f);
    fputs(s, f);
    rewind(f);
    return f;
}

static int read_text(const char *s, InputLog *log, char *err)
{
    FILE *f = text(s);
    int r = inputlog_read(f, log, err);
    fclose(f);
    return r;
}

#define HEADER "ADF " \
               "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\n" \
               "FSUAE 3.2.35\nREC rodland.rec\n"

static void test_log_round_trip(void)
{
    const char *src = HEADER
        "F 0 00 00 0\n"
        "F 1 01 80 1 45 C5\n"
        "L 1 1C\n"
        "F 2 00 08 0\n"
        "L 2 3 5\n"
        "L 2 4\n";
    InputLog log;
    char err[REFLOG_ERR_LEN];
    assert(read_text(src, &log, err) == 0);
    assert(log.nframes == 3 && log.nloads == 3);
    assert(strcmp(log.fsuae, "3.2.35") == 0 && strcmp(log.rec, "rodland.rec") == 0);
    assert(log.frames[1].joy1 == 0x01 && log.frames[1].joy0 == 0x80 && log.frames[1].ovr == 1);
    assert(log.frames[1].nkeys == 2 && log.frames[1].keys[0] == 0x45 && log.frames[1].keys[1] == 0xC5);
    assert(log.loads[0].frame == 1 && log.loads[0].vbls == 0x1C && log.loads[0].busy == 0);
    assert(log.loads[1].vbls == 3 && log.loads[1].busy == 5);

    FILE *f = tmpfile();
    assert(inputlog_write(f, &log) == 0);
    rewind(f);
    InputLog back;
    assert(inputlog_read(f, &back, err) == 0);
    fclose(f);
    assert(back.nframes == log.nframes && back.nloads == log.nloads);
    assert(strcmp(back.adf_sha256, log.adf_sha256) == 0);
    assert(strcmp(back.fsuae, log.fsuae) == 0 && strcmp(back.rec, log.rec) == 0);
    assert(memcmp(back.frames, log.frames, log.nframes * sizeof *log.frames) == 0);
    assert(memcmp(back.loads, log.loads, log.nloads * sizeof *log.loads) == 0);
    inputlog_free(&back);

    InputSource in = {.log = &log};
    assert(input_frame(&in, 2)->joy0 == 0x08);
    assert(input_frame(&in, 3) == NULL);
    assert(input_load_vbls(&in, 1, 0, 1) == 0x1C);
    assert(input_load_vbls(&in, 1, 0, 1) == 1 + 3 + 5); /* entered a frame early: waits for frame 2 */
    assert(input_load_vbls(&in, 3, 0, 1) == -1);        /* next load is frame 2's: too late */
    inputlog_free(&log);
}

static void test_sync_lines(void)
{
    const char *src = HEADER
        "F 0 00 00 0\n"
        "S 0 D302\n"
        "F 1 00 00 0\n"
        "F 2 00 00 0\n"
        "L 2 3\n"
        "S 2 4684\n"
        "S 2 D302\n";
    InputLog log;
    char err[REFLOG_ERR_LEN];
    assert(read_text(src, &log, err) == 0);
    assert(log.nsyncs == 3 && log.nloads == 1);
    assert(log.syncs[1].frame == 2 && log.syncs[1].addr == 0x4684);

    FILE *f = tmpfile();
    assert(inputlog_write(f, &log) == 0);
    rewind(f);
    char back[512];
    size_t n = fread(back, 1, sizeof back - 1, f);
    back[n] = '\0';
    fclose(f);
    assert(strcmp(back, src) == 0);

    InputSource in = {.log = &log};
    assert(input_sync_vbls(&in, 0, 0xD302) == 0);  /* arrived in the logged frame */
    assert(input_sync_vbls(&in, 0, 0xD302) == -1); /* the next sync is $4684's */
    assert(input_sync_vbls(&in, 1, 0x4684) == 1);  /* a frame early: runs frame 1's VBL */
    assert(input_sync_vbls(&in, 3, 0xD302) == -1); /* frame 2's sync reached in 3: too late */
    assert(input_sync_vbls(&in, 2, 0xD302) == 0);
    /* none left: the original got there after the log's last frame (master15's
       $BC46 after $8EE4's load), so it waits the log out */
    assert(input_sync_vbls(&in, 2, 0xD302) == 1);
    assert(input_sync_vbls(&in, 3, 0xD302) == 0);
    inputlog_free(&log);

    /* an old log: no syncs, no waits */
    assert(read_text(HEADER "F 0 00 00 0\n", &log, err) == 0);
    in = (InputSource){.log = &log};
    assert(input_sync_vbls(&in, 0, 0xD302) == 0);
    inputlog_free(&log);
}

/* TaskImageSum's point ($52E2): the main list doesn't wait there, so its
   lines are skipped by the in-order cursor and met by their own: reached
   from the logged frame on, once each, and never past the last. */
static void test_background_sync(void)
{
    const char *src = HEADER
        "F 0 00 00 0\n"
        "S 0 BC68\n"
        "F 1 00 00 0\n"
        "S 1 52E2\n"
        "S 1 BC68\n"
        "F 2 00 00 0\n"
        "F 3 00 00 0\n"
        "S 3 52E2\n";
    InputLog log;
    char err[REFLOG_ERR_LEN];
    assert(read_text(src, &log, err) == 0);
    InputSource in = {.log = &log};
    assert(input_sync_vbls(&in, 0, 0xBC68) == 0);
    assert(input_sync_vbls(&in, 1, 0xBC68) == 0); /* past frame 1's $52E2 */
    assert(!input_sync_reached(&in, 0, SYNC_BACKGROUND));
    assert(input_sync_reached(&in, 2, SYNC_BACKGROUND)); /* frame 1's, met late */
    assert(!input_sync_reached(&in, 2, SYNC_BACKGROUND));
    assert(input_sync_reached(&in, 3, SYNC_BACKGROUND));
    assert(!input_sync_reached(&in, 9, SYNC_BACKGROUND)); /* none left: never */
    input_seek(&in, 2);
    assert(input_sync_reached(&in, 3, SYNC_BACKGROUND) && !input_sync_reached(&in, 3, SYNC_BACKGROUND));
    inputlog_free(&log);
}

/* A run started from frame 2's dump: what the main list did before it is in
   the dump, so only the loads and syncs from frame 2 on are left to meet. */
static void test_seek_skips_earlier_loads_and_syncs(void)
{
    const char *src = HEADER
        "F 0 00 00 0\n"
        "S 0 BC68\n"
        "L 0 1\n"
        "F 1 00 00 0\n"
        "S 1 BC68\n"
        "F 2 00 00 0\n"
        "S 2 BC68\n"
        "L 2 3\n";
    InputLog log;
    char err[REFLOG_ERR_LEN];
    assert(read_text(src, &log, err) == 0);
    InputSource in = {.log = &log};
    input_seek(&in, 2);
    assert(in.next_sync == 2 && in.next_load == 1);
    assert(input_sync_vbls(&in, 2, 0xBC68) == 0);
    assert(input_load_vbls(&in, 2, 0, 1) == 3);
    input_seek(&in, 0);
    assert(in.next_sync == 0 && in.next_load == 0);
    inputlog_free(&log);
}

static void test_load_sector_and_count(void)
{
    const char *src = HEADER
        "F 0 00 00 0\n"
        "L 0 2B 0 37 16\n"
        "F 1 00 00 0\n"
        "L 1 22 5 4D1 B\n"
        "L 1 3\n"; /* an old line: no sector or count, not checked */
    InputLog log;
    char err[REFLOG_ERR_LEN];
    assert(read_text(src, &log, err) == 0);
    assert(log.nloads == 3);
    assert(log.loads[0].busy == 0 && log.loads[0].sector == 0x37 && log.loads[0].count == 0x16);
    assert(log.loads[1].busy == 5 && log.loads[1].sector == 0x4D1 && log.loads[1].count == 0xB);
    assert(log.loads[2].count == 0);

    FILE *f = tmpfile();
    assert(inputlog_write(f, &log) == 0);
    rewind(f);
    char back[512];
    size_t n = fread(back, 1, sizeof back - 1, f);
    back[n] = '\0';
    fclose(f);
    assert(strcmp(back, src) == 0); /* busy kept even when 0, so the fields stay in place */

    InputSource in = {.log = &log};
    assert(input_load_vbls(&in, 0, 0x37, 0x15) == -2); /* count differs: not consumed */
    assert(input_load_vbls(&in, 0, 0x38, 0x16) == -2); /* sector differs */
    assert(in.next_load == 0);
    assert(input_load_vbls(&in, 0, 0x37, 0x16) == 0x2B);
    assert(input_load_vbls(&in, 1, 0x4D1, 0xB) == 0x22 + 5);
    assert(input_load_vbls(&in, 1, 0x123, 0x4) == 3); /* unchecked: any sector and count */
    inputlog_free(&log);
}

static void expect_error(const char *src, const char *want)
{
    InputLog log;
    char err[REFLOG_ERR_LEN] = "";
    assert(read_text(src, &log, err) == -1);
    assert(log.frames == NULL && log.nframes == 0);
    if (!strstr(err, want)) {
        fprintf(stderr, "error \"%s\" doesn't contain \"%s\"\n", err, want);
        assert(0);
    }
}

static void test_malformed_lines_name_the_line(void)
{
    expect_error(HEADER "F 0 00 00 2\n", "line 4:");    /* ovr isn't a bit */
    expect_error(HEADER "F 0 100 00 0\n", "line 4:");   /* joy1 over a byte */
    expect_error(HEADER "F 0 00 00\n", "line 4:");      /* missing ovr */
    expect_error(HEADER "F 0 00 00 0 4G\n", "line 4:"); /* bad key */
    expect_error(HEADER "F 0 00 00 0\nL 0\n", "line 5:");
    expect_error(HEADER "F 0 00 00 0\nL 0 3 4 5\n", "line 5:"); /* sector without count */
    expect_error(HEADER "F 0 00 00 0\nL 0 3 4 5 6 7\n", "line 5:"); /* one field too many */
    expect_error(HEADER "F 0 00 00 0\nL 0 3 4 10000 6\n", "line 5:"); /* sector over a word */
    expect_error(HEADER "F 0 00 00 0\nL 1 3\n", "line 5:"); /* load in a frame not yet logged */
    expect_error(HEADER "F 0 00 00 0\nX 1\n", "line 5:");
    expect_error(HEADER "F 0 00 00 0\nS 0\n", "line 5:");          /* no address */
    expect_error(HEADER "F 0 00 00 0\nS 1 D302\n", "line 5:");     /* frame not yet logged */
    expect_error(HEADER "F 0 00 00 0\nF 1 00 00 0\nS 1 D302\nS 0 D302\n", "line 7:"); /* out of order */
    expect_error("ADF 1234\n", "line 1:");
    expect_error(HEADER "REC other.rec\nF 0 00 00 0\n", "line 4:"); /* header given twice */
    expect_error("FSUAE 3.2.35\nREC a.rec\nF 0 00 00 0\n", "header");
}

static void test_frame_gap_fails(void)
{
    expect_error(HEADER "F 0 00 00 0\nF 1 00 00 0\nF 3 00 00 0\n", "line 6: frame 3, expected 2");
    expect_error(HEADER "F 1 00 00 0\n", "line 4:");
}

static void test_adf_hash_mismatch_is_reported(void)
{
    InputLog log;
    char err[REFLOG_ERR_LEN];
    assert(read_text(HEADER "F 0 00 00 0\n", &log, err) == 0);
    /* HEADER holds the SHA-256 of nothing */
    assert(inputlog_check_adf(&log, (const uint8_t *)"", 0, err) == 0);
    assert(inputlog_check_adf(&log, (const uint8_t *)"abc", 3, err) == -1);
    assert(strstr(err, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    inputlog_free(&log);
}

/* FIPS 180-2 vector; 56 bytes, so the padding spills into a second block */
static void test_sha256_two_block_padding(void)
{
    static const uint8_t want[32] = {
        0x24, 0x8d, 0x6a, 0x61, 0xd2, 0x06, 0x38, 0xb8, 0xe5, 0xc0, 0x26, 0x93, 0x0c, 0x3e, 0x60, 0x39,
        0xa3, 0x3c, 0xe4, 0x59, 0x64, 0xff, 0x21, 0x67, 0xf6, 0xec, 0xed, 0xd4, 0x19, 0xdb, 0x06, 0xc1};
    const char *msg = "abcd" "bcde" "cdef" "defg" "efgh" "fghi" "ghij"
                      "hijk" "ijkl" "jklm" "klmn" "lmno" "mnop" "nopq";
    uint8_t got[32];
    sha256((const uint8_t *)msg, strlen(msg), got);
    assert(memcmp(got, want, 32) == 0);
}

/* Three frames: 0 and 2 settled, a whole tier 2 dump at frame 2 and a
   truncated one at frame 1. Each tier 1
   slice is filled with its frame number plus one. */
static void make_trace_dir(const char *dir)
{
    char path[600];
    snprintf(path, sizeof path, "%s/trace.txt", dir);
    FILE *txt = fopen(path, "w");
    snprintf(path, sizeof path, "%s/vars.bin", dir);
    FILE *vars = fopen(path, "wb");
    assert(txt && vars);
    static const uint32_t pc[3] = {0x5124, 0xAED6, 0x440E};
    static uint8_t slice[TIER1_LEN];
    for (uint32_t i = 0; i < 3; i++) {
        assert(trace_write_frame(txt, i, pc[i], i != 1) == 0);
        memset(slice, (int)i + 1, sizeof slice);
        assert(fwrite(slice, 1, sizeof slice, vars) == sizeof slice);
    }
    fclose(txt);
    fclose(vars);
    trace_chip_path(dir, 2, path, sizeof path);
    FILE *chip = fopen(path, "wb");
    assert(chip && fseek(chip, CHIP_LEN - 1, SEEK_SET) == 0 && fputc(0, chip) == 0);
    fclose(chip);
    trace_chip_path(dir, 1, path, sizeof path);
    chip = fopen(path, "wb");
    assert(chip);
    fclose(chip);
}

static void test_reads_trace_dir(const char *dir)
{
    make_trace_dir(dir);

    Trace t;
    char err[REFLOG_ERR_LEN];
    assert(trace_open(&t, dir, err) == 0);
    assert(t.nframes == 3);
    assert(trace_settled(&t, 0) && !trace_settled(&t, 1) && trace_settled(&t, 2));
    assert(!trace_settled(&t, 3));

    static uint8_t got[TIER1_LEN];
    assert(trace_tier1(&t, 1, got) == 0);
    assert(got[0] == 2 && got[TIER1_LEN - 1] == 2);
    assert(trace_tier1(&t, 2, got) == 0);
    assert(got[0] == 3 && got[TIER1_LEN - 1] == 3);
    assert(trace_tier1(&t, 3, got) == -1);

    assert(!trace_has_chip(&t, 0) && !trace_has_chip(&t, 1) && trace_has_chip(&t, 2));

    /* the HUD bitmap only: frame 1's slice is all 2s */
    static uint8_t ram[TIER1_END];
    memset(ram + HUD_BITMAP, 2, HUD_BITMAP_LEN);
    assert(!trace_hud_differs(&t, 1, ram) && trace_hud_differs(&t, 2, ram));
    ram[HUD_BITMAP - 1] = ram[HUD_BITMAP + HUD_BITMAP_LEN] = 9;
    assert(!trace_hud_differs(&t, 1, ram));
    ram[HUD_BITMAP + HUD_BITMAP_LEN - 1] = 9;
    assert(trace_hud_differs(&t, 1, ram));
    assert(!trace_hud_differs(&t, 3, ram)); /* past the end: no reference, no lap */
    trace_close(&t);

    char path[600];
    snprintf(path, sizeof path, "%s/vars.bin", dir);
    FILE *vars = fopen(path, "ab"); /* one byte too many for three frames */
    fputc(0, vars);
    fclose(vars);
    assert(trace_open(&t, dir, err) == -1);
    assert(strstr(err, "vars.bin"));
}

static void test_settled_rule(void)
{
    FILE *sym = text("# address name kind\n"
                     "0000440C MainLoop data\n"
                     "00004412 TaskGameFlow code\n"
                     "0000510A RunTaskListMain code\n"
                     "00005112 RunTaskListVbl code\n"
                     "00005122 Yield code\n"
                     "0000512E TaskExit code\n");
    Settled s;
    char err[REFLOG_ERR_LEN];
    assert(settled_load(&s, sym, err) == 0);
    fclose(sym);
    assert(settled_pc(&s, 0x440C) && settled_pc(&s, 0x4410));
    assert(!settled_pc(&s, 0x4412) && !settled_pc(&s, 0x440A));
    assert(settled_pc(&s, 0x510A) && settled_pc(&s, 0x5118) && settled_pc(&s, 0x512C));
    assert(!settled_pc(&s, 0x512E) && !settled_pc(&s, 0xAED6));

    /* TaskHud's loop is only bsr Yield, bsr HudDraw*, bra: every PC in it is between steps */
    sym = text("0000440C MainLoop data\n00004412 TaskGameFlow code\n"
               "0000510A RunTaskListMain code\n00005122 Yield code\n0000512E TaskExit code\n"
               "0000AED0 TaskHud code\n0000AF04 HudDrawLevel code\n");
    assert(settled_load(&s, sym, err) == 0);
    fclose(sym);
    assert(settled_pc(&s, 0xAED0) && settled_pc(&s, 0xAED6) && settled_pc(&s, 0xAF02));
    assert(!settled_pc(&s, 0xAECE) && !settled_pc(&s, 0xAF04));

    sym = text("00005122 Yield code\n0000512E TaskExit code\n");
    assert(settled_load(&s, sym, err) == -1);
    assert(strstr(err, "MainLoop"));
    fclose(sym);
}

static void put32(uint8_t *m, uint32_t a, uint32_t v)
{
    m[a] = (uint8_t)(v >> 24), m[a + 1] = (uint8_t)(v >> 16), m[a + 2] = (uint8_t)(v >> 8), m[a + 3] = (uint8_t)v;
}

/* TaskHud's position: the bsr Yield at or before the pc. On a bsr HudDraw*
   the draw hasn't run, so it's the yield before; the bra back is after the
   last yield. */
static void test_hud_site(void)
{
    assert(hud_site(0xAED0) == 0xAED0 && hud_site(0xAED4) == 0xAED0);
    assert(hud_site(0xAED6) == 0xAED6 && hud_site(0xAEDA) == 0xAED6);
    assert(hud_site(0xAEDE) == 0xAEDE && hud_site(0xAEE2) == 0xAEDE);
    assert(hud_site(0xAEFE) == 0xAEFE && hud_site(0xAF02) == 0xAEFE);
    assert(hud_site(0xAECE) == 0 && hud_site(0xAF04) == 0 && hud_site(0x5122) == 0);

    /* a trace pc inside a draw: the yield before the draw's call; between
       a two-player draw's halves, that pc: a split site */
    static uint32_t pcs[] = {0xAEDE, 0xAFFE, 0xAF04, 0xAF90, 0xB19C, 0xB19E, 0x5122, 0xAF88, 0xB076};
    static uint8_t settled[] = {1, 0, 0, 0, 0, 0, 1, 0, 0};
    Trace t = {.pc = pcs, .settled = settled, .nframes = 9};
    assert(trace_hud_site(&t, 0) == 0xAEDE);
    assert(trace_hud_site(&t, 1) == 0xAFFE && hud_split(0xAFFE)); /* HudDrawLives, between its halves */
    assert(trace_hud_site(&t, 2) == 0xAED0);              /* HudDrawLevel, from $AED4 */
    assert(trace_hud_site(&t, 3) == 0xAEDE);              /* HudDrawScore, under HudDrawScores from $AEE2 */
    assert(trace_hud_site(&t, 4) == 0xAEF6);              /* HudDrawCheat, from $AEFA */
    assert(trace_hud_site(&t, 7) == 0xAF88 && hud_split(0xAF88));
    assert(trace_hud_site(&t, 8) == 0xB076 && hud_split(0xB076));
    assert(!hud_split(0xAEDE) && !hud_split(0xAF8C) && !hud_split(0));
    assert(trace_hud_site(&t, 5) == 0 && trace_hud_site(&t, 6) == 0 && trace_hud_site(&t, 9) == 0);

    /* caught in TaskImageSum's loop ($52D0..$52E1), which yields every pass:
       as in Yield, the next frame's site (the yield before its draw), else
       the last site back; a frame in Yield after one the same */
    static uint32_t pcs6[] = {0x52DC, 0xAEDE, 0x52D4, 0xAF90, 0xAEE6, 0x52D4, 0x512C, 0xAEF6, 0x52E2, 0x52DC};
    static uint8_t settled6[] = {0, 1, 0, 0, 1, 0, 1, 1, 0, 0};
    Trace t6 = {.pc = pcs6, .settled = settled6, .nframes = 10};
    assert(trace_hud_site(&t6, 0) == 0xAEDE && trace_hud_site(&t6, 2) == 0xAEDE);
    assert(trace_hud_site(&t6, 5) == 0xAEE6 && trace_hud_site(&t6, 6) == 0xAEF6); /* master8's $745B, $745C */
    assert(trace_hud_site(&t6, 8) == 0);                                          /* past the loop */
    assert(trace_hud_site(&t6, 9) == 0);                                          /* nothing either way */

    /* the same in LevelPlay's and BossStage's waits for the level's end
       ($4940..$494F, $4790..$479F) and AnyPlayerActive ($463A..$4649) they
       call: master8-2's $6A2C, the next frame mid-lives */
    static uint32_t pcs7[] = {0xAED6, 0x479E, 0xAFFE, 0x494A, 0xAEDE, 0x463C, 0xAEEE, 0x47A0};
    static uint8_t settled7[] = {1, 0, 0, 0, 1, 0, 1, 0};
    Trace t7 = {.pc = pcs7, .settled = settled7, .nframes = 8};
    assert(trace_hud_site(&t7, 1) == 0xAED6 && trace_hud_site(&t7, 3) == 0xAEDE && trace_hud_site(&t7, 5) == 0xAEEE);
    assert(trace_hud_site(&t7, 7) == 0); /* past the loop */

    /* a settled frame with no site just after a split: in Yield, TaskHud
       past the draw at the yield after it; after a settled site, that site
       (test_hud_site_after_site) */
    static uint32_t pcs2[] = {0xAF88, 0x5126, 0xAFFE, 0x510A, 0xB076, 0x440C, 0xAEDE, 0x5126};
    static uint8_t settled2[] = {0, 1, 0, 1, 0, 1, 1, 1};
    Trace t2 = {.pc = pcs2, .settled = settled2, .nframes = 8};
    assert(trace_hud_site(&t2, 1) == 0xAEE6 && trace_hud_site(&t2, 3) == 0xAEDE && trace_hud_site(&t2, 5) == 0xAEEE);
    assert(trace_hud_site(&t2, 7) == 0xAEDE);
    /* those sites are the least TaskHud got to: the step may go further */
    assert(trace_hud_past(&t2, 1) && trace_hud_past(&t2, 3) && trace_hud_past(&t2, 5));
    assert(!trace_hud_past(&t2, 0) && !trace_hud_past(&t2, 6) && !trace_hud_past(&t2, 7) && !trace_hud_past(&t2, 8));
    assert(!trace_hud_past(&t, 0) && !trace_hud_past(&t, 6));

    /* the same with TaskImageSum's loop between the split and Yield: past
       the draw from the loop on (master12's $2061, $2062: TaskHud at $AEDE,
       the score that changed in $2062 drawn only by $2064) */
    static uint32_t pcs8[] = {0xAFFE, 0x52DC, 0x512C, 0x52DC, 0xAEE6};
    static uint8_t settled8[] = {0, 0, 1, 0, 1};
    Trace t8 = {.pc = pcs8, .settled = settled8, .nframes = 5};
    assert(trace_hud_site(&t8, 1) == 0xAEDE && trace_hud_site(&t8, 2) == 0xAEDE);
    assert(trace_hud_site(&t8, 3) == 0xAEE6);

    /* in Yield just after a split, the next frame settled at a site further
       on in the round: TaskHud already there (master12's $28FA, past the
       score that changed in its VBL; $28FB doesn't draw it), not one a
       round on */
    static uint32_t pcs9[] = {0xAFFE, 0x512C, 0xAEF6, 0xAFFE, 0x512C, 0xAED6};
    static uint8_t settled9[] = {0, 1, 1, 0, 1, 1};
    Trace t9 = {.pc = pcs9, .settled = settled9, .nframes = 6};
    assert(trace_hud_site(&t9, 1) == 0xAEF6 && trace_hud_past(&t9, 1));
    assert(trace_hud_site(&t9, 4) == 0xAEDE);

    /* the VBL caught the main list short of the slide-in's spawn: in
       PaletteSet, its ColorScale helpers or $C04A..$C05E; not past them,
       elsewhere or settled */
    static uint32_t pcs3[] = {0xBC9C, 0xBA94, 0xC05E, 0xBCAE, 0xC062, 0x5216, 0xBC9C};
    static uint8_t settled3[] = {0, 0, 0, 0, 0, 0, 1};
    Trace t3 = {.pc = pcs3, .settled = settled3, .nframes = 7};
    assert(trace_slide_in_late(&t3, 0, 0) && trace_slide_in_late(&t3, 1, 0) && trace_slide_in_late(&t3, 2, 0));
    for (uint32_t f = 3; f <= 7; f++)
        assert(!trace_slide_in_late(&t3, f, 0));

    /* the boss stage's setup: the VBL caught the main list in MapDraw,
       MapDrawList or TileCopy ($BE8E..$BF23), or with palette in PaletteSet
       and its ColorScale helpers, not the fades between; not settled */
    static uint32_t pcs4[] = {0xBE8E, 0xBEBA, 0xBF22, 0xBF24, 0xBE8C, 0xC39E, 0xBEBA};
    Trace t4 = {.pc = pcs4, .settled = settled3, .nframes = 7};
    assert(trace_boss_setup_late(&t4, 0, 0) && trace_boss_setup_late(&t4, 1, 0) && trace_boss_setup_late(&t4, 2, 0));
    for (uint32_t f = 3; f <= 7; f++)
        assert(!trace_boss_setup_late(&t4, f, 0));
    assert(!trace_boss_setup_late(&t4, 1, 1));
    static uint32_t pcs5[] = {0xBA94, 0xBACA, 0xBC7A, 0xBCA6, 0xBACC, 0xBC46, 0xBC68, 0xBCAE, 0xBCA6};
    static uint8_t settled5[] = {0, 0, 0, 0, 0, 0, 0, 0, 1};
    Trace t5 = {.pc = pcs5, .settled = settled5, .nframes = 9};
    for (uint32_t f = 0; f <= 9; f++)
        assert(trace_boss_setup_late(&t5, f, 1) == (f < 4) && !trace_boss_setup_late(&t5, f, 0));
    /* with tier 1: in ColorScale with CopperListA's queue empty (PaletteSet),
       not with QueueClearBoth's clear in it (FadeIn's first step) */
    static uint8_t slice5[TIER1_LEN];
    FILE *vars5 = tmpfile();
    assert(vars5);
    for (int f = 0; f < 2; f++) {
        uint32_t end = COPPER_LIST_A + COPPER_QUEUE + (f ? 6 : 0), at = COPPER_LIST_A + 4 - TIER1_START;
        slice5[at] = (uint8_t)(end >> 24), slice5[at + 1] = (uint8_t)(end >> 16);
        slice5[at + 2] = (uint8_t)(end >> 8), slice5[at + 3] = (uint8_t)end;
        assert(fwrite(slice5, 1, TIER1_LEN, vars5) == TIER1_LEN);
    }
    static uint32_t pcs5b[] = {0xBC92, 0xBC92};
    Trace t5b = {.pc = pcs5b, .settled = settled5, .nframes = 2, .vars = vars5};
    assert(trace_boss_setup_late(&t5b, 0, 1) && !trace_boss_setup_late(&t5b, 1, 1));
    /* at the bsr QueueClearBoth after it, the queue still empty (master14's
       $30D0); not past it */
    static uint32_t pcs5c[] = {0x4770, 0x4770};
    t5b.pc = pcs5c;
    assert(trace_boss_setup_late(&t5b, 0, 1) && !trace_boss_setup_late(&t5b, 1, 1) && !trace_boss_setup_late(&t5b, 0, 0));
    pcs5c[0] = 0x4774;
    assert(!trace_boss_setup_late(&t5b, 0, 1));
    fclose(vars5);

    /* a main list head at $100 -> $200 -> $300 -> back to the head; the
       block at $300 is TaskHud, its stale sp at $3F0 holding $AEE2 */
    static uint8_t m[0x400];
    put32(m, 0x100, 0x200);
    put32(m, 0x200, 0x300);
    put32(m, 0x200 + 0xE, 0x2F0);
    put32(m, 0x2F0, 0x5164);
    put32(m, 0x300, 0x100);
    put32(m, 0x300 + 0xE, 0x3F0);
    put32(m, 0x3F0, 0xAEE2);
    assert(hud_site_parked(m, sizeof m, 0x100) == 0xAEDE);
    put32(m, 0x3F0, 0x5164);
    assert(hud_site_parked(m, sizeof m, 0x100) == 0);
    put32(m, 0x300, 0x300); /* a loop that misses the head ends too */
    assert(hud_site_parked(m, sizeof m, 0x100) == 0);
}

/* The VBL caught the main list in SpawnTask ($520A..$527D), or the
   AllocMem under it ($4F8C..$4FF5), before the slide-in's spawn: the
   slide-in waits while the reference had no more tasks than the port has
   before its own spawn (master8-2's $569D, just after TaskHurry's;
   master11's $2C83); not once it had more (its own spawn, linked), outside
   them (FreeMem), or settled. */
static void test_slide_in_after_a_spawn(void)
{
    static uint32_t pcs[] = {0x5272, 0x5272, 0x520A, 0x4FF4, 0x527E, 0x4FF6, 0x5272};
    static uint8_t settled[] = {0, 0, 0, 0, 0, 0, 1};
    static uint8_t slice[TIER1_LEN];
    FILE *vars = tmpfile();
    assert(vars);
    for (int f = 0; f < 7; f++) {
        slice[TASK_COUNT - TIER1_START + 1] = f == 1 ? 0x10 : 0xF; /* TaskCount, big-endian */
        assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    }
    Trace t = {.pc = pcs, .settled = settled, .nframes = 7, .vars = vars};
    assert(trace_slide_in_late(&t, 0, 0xF) && trace_slide_in_late(&t, 0, 0x10) && !trace_slide_in_late(&t, 0, 0xE));
    assert(!trace_slide_in_late(&t, 1, 0xF) && trace_slide_in_late(&t, 2, 0xF) && trace_slide_in_late(&t, 3, 0xF));
    for (uint32_t f = 4; f <= 7; f++)
        assert(!trace_slide_in_late(&t, f, 0xF));
    fclose(vars);
}

/* The VBL caught LevelSetup's spawns before the enemies: past ObjectSpawn's
   IntsOn ($53A0..$53AB) or in LevelLifts..LevelBobbers ($5D34..$5E19). The
   next spawn waits while the reference had no more tasks than the port
   (master11's $214B, after level 7's first lift); not once it had more,
   before the IntsOn, in EnemiesSpawn (trace_enemy_spawn_late's), or
   settled. */
static void test_setup_spawn_late(void)
{
    static uint32_t pcs[] = {0x53AA, 0x53AA, 0x5D42, 0x5E19, 0x539E, 0x5E1A, 0x53AA};
    static uint8_t settled[] = {0, 0, 0, 0, 0, 0, 1};
    static uint8_t slice[TIER1_LEN];
    FILE *vars = tmpfile();
    assert(vars);
    for (int f = 0; f < 7; f++) {
        slice[TASK_COUNT - TIER1_START + 1] = f == 1 ? 0x10 : 0xF; /* TaskCount, big-endian */
        assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    }
    Trace t = {.pc = pcs, .settled = settled, .nframes = 7, .vars = vars};
    assert(trace_setup_spawn_late(&t, 0, 0xF) && trace_setup_spawn_late(&t, 0, 0x10) && !trace_setup_spawn_late(&t, 0, 0xE));
    assert(!trace_setup_spawn_late(&t, 1, 0xF) && trace_setup_spawn_late(&t, 2, 0xF) && trace_setup_spawn_late(&t, 3, 0xF));
    for (uint32_t f = 4; f <= 7; f++)
        assert(!trace_setup_spawn_late(&t, f, 0xF));
    fclose(vars);
}

/* The VBL caught EnemiesSpawn between spawns: the port's next spawn waits
   while the reference had no more enemies out than the port has; not when
   settled, outside $5E1A..$5E3B, or once the reference had more out. */
static void test_enemy_spawn_late(void)
{
    static uint32_t pcs[] = {0x5E30, 0x5E30, 0x5E3C, 0x5E19, 0x5E30};
    static uint8_t settled[] = {0, 0, 0, 0, 1};
    static uint8_t slice[TIER1_LEN];
    FILE *vars = tmpfile();
    assert(vars);
    for (int f = 0; f < 5; f++) {
        slice[ENEMIES_LEFT - TIER1_START + 1] = f == 0 ? 2 : 3; /* EnemiesLeft, big-endian */
        assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    }
    Trace t = {.pc = pcs, .settled = settled, .nframes = 5, .vars = vars};
    assert(trace_enemy_spawn_late(&t, 0, 2) && trace_enemy_spawn_late(&t, 0, 3));
    assert(!trace_enemy_spawn_late(&t, 1, 2) && trace_enemy_spawn_late(&t, 1, 3));
    for (uint32_t f = 2; f <= 5; f++)
        assert(!trace_enemy_spawn_late(&t, f, 3));
    fclose(vars);
}

/* The VBL caught BigGlyph ($C61A..$C6BD) drawing at col, row: the port's
   glyph there waits; not another glyph, settled, or outside BigGlyph
   (master9's $13BA, col $12 row $16). FireEdge the same. */
static void test_print_late(void)
{
    static uint32_t pcs[] = {0xC64C, 0xC61A, 0xC6BE, 0xC619, 0xC64C};
    static uint8_t settled[] = {0, 0, 0, 0, 1};
    static uint8_t slice[TIER1_LEN];
    FILE *vars = tmpfile();
    assert(vars);
    slice[PRINT_COL - TIER1_START + 1] = 0x12; /* PrintCol, PrintRow, big-endian */
    slice[PRINT_COL - TIER1_START + 3] = 0x16;
    for (int f = 0; f < 5; f++)
        assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    Trace t = {.pc = pcs, .settled = settled, .nframes = 5, .vars = vars};
    assert(trace_print_late(&t, 0, 0x12, 0x16) && trace_print_late(&t, 1, 0x12, 0x16));
    assert(!trace_print_late(&t, 0, 0x13, 0x16) && !trace_print_late(&t, 0, 0x12, 0xC));
    for (uint32_t f = 2; f <= 5; f++)
        assert(!trace_print_late(&t, f, 0x12, 0x16));

    /* or PrintString's FireEdge ($4AE2..$4B05) before that glyph (master12's
       $1FA, a picture page's first); not past it, not settled */
    static uint32_t pcs2[] = {0x4AF0, 0x4AE2, 0x4B06, 0x4AE1, 0x4AF0};
    t.pc = pcs2;
    assert(trace_print_late(&t, 0, 0x12, 0x16) && trace_print_late(&t, 1, 0x12, 0x16));
    assert(!trace_print_late(&t, 0, 0x13, 0x16));
    for (uint32_t f = 2; f <= 4; f++)
        assert(!trace_print_late(&t, f, 0x12, 0x16));

    /* or PrintString's loop ($C748..$C76B) between characters or at the NUL
       (master16's $2986, the end of ExtraBonus's "Bonus = 10000 pts");
       not PrintChar past it, not settled */
    static uint32_t pcs3[] = {0xC74A, 0xC748, 0xC76C, 0xC747, 0xC74A};
    t.pc = pcs3;
    assert(trace_print_late(&t, 0, 0x12, 0x16) && trace_print_late(&t, 1, 0x12, 0x16));
    assert(!trace_print_late(&t, 0, 0x12, 0xC));
    for (uint32_t f = 2; f <= 4; f++)
        assert(!trace_print_late(&t, f, 0x12, 0x16));
    fclose(vars);
}

/* A print after a ScreenClear: waits while the reference doesn't hold its
   PrintColours and FadeDark yet but does within $40 frames (LoadingScreen's
   $CEC2, master9's $72FB); not once it does, nor when it never does in reach. */
static void test_colours_late(void)
{
    static uint8_t slice[TIER1_LEN];
    FILE *vars = tmpfile();
    assert(vars);
    for (int f = 0; f < 0x50; f++) {
        uint32_t c = f >= 3 && f < 6 ? 0xCEC2 : 0xD59E;
        for (int i = 0; i < 4; i++)
            slice[PRINT_COLOURS - TIER1_START + i] = (uint8_t)(c >> (24 - 8 * i));
        assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    }
    static uint32_t pcs[0x50];
    static uint8_t settled[0x50];
    Trace t = {.pc = pcs, .settled = settled, .nframes = 0x50, .vars = vars};
    assert(trace_colours_late(&t, 0, 0xCEC2, 0) && trace_colours_late(&t, 2, 0xCEC2, 0));
    assert(!trace_colours_late(&t, 3, 0xCEC2, 0) && !trace_colours_late(&t, 5, 0xCEC2, 0));
    assert(!trace_colours_late(&t, 6, 0xCEC2, 0)); /* not again in reach */
    assert(!trace_colours_late(&t, 0x50, 0xCEC2, 0));
    fclose(vars);

    /* PrintColours already $CEC2 from the last loading screen, nothing
       printed since (master12's $C5E, levels skipped): FadeDark, $100
       after the FadeOut, cleared just before it, tells. */
    assert((vars = tmpfile()));
    for (int f = 0; f < 0x50; f++) {
        for (int i = 0; i < 4; i++)
            slice[PRINT_COLOURS - TIER1_START + i] = (uint8_t)(0xCEC2u >> (24 - 8 * i));
        slice[FADE_DARK - TIER1_START] = f < 3;
        assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    }
    t.vars = vars;
    assert(trace_colours_late(&t, 0, 0xCEC2, 0) && trace_colours_late(&t, 2, 0xCEC2, 0));
    assert(!trace_colours_late(&t, 3, 0xCEC2, 0));
    fclose(vars);

    /* BossClear after its ScreenClear: $4BDA with FadeDark still $100 from
       the FadeOut (master14's $2197, the blits drained after the VBL) */
    assert((vars = tmpfile()));
    for (int f = 0; f < 0x50; f++) {
        uint32_t c = f >= 3 ? 0x4BDA : 0xCEC2;
        for (int i = 0; i < 4; i++)
            slice[PRINT_COLOURS - TIER1_START + i] = (uint8_t)(c >> (24 - 8 * i));
        slice[FADE_DARK - TIER1_START] = 1;
        assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    }
    t.vars = vars;
    assert(trace_colours_late(&t, 2, 0x4BDA, 0x100) && !trace_colours_late(&t, 3, 0x4BDA, 0x100));
    assert(!trace_colours_late(&t, 2, 0x4BDA, 0)); /* never with FadeDark 0 */
    fclose(vars);
}

/* The VBL caught Unpack ($F170..$F2D9): the port's waits (master13's $1D0);
   not past it, before it, or settled. SpawnTask past its IntsOn
   ($5270..$5275): the task ran in that VBL (master13's $C81). Cycling:
   settled, or in TaskImageSum's loop, not in a load (master13's $1BB8). */
static void test_unpack_spawn_cycling(void)
{
    static uint32_t pcs[] = {0xF234, 0xF170, 0xF2DA, 0xF16F, 0xF234};
    static uint8_t settled[] = {0, 0, 0, 0, 1};
    Trace t = {.pc = pcs, .settled = settled, .nframes = 5};
    assert(trace_unpack_late(&t, 0) && trace_unpack_late(&t, 1));
    for (uint32_t f = 2; f <= 5; f++)
        assert(!trace_unpack_late(&t, f));

    static uint32_t spawn[] = {0x5270, 0x5275, 0x5276, 0x526E, 0x5272};
    t.pc = spawn;
    assert(trace_spawn_linked(&t, 0) && trace_spawn_linked(&t, 1));
    for (uint32_t f = 2; f <= 5; f++)
        assert(!trace_spawn_linked(&t, f));

    static uint32_t cyc[] = {0x52D4, 0xF140, 0xBB78, 0x4930, 0x5126};
    t.pc = cyc;
    assert(trace_cycling(&t, 0) && !trace_cycling(&t, 1) && !trace_cycling(&t, 2));
    assert(!trace_cycling(&t, 3) && trace_cycling(&t, 4) && !trace_cycling(&t, 5));
}

/* A frame's keys the reference had taken by its dump: LastKeyCode isn't the
   last of them (master13's $5C5: Space handled, 0); it is when they came in
   as logged. */
static void test_keys_early(void)
{
    static uint8_t slice[TIER1_LEN];
    FILE *vars = tmpfile();
    assert(vars);
    for (int f = 0; f < 2; f++) {
        slice[LAST_KEY_CODE - TIER1_START + 1] = f ? 0 : 0x40; /* big-endian */
        assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
    }
    static uint32_t pcs[2];
    static uint8_t settled[2] = {1, 1};
    Trace t = {.pc = pcs, .settled = settled, .nframes = 2, .vars = vars};
    assert(!trace_keys_early(&t, 0, 0x40) && trace_keys_early(&t, 0, 0xFFC0));
    assert(trace_keys_early(&t, 1, 0x40) && !trace_keys_early(&t, 2, 0x40));
    fclose(vars);
}

/* Cycling with no site before a stretch the main list is busy (a load,
   Unpack, BankLoad's frames): TaskHud a yield short of the first settled
   site after it (master13's $126F in Yield, $2204..$2205 in TaskImageSum's
   loop), wrapping past $AED0; with no busy frame between, as before. */
static void test_hud_site_before_busy(void)
{
    static uint32_t pcs[] = {0xAEF6, 0x5126, 0xF140, 0xF234, 0xB5DA, 0xAEEE,
                             0x5126, 0x52DC, 0xF140, 0xAED6, 0x5126, 0xF140, 0xAED0, 0x5126, 0xAEDE};
    static uint8_t settled[] = {1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1};
    Trace t = {.pc = pcs, .settled = settled, .nframes = 15};
    assert(trace_hud_site(&t, 1) == 0xAEE6);
    assert(trace_hud_site(&t, 6) == 0xAED0 && trace_hud_site(&t, 7) == 0xAED0);
    assert(trace_hud_site(&t, 10) == 0xAEFE);
    assert(trace_hud_site(&t, 13) == 0xAEDE); /* next settled at a site: that site, as before */
}

/* Settled with no site right after a busy stretch (a load, Unpack), the
   next frame settled at a site: TaskHud a yield short of it (master14's
   $241 in Yield after picture 1's Unpack, lives drawn only in $242's
   $AEDE), wrapping past $AED0; with the next frame not at a site, none. */
static void test_hud_site_after_busy(void)
{
    static uint32_t pcs[] = {0xAEEE, 0xF140, 0xF2C8, 0x512C, 0xAEDE, 0xF140, 0x512C, 0xAED0, 0xF140, 0x512C, 0x5126};
    static uint8_t settled[] = {1, 0, 0, 1, 1, 0, 1, 1, 0, 1, 1};
    Trace t = {.pc = pcs, .settled = settled, .nframes = 11};
    assert(trace_hud_site(&t, 3) == 0xAED6);
    assert(trace_hud_site(&t, 6) == 0xAEFE);
    assert(trace_hud_site(&t, 9) == 0);
}

/* A site that only bounds TaskHud from above: in Yield or MainLoop after a
   cycling frame, or unsettled in TaskImageSum's loop, with the next frame
   mid-draw (master9's $50CE and $5469); not with the next frame settled at
   a site (master8's $55CE), at a site itself, or just after a split. */
static void test_hud_bound(void)
{
    static uint32_t pcs[] = {0xAEFE, 0x5126, 0xB076, 0xAEFE, 0x5126, 0xAED6, 0x52DC, 0xB076, 0xAFFE, 0x4410, 0xAFFE};
    static uint8_t settled[] = {1, 1, 0, 1, 1, 1, 0, 0, 0, 1, 0};
    Trace t = {.pc = pcs, .settled = settled, .nframes = 11};
    assert(trace_hud_bound(&t, 1) && trace_hud_site(&t, 1) == 0xAEE6);
    assert(!trace_hud_bound(&t, 4) && trace_hud_site(&t, 4) == 0xAED6);
    assert(trace_hud_bound(&t, 6) && trace_hud_site(&t, 6) == 0xAEE6);
    assert(!trace_hud_bound(&t, 0) && !trace_hud_bound(&t, 3) && !trace_hud_bound(&t, 5));
    assert(!trace_hud_bound(&t, 9) && trace_hud_past(&t, 9)); /* past the split, not a bound */
    assert(!trace_hud_bound(&t, 10) && !trace_hud_bound(&t, 11));

    /* the next frame settled at a site, but its HUD shows a draw the frame's
       doesn't: the main list busy, TaskHud short of it (master12's $294C,
       the score drawn only in $294D) */
    static uint8_t slice[TIER1_LEN];
    static uint32_t pcs2[] = {0xAEEE, 0x5126, 0xAEE6};
    static uint8_t settled2[] = {1, 1, 1};
    for (int drawn = 0; drawn < 2; drawn++) {
        FILE *vars = tmpfile();
        assert(vars);
        for (int f = 0; f < 3; f++) {
            slice[HUD_BITMAP - TIER1_START + 0xF00] = (uint8_t)(drawn && f == 2);
            assert(fwrite(slice, 1, TIER1_LEN, vars) == TIER1_LEN);
        }
        Trace t2 = {.pc = pcs2, .settled = settled2, .nframes = 3, .vars = vars};
        assert(trace_hud_bound(&t2, 1) == drawn && trace_hud_site(&t2, 1) == 0xAEE6);
        fclose(vars);
    }
}

/* Settled in Yield or MainLoop after a settled frame: the next frame's site
   (master8's $55CE), the yield before its draw when it's mid-draw, else the
   last site back (master8's $8F8); after an unsettled frame, none. */
static void test_hud_site_after_site(void)
{
    static uint32_t pcs[] = {0xAEE6, 0x4410, 0x5122, 0xB000, 0x4410, 0xAEDE, 0x5122, 0xAEFE};
    static uint8_t settled[] = {1, 1, 1, 0, 1, 1, 1, 1};
    Trace t = {.pc = pcs, .settled = settled, .nframes = 8};
    assert(trace_hud_site(&t, 1) == 0xAEE6 && !trace_hud_past(&t, 1)); /* back over MainLoop at 2 */
    assert(trace_hud_site(&t, 2) == 0xAED6);                            /* HudDrawLives at 3, from $AEDA */
    assert(trace_hud_site(&t, 4) == 0);                                 /* $B000 is in a draw, not a split */
    assert(trace_hud_site(&t, 6) == 0xAEFE);
}

/* No log: the frontend's frame, the stick held for every frame and the keys
   delivered only to the frame they were taken for. */
static void test_live_frame(void)
{
    InputSource in = {.live = {.joy1 = 0x81, .nkeys = 1, .keys = {0x19}}, .live_frame = 5};
    const InputFrame *f = input_frame(&in, 5);
    assert(f->joy1 == 0x81 && f->ovr == 0 && f->nkeys == 1 && f->keys[0] == 0x19);
    f = input_frame(&in, 6); /* the step's KeysIn for the next frame: P mustn't come twice */
    assert(f->joy1 == 0x81 && f->nkeys == 0);
}

/* Live with a session: each frame handed out is kept, the last call for a
   frame winning, and a load appended; written and read back, it's a log. */
static void test_live_session(void)
{
    InputLog s = {0};
    InputSource in = {.session = &s, .live = {.joy1 = 0x01, .nkeys = 1, .keys = {0x19}}, .live_frame = 0};
    input_frame(&in, 0);
    input_frame(&in, 1); /* the step's KeysIn for frame 1, before the frontend's input */
    in.live.joy1 = 0x80, in.live.joy0 = 0x84, in.live.nkeys = 0, in.live_frame = 1; /* player 2: fire, down */
    input_frame(&in, 1);
    input_session_load(&in, 1, 0x2C, 0x16, 0x23);
    assert(s.nframes == 2 && s.frames[0].joy1 == 0x01 && s.frames[0].nkeys == 1 && s.frames[1].joy1 == 0x80);
    assert(s.nloads == 1 && s.loads[0].frame == 1 && s.loads[0].vbls == 0x23 && s.loads[0].count == 0x16);

    strcpy(s.adf_sha256, "0000000000000000000000000000000000000000000000000000000000000000");
    strcpy(s.fsuae, INPUTLOG_PORT_SESSION);
    strcpy(s.rec, "session");
    FILE *f = tmpfile();
    assert(inputlog_write(f, &s) == 0);
    rewind(f);
    InputLog back;
    char err[REFLOG_ERR_LEN];
    assert(inputlog_read(f, &back, err) == 0);
    fclose(f);
    assert(back.nframes == 2 && back.nloads == 1 && back.loads[0].sector == 0x2C);
    assert(back.frames[0].joy0 == 0 && back.frames[1].joy0 == 0x84); /* parity --session replays player 2 */
    assert(strcmp(back.fsuae, INPUTLOG_PORT_SESSION) == 0);
    InputSource replay = {.log = &back};
    assert(input_load_vbls(&replay, 1, 0x2C, 0x16) == 0x23);
    inputlog_free(&back);
    inputlog_free(&s);
}

/* argv[1]: an empty directory for the synthetic trace */
int main(int argc, char **argv)
{
    assert(argc == 2);
    test_reads_trace_dir(argv[1]);
    test_background_sync();
    test_settled_rule();
    test_hud_site();
    test_hud_site_after_site();
    test_enemy_spawn_late();
    test_setup_spawn_late();
    test_print_late();
    test_hud_bound();
    test_colours_late();
    test_unpack_spawn_cycling();
    test_keys_early();
    test_hud_site_before_busy();
    test_hud_site_after_busy();
    test_slide_in_after_a_spawn();
    test_log_round_trip();
    test_sync_lines();
    test_seek_skips_earlier_loads_and_syncs();
    test_load_sector_and_count();
    test_malformed_lines_name_the_line();
    test_frame_gap_fails();
    test_adf_hash_mismatch_is_reported();
    test_sha256_two_block_padding();
    test_live_frame();
    test_live_session();
    return 0;
}
