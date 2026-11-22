#undef NDEBUG /* the checks must run in every build type */
#include "capture.h"

#include <assert.h>
#include <string.h>

/* Text as FS-UAE 3.2.35 prints it, from work/rec/a.log. */
static const char HIT[] =
    "2134/63 (80000857)\n"
    "2134/255 (80000857)\n"
    "- 002e0b9b\n"
    "Breakpoint at 0000BD08\n"
    " -- stub -- activate_console \n"
    "  D0 FFFFFF4B   D1 FFFFFFFF   D2 00023FFF   D3 00000000 \n"
    "  D4 FFFFFFFF   D5 00000001   D6 00000000   D7 0000FFFF \n"
    "  A0 0000C5DA   A1 000020F4   A2 000020F4   A3 000223B0 \n"
    "  A4 00001764   A5 0003C350   A6 0001F488   A7 0003C458 \n"
    "USP  00C014B2 ISP  0003C458 \n"
    "0000BD08 2f0e                     MOVE.L A6,-(A7)\n"
    "Next PC: 0000bd0a\n";

static void test_parses_a_breakpoint_stop(void)
{
    DebugStop s;
    debug_parse_stop(HIT, 7, &s);
    assert(s.bp == 0xBD08 && s.d0 == 0xFFFFFF4B && s.a7 == 0x3C458);
    assert(s.d1 == 0xFFFFFFFF && s.d2 == 0x23FFF);
    assert(s.vsync == 2135); /* the "- <sum>" line ends vsync 2134 */

    debug_parse_stop("2134/0 (80000857)\nBreakpoint at 0000E934\n", 7, &s);
    assert(s.bp == 0xE934 && s.vsync == 2134);
    debug_parse_stop("Breakpoint added\n", 7, &s); /* no vsync lines: unchanged */
    assert(s.bp == 0 && s.vsync == 7);

    uint8_t m[16];
    assert(debug_parse_mem("0001F4FA 0000 0002 0000 0000 0000 0000 0000 0003  ................\n",
                           0x1F4FA, m) == 0);
    assert(m[1] == 0 && m[3] == 2 && m[15] == 3);
    assert(debug_parse_mem("0001F4FA 0000 0002\n", 0x1F4FA, m) == -1);    /* short */
    assert(debug_parse_mem("00DFF01E **** Custom chipset ****\n", 0xDFF01E, m) == -1);
}

/* Hit k reads the JoyPort bytes frame k-1 wrote; keys go to the frame whose
   VblHandler entry comes next; the last hit only closes the frame before it. */
static void test_frames_line_up(void)
{
    Capture c;
    capture_init(&c);
    capture_hit(&c, 0x4410, 0, 0);    /* frame 0 */
    capture_overrun(&c, 1);
    capture_key(&c, 0x45);
    capture_hit(&c, 0x5124, 0x01, 0x80); /* frame 1; frame 0 read 01/80 */
    capture_hit(&c, 0xAED6, 0x00, 0x08); /* frame 2, inside a load from frame 1 */
    capture_load(&c, 1, 1, 0x37, 0x16);
    capture_sync(&c, 2, 0xD302);
    capture_sync(&c, 2, 0x4684);
    capture_key(&c, 0xC5);
    capture_hit(&c, 0xAEE6, 0x02, 0x00); /* closes frame 2 only */

    assert(c.log.nframes == 3 && c.nhits == 4);
    const InputFrame *f = c.log.frames;
    assert(f[0].joy1 == 0x01 && f[0].joy0 == 0x80 && f[0].ovr == 1 && f[0].nkeys == 0);
    assert(f[1].joy1 == 0x00 && f[1].joy0 == 0x08 && f[1].nkeys == 1 && f[1].keys[0] == 0x45);
    assert(f[2].joy1 == 0x02 && f[2].ovr == 0 && f[2].nkeys == 0); /* $C5 is past the end */
    assert(c.log.nloads == 1 && c.log.loads[0].frame == 1 && c.log.loads[0].vbls == 1);
    assert(c.log.loads[0].sector == 0x37 && c.log.loads[0].count == 0x16);
    assert(c.log.nsyncs == 2 && c.log.syncs[0].frame == 2 && c.log.syncs[0].addr == 0xD302);
    assert(c.log.syncs[1].addr == 0x4684);
    assert(c.pc[0] == 0x4410 && c.pc[2] == 0xAED6);
    capture_free(&c);
}

/* Frame 0, the first settled frame at or after each 50-frame mark, and the
   first settled frame after each DiskIo return. */
static void test_picks_tier2_frames(void)
{
    uint8_t settled[130] = {0}, pick[130];
    settled[3] = settled[52] = settled[60] = settled[120] = 1;
    InputLoad load = {.frame = 55, .vbls = 4}; /* returns inside frame 59 */
    InputLog log = {.nframes = 130, .loads = &load, .nloads = 1};
    capture_tier2(settled, &log, pick);
    for (int i = 0; i < 130; i++)
        assert(pick[i] == (i == 0 || i == 3 || i == 52 || i == 60 || i == 120));
}

/* After a return, the main list is busy until the next settled frame, or
   one where the VBL caught TaskHud (trace_hud_site), unless another load is
   entered first. */
static void test_counts_busy_frames_after_loads(void)
{
    uint8_t settled[100] = {0};
    uint32_t pc[100] = {0};
    settled[2] = settled[40] = settled[41] = settled[90] = 1;
    /* returns in 9: busy 10..39; returns in 20: the next load comes first;
       returns in 60, never settles before the log ends... */
    InputLoad loads[4] = {{.frame = 5, .vbls = 4}, {.frame = 15, .vbls = 5}, {.frame = 30, .vbls = 3}, {.frame = 50, .vbls = 10}};
    InputLog log = {.nframes = 100, .loads = loads, .nloads = 4};
    capture_busy(settled, pc, &log);
    assert(loads[0].busy == 0);           /* load 2 entered in 15, before 40 */
    assert(loads[1].busy == 0);           /* load 3 entered in 30, before 40 */
    assert(loads[2].busy == 40 - 34);     /* returns in 33: 34..39 */
    assert(loads[3].busy == 90 - 61);     /* returns in 60: 61..89 */
    InputLoad edge[2] = {{.frame = 30, .vbls = 3}, {.frame = 40, .vbls = 1}}; /* the next load entered in settled frame 40 */
    InputLog log2 = {.nframes = 100, .loads = edge, .nloads = 2};
    capture_busy(settled, pc, &log2);
    assert(edge[0].busy == 40 - 34); /* its dump comes before that load */
    settled[90] = 0;
    capture_busy(settled, pc, &log);
    assert(loads[3].busy == 0); /* no settled frame left in the log */

    /* a sync point reached before the settled frame waits instead */
    settled[90] = 1;
    InputSync syncs[2] = {{20, 0xD302}, {70, 0x4684}};
    log.syncs = syncs, log.nsyncs = 2;
    capture_busy(settled, pc, &log);
    assert(loads[2].busy == 40 - 34); /* the sync in 20 came before its return */
    assert(loads[3].busy == 0);       /* returns in 60, sync in 70, settled in 90 */
    syncs[1].frame = 90;              /* reached in the settled frame itself */
    capture_busy(settled, pc, &log);
    assert(loads[3].busy == 90 - 61);
    syncs[1] = (InputSync){70, SYNC_BACKGROUND}; /* the main list doesn't wait there */
    capture_busy(settled, pc, &log);
    assert(loads[3].busy == 90 - 61);

    /* TaskHud between a draw's halves in 89, or in a draw in 80: its
       passes were running, the main list done */
    pc[89] = 0xAFFE;
    capture_busy(settled, pc, &log);
    assert(loads[3].busy == 89 - 61);
    pc[80] = 0xB0F4;
    capture_busy(settled, pc, &log);
    assert(loads[3].busy == 80 - 61);
}

/* home is a directory CMake made with Documents/FS-UAE/Save States/rodland in it. */
static void test_removes_the_floppy_overlay(const char *home)
{
    char p[1024];
    snprintf(p, sizeof p, "%s/Documents/FS-UAE/Save States/rodland/Rodland (1991)(Sales Curve)[cr CSL].sdf", home);
    FILE *f = fopen(p, "w");
    assert(f && fclose(f) == 0);
    assert(capture_remove_overlay(home, "/r/rom/Rodland (1991)(Sales Curve)[cr CSL].adf") == 0);
    assert(!(f = fopen(p, "r")));
    assert(capture_remove_overlay(home, "/r/rom/Rodland (1991)(Sales Curve)[cr CSL].adf") == 0); /* none: fine */
}

static void test_splits_a_runs_fsuae_args(void)
{
    char text[] = "# player 2 alone\n"
                  "--joystick_port_0=8BitDo Ultimate 2 Wireless\n"
                  "\n"
                  "--joystick_port_0_mode=joystick\r\n"
                  "--joystick_port_1=none";
    char *argv[4];
    assert(capture_split_args(text, argv, 4) == 3);
    assert(strcmp(argv[0], "--joystick_port_0=8BitDo Ultimate 2 Wireless") == 0);
    assert(strcmp(argv[1], "--joystick_port_0_mode=joystick") == 0);
    assert(strcmp(argv[2], "--joystick_port_1=none") == 0);

    char more[] = "a\nb\nc\n";
    assert(capture_split_args(more, argv, 2) == -1); /* past max */
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    test_splits_a_runs_fsuae_args();
    test_parses_a_breakpoint_stop();
    test_frames_line_up();
    test_picks_tier2_frames();
    test_counts_busy_frames_after_loads();
    test_removes_the_floppy_overlay(argv[1]);
    return 0;
}
