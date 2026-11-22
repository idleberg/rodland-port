#undef NDEBUG /* the checks must run in every build type */
#include "diff.h"
#include "parity.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* Differential tests for the routines master1's first settled frame needs
   (port-routines ticket 01) and its attract and menu frames (ticket 02), from
   master1's frame 0 RAM. Skipped without work/ref/master1overlay (master1 as
   captured with the floppy overlay, before widen-parity ticket 06); the loader tests
   also need the ADF. */

#define CHIP0 "work/ref/master1overlay/chip_0.bin"

static void load(void) { assert(diff_load(CHIP0, 0) == 0); }

/* Clears the task lists, spawns fn as the only task of a list, then gives
   Musashi the same RAM with the original task at entry, returning into a
   sentinel. Changes made between this and the first turn must go to both
   sides (both()). */
static uint32_t Blk;
static int OnVbl;

static void spawn(TaskFn fn, uint32_t entry, int vbl, uint16_t size, uint32_t field116)
{
    TaskListsInit();
    OnVbl = vbl;
    Blk = vbl ? SpawnTaskVbl(0, size, fn) : SpawnTaskMain(0, size, fn);
    assert(Blk);
    if (size > 0x116)
        wr32(Blk + 0x116, field116);
    diff_sync();
    m68k_write_memory_32(Blk + TASK_PRIO - 4, ORIG_SENTINEL);
    m68k_set_reg(M68K_REG_A5, Blk);
    m68k_set_reg(M68K_REG_A7, Blk + TASK_PRIO - 4);
    m68k_set_reg(M68K_REG_PC, entry);
}

static void both8(uint32_t a, uint8_t v) { wr8(a, v), m68k_write_memory_8(a, v); }
static void both16(uint32_t a, uint16_t v) { wr16(a, v), m68k_write_memory_16(a, v); }
static void both32(uint32_t a, uint32_t v) { wr32(a, v), m68k_write_memory_32(a, v); }

/* One turn each, up to the next Yield, then the compare. A turn is a frame:
   TickCount goes up first, so WaitFrame lets go. */
static void turn(void)
{
    both32(TickCount, rd32(TickCount) + 1);
    orig_run_task();
    if (OnVbl)
        RunTaskListVbl();
    else
        RunTaskListMain();
    assert(!CoreStopReason());
    assert(diff_compare(stderr) == 0);
}

/* A C task that ran a routine to its end, then idles like the original
   sitting at its sentinel. */
static void (*Body)(void);
static int Done;

static void TaskBody(void)
{
    Body();
    Done = 1;
    for (;;)
        Yield();
}

/* TaskRender: master1's two queued full-screen restores, then a narrow one
   with a modulo, and the colour cycle's 8th frame. */
static void test_task_render(void)
{
    load();
    wr16(Vars + 0x34F8, 6);
    spawn(TaskRender, 0x4A74, 1, 0x116, 0);
    turn();
    uint32_t q = 0x1F510 + 0x1B0; /* CopperListOther's queue: 4 rows of 2 words, 40 bytes apart */
    both16(q, 4 << 6 | 2), both16(q + 2, 0x24), both16(q + 4, 0x50), both16(q + 6, 0);
    both32(0x1F510 + 4, q + 6);
    for (uint32_t i = 0; i < 4 * 40; i++) /* something to copy, in each plane */
        for (uint32_t plane = 0; plane < 4 * 0x1DC0; plane += 0x1DC0)
            both8(rd32(0x1FD24) + plane + 0x50 + i, (uint8_t)(i * 7 + plane));
    for (int i = 0; i < 3; i++)
        turn(); /* the 2nd turn rotates the colours */
}

static void TaskIdle(void)
{
    for (;;)
        Yield();
}

/* TaskCopperSwap: swaps the lists, writes COP1LC, and re-sorts the VBL
   list, which two idle tasks with swapped priorities have put out of order. */
static void test_task_copper_swap(void)
{
    load();
    spawn(TaskCopperSwap, 0x4AA8, 1, 0x116, 0);
    uint32_t a = SpawnTaskVbl(1, 0x116, TaskIdle), b = SpawnTaskVbl(2, 0x116, TaskIdle);
    assert(a && b);
    diff_sync(); /* the idle tasks too; Musashi keeps its registers */
    m68k_write_memory_32(Blk + TASK_PRIO - 4, ORIG_SENTINEL);
    both16(a + TASK_PRIO, 5);
    for (int i = 0; i < 3; i++)
        turn();
    assert(rd32(rd32(TaskListVbl)) == b && rd32(b) == a); /* 0, 2, 5 */
}

/* TaskPlayer: clears the record's flag, then waits on $3524(a6), then on
   fire, which stays up. */
static void test_task_player(void)
{
    load();
    both8(Player1 + 0xB, 0), both8(Player1 + 0xC, 0);
    wr8(Player1, 0xFF);
    wr8(Vars + 0x3524, 0xFF);
    spawn(TaskPlayer, 0xB23E, 1, 0x11A, Player1);
    turn();
    turn();
    both8(Vars + 0x3524, 0);
    turn();
    turn();
    /* fire: joins, 3 lives, waits for a level, takes a life, waits for InGame */
    both8(Player1, 0), both8(InGame, 0);
    both16(JoyPort1, 0x80);
    wr32(Player1 + 0x16, JoyPort1), m68k_write_memory_32(Player1 + 0x16, JoyPort1);
    turn();
    turn();
    assert(rd8(Player1) && rd16(Player1 + 0x44) == 3);
    both8(Vars + 0x351D, 0xFF);
    turn();
    turn();
    assert(rd16(Player1 + 0x44) == 2);
}

/* TaskCodeSum: all $5E03 words, then its sum into CopperList and out. The
   original's TaskExit switches to the head's saved sp, set to a sentinel. */
static void test_task_code_sum(void)
{
    load();
    spawn(TaskCodeSum, 0x4EE4, 1, 0x116, 0);
    both16(0x100, 0x1234); /* so the sum isn't 0 */
    m68k_write_memory_32(TaskListVbl + TASK_SP, TaskListVbl + 0x100);
    m68k_write_memory_32(TaskListVbl + 0x100, ORIG_SENTINEL);
    turn();
    for (long n = 1; orig_reg(M68K_REG_PC) != ORIG_SENTINEL; n++) {
        assert(n < 0x5E03L * 3 + 2);
        orig_run_task();
        RunTaskListVbl();
    }
    assert(diff_compare(stderr) == 0); /* the freed block's stack is masked */
    assert(rd32(TaskListVbl) == TaskListVbl); /* gone */
}

/* TaskImageSum ($52C2), from PlayGame between levels: a word of the image
   a turn, then the sum into its own block's +4 and out. Once as the image
   is, once with a word 4 more, so the sum is 4: the link it unlinks through
   is then 4 off, still in RAM. */
static void test_task_image_sum(void)
{
    for (int touched = 0; touched < 2; touched++) {
        load();
        if (touched)
            both16(0x1000, (uint16_t)(rd16(0x1000) + 4));
        spawn(TaskImageSum, 0x52C2, 0, 0x116, 0);
        m68k_write_memory_32(TaskListMain + TASK_SP, TaskListMain + 0x100);
        m68k_write_memory_32(TaskListMain + 0x100, ORIG_SENTINEL);
        long n = 0;
        for (; orig_reg(M68K_REG_PC) != ORIG_SENTINEL; n++) {
            assert(n < 0x635B + 2);
            orig_run_task();
            RunTaskListMain();
            assert(!CoreStopReason());
        }
        assert(n == 0x635B + 1);
        assert(diff_compare(stderr) == 0); /* the freed block's stack is masked */
        assert((rd32(TaskListMain) == TaskListMain) == !touched); /* gone, or unlinked through the wrong link */
    }
}

/* TaskHud: two rounds of its 6 draws as master1 has them, then the other
   branch of each: DEMO, level past $28, RECORD, PAUSED, the cheat, more
   than 6 lives, EXTRA letters. */
static void test_task_hud(void)
{
    load();
    spawn(TaskHud, 0xAED0, 0, 0x116, 0);
    for (int i = 0; i < 14; i++)
        turn();

    load();
    wr32(Player1 + 0x28, 1234567); /* 7 digits, 6 shown */
    wr16(Player1 + 0x44, 9);
    wr8(Player1 + 0xA, 0x15);
    wr8(Player2 + 0xC, 0xFF);
    wr16(Vars + 0x352C, 0x28);
    wr8(Paused, 0xFF);
    wr8(Vars + 0x1888, 0xFF);
    spawn(TaskHud, 0xAED0, 0, 0x116, 0);
    for (int i = 0; i < 14; i++)
        turn();
    both8(DemoMode, 0xFF);
    for (int i = 0; i < 14; i++)
        turn();
}

/* TaskMusic: its checksum and song 0, whose tracks end at once; then
   MusicOff on song 1, a new song from silence, and a fade (MusicTick held
   off by the tempo so song 2's notes don't start). */
static void test_task_music(void)
{
    load();
    spawn(TaskMusic, 0xF45A, 1, 0x116, 0);
    turn();
    turn();
    turn();
    both8(MusicOff, 0xFF), both16(Vars + 0x397C, 1);
    turn();
    both8(MusicOff, 0), both16(Vars + 0x397C, 2);
    both16(Vars + 0x366E, 0x7000);
    turn();
    both16(Vars + 0x397C, 3), both16(Vars + 0x366E, 0x7000);
    turn();
    both16(Vars + 0x3980, 1), both16(Vars + 0x366E, 0x7000);
    turn();
    assert(rd16(Vars + 0x397A) == 3); /* faded out, switched */
}

/* TaskMusic playing the title song (4): notes on the channels it wins,
   loops, release, transpose, tempo and instrument commands. */
static void test_music_notes(void)
{
    load();
    spawn(TaskMusic, 0xF45A, 1, 0x116, 0);
    turn();
    both8(MusicOff, 0), both16(Vars + 0x397C, 4);
    for (int i = 0; i < 80; i++)
        turn();
    assert(rd16(Vars + 0x397A) == 4 && paula.log_len > 100);
}

/* TaskMusic playing song 3, TaskFlowersAll's: its voice word commands
   ($11594..$115B8) as well. */
static void test_music_song3(void)
{
    load();
    spawn(TaskMusic, 0xF45A, 1, 0x116, 0);
    turn();
    both8(MusicOff, 0), both16(Vars + 0x397C, 3);
    for (int i = 0; i < 400; i++)
        turn();
    assert(rd16(Vars + 0x397A) == 3 && paula.log_len > 100);
}

/* TaskMusic playing song 6, the name entry's: its voice flag commands
   ($11576..$1158E, sne on the argument) as well. */
static void test_music_song6(void)
{
    load();
    spawn(TaskMusic, 0xF45A, 1, 0x116, 0);
    turn();
    both8(MusicOff, 0), both16(Vars + 0x397C, 6);
    for (int i = 0; i < 400; i++)
        turn();
    assert(rd16(Vars + 0x397A) == 6 && paula.log_len > 100);
}

/* Loop ends ($1153C) on a song 5 made up at $70000: two passes of a loop
   with a loop of two inside, so ends go back, pop, and go back again,
   then one end with no loop open, which ends the track. */
static void test_music_loop_end(void)
{
    static const uint8_t track[] = {0x80, 2, 0x30, 1, 0x80, 2, 0x31, 1, 0x81, 0, 0x81, 0, 0x81, 0, 0x30, 1};
    load();
    spawn(TaskMusic, 0xF45A, 1, 0x116, 0);
    turn();
    for (uint32_t i = 0; i < sizeof track; i++)
        both8(0x70000 + i, track[i]);
    both16(0x70100, 0x8200); /* end at once */
    both32(0xF518 + 5 * 16, 0x70000);
    for (uint32_t i = 1; i < 4; i++)
        both32(0xF518 + 5 * 16 + i * 4, 0x70100);
    both8(MusicOff, 0), both16(Vars + 0x397C, 5);
    for (int i = 0; i < 20; i++)
        turn();
    assert(rd16(Vars + 0x397A) == 5 && !rd8(Vars + 0x3672)); /* voice 0 ended */
}

/* Free memory full of $A5 on both sides, so what a routine leaves in a
   fresh block shows. */
static void dirty_free_memory(void)
{
    for (uint32_t n = rd32(0x1F508); n; n = rd32(n)) /* FreeListChip */
        for (uint32_t a = n + 8; a < n + rd32(n + 4); a++)
            both8(a, 0xA5);
}

static void queues_empty(void)
{
    both32(0x1F510 + 4, 0x1F510 + 0x1B0);
    both32(0x1F91A + 4, 0x1F91A + 0x1B0);
}

/* ScreenClear ($BBD6) as a task: waits for master1's queued clears, clears,
   queues one more and waits for TaskRender again. Then ScreenFill ($BBCA),
   the same with every bit set and ScreenCleared left alone. */
static void test_screen_clear(void)
{
    static void (*const fns[])(void) = {ScreenClear, ScreenFill};
    static const uint32_t entries[] = {0xBBD6, 0xBBCA};
    for (int i = 0; i < 2; i++) {
        load();
        Body = fns[i], Done = 0;
        for (uint32_t a = 0; a < 0x380 * 34; a++)
            wr8(rd32(Vars + 0x89C) + a, 0x5A);
        spawn(TaskBody, entries[i], 0, 0x116, 0);
        turn(); /* master1's queues still full */
        queues_empty();
        turn();
        turn();
        assert(!Done);
        queues_empty();
        turn();
        assert(Done && orig_reg(M68K_REG_PC) == ORIG_SENTINEL);
    }
}

/* GameOverScreen ($4D00) as a task: GAME OVER and Please Try Again, then
   after the last level GAME OVER alone, with a wrong Copylock key so
   CopylockKeyCheck adds to $149E(a6); then in a demo, nothing. */
static void test_game_over_screen(void)
{
    for (int i = 0; i < 3; i++) {
        load();
        if (i == 1) {
            wr16(LevelIndex, 0x28);
            wr32(SavedVec60, 0x12345678);
        }
        wr8(DemoMode, i == 2 ? 0xFF : 0);
        Body = GameOverScreen, Done = 0;
        spawn(TaskBody, 0x4D00, 0, 0x116, 0);
        int n = 0;
        for (; n < 400 && !Done; n++) {
            queues_empty();
            turn();
        }
        assert(Done && orig_reg(M68K_REG_PC) == ORIG_SENTINEL);
        assert(i == 2 ? n == 1 : n > 50);
    }
}

/* FadeIn ($BC66) of the title palette, tinted and darkened. */
static void test_fade_in(void)
{
    load();
    wr32(Vars + 0x350A, 0x4CA6);
    wr16(Vars + 0x3506, 0x30);
    wr16(Vars + 0x3508, 0x50);
    Body = FadeIn, Done = 0;
    spawn(TaskBody, 0xBC66, 0, 0x116, 0);
    for (int i = 0; i < 8 && !Done; i++)
        turn();
    assert(Done && orig_reg(M68K_REG_PC) == ORIG_SENTINEL);
}

/* PrintString ($C748): the title text, then a string cut short by fire. */
static void test_print_string(void)
{
    load();
    wr16(Vars + 0x18AA, 0);
    wr32(Vars + 0x18B8, 0x4C86);
    for (uint32_t a = 0; a < 4 * 0x1DC0; a++) /* a background for the shadows to cut */
        wr8(rd32(Vars + 0x18AC) + a, (uint8_t)(a * 13));
    diff_sync();
    m68k_set_reg(M68K_REG_A0, 0x4CC6);
    orig_call(0xC748);
    PrintString(0x4CC6);
    assert(diff_compare(stderr) == 0);

    /* every character, so each glyph's shadow bits get used */
    uint32_t all = 0x70000, at = all;
    for (uint8_t c = ' '; c < 0x7F; c++) {
        if ((c & 0xF) == 0)
            both8(at++, 0x80 | 0x20 | (uint8_t)(c >> 4)); /* next row */
        both8(at++, c);
    }
    both8(at, 0);
    m68k_set_reg(M68K_REG_A0, all);
    orig_call(0xC748);
    PrintString(all);
    assert(diff_compare(stderr) == 0);

    both8(Vars + 0x3523, 0xFF), both8(Vars + 0x351C, 0);
    both16(JoyPort1, 0x80), both8(FireReleased, 0x80);
    m68k_set_reg(M68K_REG_A0, 0x4CC6);
    orig_call(0xC748);
    PrintString(0x4CC6);
    assert(diff_compare(stderr) == 0);
    assert(!rd8(Vars + 0x3523));
}

#define ADF_LEN 901120

/* GameFlowLoad's banks ($4484..$44A6): refs, nothing to free, then 5 loads
   (DiskIo as the seam on both sides, 0 VBLs each), Unpack in place, the
   frames' masks, and banks 0 and 1 mirrored. */
static void test_bank_load(const uint8_t *adf)
{
    static InputFrame frames[2];
    static InputLoad loads[8];
    static InputLog log = {.frames = frames, .nframes = 2, .loads = loads, .nloads = 8};
    static InputSource src = {.log = &log};
    load();
    dirty_free_memory();
    src.next_load = 0;
    CoreAttachInput(&src);
    Frame = 1;
    diff_disk(adf);
    /* in the game this runs on TaskGameFlow's stack, deeper than the
       supervisor stack's mask: use a list head's masked +$E..+$111 */
    m68k_set_reg(M68K_REG_A7, TaskListMain + TASK_PRIO);
    static const uint16_t banks[] = {0, 1, 0x11, 0x12, 0x1A};
    for (size_t i = 0; i < sizeof banks / sizeof *banks; i++) {
        m68k_set_reg(M68K_REG_D0, banks[i]);
        orig_call(0xB426);
        BankRef(banks[i]);
    }
    orig_call(0xB464);
    BankFreeUnused();
    orig_call(0xB494);
    BankLoadPending();
    assert(!CoreStopReason());
    assert(src.next_load == 5 && Frame == 1);
    assert(diff_compare(stderr) == 0);
    diff_disk(NULL);
    CoreAttachInput(NULL);
}

/* TaskLoading ($4E4E) from master1's frame $458, its bank loaded: walks
   its animation through a loop or two, drawn into the list's queue (emptied
   each frame), then exits when $1414(a6) moves on. */
static void test_task_loading(void)
{
    assert(diff_load("work/ref/master1overlay/chip_458.bin", 0) == 0);
    spawn(TaskLoading, 0x4E4E, 1, 0x18C, 0);
    for (int i = 0; i < 300; i++) {
        queues_empty();
        turn();
    }
    assert(rd32(rd32(CopperListOther) + 4) != rd32(CopperListOther) + 0x1B0); /* it drew */
    /* the turn ($4E98) at each $2000th tick: walking off, right if mirrored, else left */
    for (int mirrored = 1; mirrored >= 0; mirrored--) {
        int16_t x = (int16_t)rd16(Blk + OBJ_X);
        both32(TickCount, rd32(TickCount) | 0x1FFF); /* turn() moves it onto the boundary */
        both8(Blk + OBJ_FLAGS, (uint8_t)((rd8(Blk + OBJ_FLAGS) & ~1) | mirrored));
        for (int i = 0; i < 40; i++) {
            queues_empty();
            turn();
        }
        assert(mirrored ? (int16_t)rd16(Blk + OBJ_X) > x : (int16_t)rd16(Blk + OBJ_X) < x);
    }
    both16(Vars + 0x1414, (uint16_t)(rd16(Vars + 0x1414) + 1));
    m68k_write_memory_32(TaskListVbl + TASK_SP, TaskListVbl + 0x100); /* where TaskExit switches to */
    m68k_write_memory_32(TaskListVbl + 0x100, ORIG_SENTINEL);
    orig_run_task();
    RunTaskListVbl();
    assert(orig_reg(M68K_REG_PC) == ORIG_SENTINEL && rd32(TaskListVbl) == TaskListVbl);
    assert(diff_compare(stderr) == 0);
}

/* BankFreeUnused ($B464) with bank 2 unreferred, at master1's frame $458:
   its frames' masks, then the bank. */
static void test_bank_free(void)
{
    assert(diff_load("work/ref/master1overlay/chip_458.bin", 0) == 0);
    assert(rd32(BankPtrs + 2 * 4));
    dirty_free_memory();
    both16(Vars + 0x151E + 2 * 2, 1);
    m68k_set_reg(M68K_REG_A7, TaskListMain + TASK_PRIO); /* masked, as in test_bank_load */
    m68k_set_reg(M68K_REG_D0, 2);
    orig_call(0xB432);
    BankUnref(2);
    orig_call(0xB464);
    BankFreeUnused();
    assert(!rd32(BankPtrs + 2 * 4));
    assert(diff_compare(stderr) == 0);
}

/* EnemyGoAlong ($93D4 left, $9398 right) on an object at $70000: at the
   screen edges, and between the edges with each mix of floor under it and
   floor a cell along, the row word in FloorMap. A turn returns with Z clear
   and sets the direction, state, flag and timer; a refusal sets Z. */
static void test_enemy_go_along(void)
{
    static const uint16_t rows[] = {0, 0xFFFF, 0x0010, 0x0008, 0x0020, 0x0028, 0x0018, 0x0030};
    static const int16_t xs[] = {0x10, 0x11, 0x40, 0x48, 0xEF, 0xF0};
    const uint32_t o = 0x70000;
    const int16_t y = 0x30;
    int refused = 0, turned = 0;
    for (int right = 0; right < 2; right++)
        for (size_t r = 0; r < sizeof rows / sizeof *rows; r++)
            for (size_t i = 0; i < sizeof xs / sizeof *xs; i++) {
                load();
                both16(FloorMap + ((y + 0xF) >> 4) * 2u, rows[r]);
                both16(o + OBJ_X, (uint16_t)xs[i]), both16(o + OBJ_Y, (uint16_t)y);
                both8(o + OBJ_FLAGS, right ? 0x80 : 0x81);
                both8(o + 0x13C, 3), both16(o + 0x134, 7), both16(o + 0x136, 9);
                m68k_set_reg(M68K_REG_A5, o);
                orig_call(right ? 0x9398 : 0x93D4);
                int orig_turned = !(orig_reg(M68K_REG_SR) & 4);
                CurrentTask = o;
                int turned_here = EnemyGoAlong(right);
                assert(!CoreStopReason());
                assert(diff_compare(stderr) == 0);
                assert(!turned_here == !orig_turned);
                turned += turned_here, refused += !turned_here;
            }
    assert(turned && refused);
}

#define CHIP524 "work/ref/master1overlay/chip_524.bin" /* in level 0 */

/* TaskSlideIn ($C116) in master1's level: 69 frames of the play area
   sliding left and the new screen cut in at the right, then the play area
   restored and SlideDone set; its TaskExit lands on the sentinel. */
static void test_task_slide_in(void)
{
    assert(diff_load(CHIP524, 0) == 0);
    spawn(TaskSlideIn, 0xC116, 1, 0x116, 0);
    both8(Vars + 0x3525, 0);
    m68k_write_memory_32(TaskListVbl + TASK_SP, TaskListVbl + 0x100);
    m68k_write_memory_32(TaskListVbl + 0x100, ORIG_SENTINEL);
    int n = 0;
    for (; orig_reg(M68K_REG_PC) != ORIG_SENTINEL; n++) {
        assert(n < 80);
        queues_empty();
        turn();
    }
    assert(n == 70 && rd8(Vars + 0x3525) && rd32(TaskListVbl) == TaskListVbl);
}

/* TaskScrollIn ($C06E) in master1's level: 61 frames of the play area
   scrolling down and the new screen's rows coming in at the top, then the
   play area restored and SlideDone set; its TaskExit lands on the sentinel. */
static void test_task_scroll_in(void)
{
    assert(diff_load(CHIP524, 0) == 0);
    spawn(TaskScrollIn, 0xC06E, 1, 0x116, 0);
    both8(Vars + 0x3525, 0);
    m68k_write_memory_32(TaskListVbl + TASK_SP, TaskListVbl + 0x100);
    m68k_write_memory_32(TaskListVbl + 0x100, ORIG_SENTINEL);
    int n = 0;
    for (; orig_reg(M68K_REG_PC) != ORIG_SENTINEL; n++) {
        assert(n < 80);
        queues_empty();
        turn();
    }
    assert(n == 62 && rd8(Vars + 0x3525) && rd32(TaskListVbl) == TaskListVbl);
}

/* One EnemyThink ($8398) case on an object at o, each side; n's bits pick
   the rest of its state, and the timer too unless timer >= 0. */
static void enemy_case(uint32_t o, uint8_t kind, int16_t x, int16_t y, uint16_t state, uint32_t n, int16_t px, int16_t py,
                       int timer)
{
    both32(o + OBJ_X, (uint32_t)x << 16), both32(o + OBJ_Y, (uint32_t)y << 16);
    both8(o + OBJ_FRAME, kind), both8(o + OBJ_KIND, kind == 0x14 ? 0xB : kind);
    both16(HurryOn, kind == 0x14 ? 0x00FF : 0);
    both8(o + OBJ_FLAGS, n & 1), both8(o + OBJ_ON_LIFT, 0);
    both16(o + 0x132, n & 2 ? 0x12 : 0xA); /* speed */
    both16(o + 0x134, state);
    both16(o + 0x136, timer >= 0 ? (uint16_t)timer : n & 4 ? 5 : 0); /* timer */
    both16(o + 0x13A, 0), both16(o + 0x138, n & 32 ? 9 : 1); /* wait, charge */
    both8(o + 0x13C, (uint8_t)(n >> 3 & 3));
    both32(o + 0x160, Player1);
    both8(Player1, 0xFF), both8(Player1 + P_HIT, 0xFF), both8(Player1 + P_DYING, 0);
    both16(Player1 + P_X, (uint16_t)px), both16(Player1 + P_Y, (uint16_t)py);
    both32(Vars + 0x189E, n & 8 ? (uint32_t)x << 16 | (uint16_t)y : 0);
    both16(Vars + 0x18A2, n & 16 ? 0xFFFF : 1);
    m68k_set_reg(M68K_REG_A5, o);
    orig_call(0x8398);
    CurrentTask = o;
    EnemyThink();
    assert(!CoreStopReason());
    assert(diff_compare(stderr) == 0);
}

/* EnemyThink ($8398) on an object at $70000 in master1's level: each kind,
   in states 0, 1, 2 and 6, its wait and charge timers out or not, at cell
   centres on three ladders and at two floor ends, with player 1 on it, beside it, ahead,
   behind, above and below, and for kind $D a shot on it half the time. */
static void test_enemy_think(void)
{
    static const uint8_t kinds[] = {1, 2, 3, 5, 7, 8, 9, 0xA, 0xB, 0xC, 0xD, 0xE, 0xF, 0x14}; /* $14: shown while the hurry is paused */
    static const uint16_t states[] = {0, 1, 2, 6};
    static const int16_t near[][2] = {{0, 0}, {0x18, 0}, {0x30, 0}, {-0x30, 0}, {0x70, 0}, {8, -0x20}, {-8, 0x20}};
    const uint32_t o = 0x70000;
    assert(diff_load(CHIP524, 0) == 0);
    both16(LevelIndex, 2); /* kind 2 looks from level 2 on */
    both16(FloorMap + 7 * 2, 0x0FF0); /* level 0's floors are all full width: two ends */
    both8(Player2 + P_HIT, 0);
    uint32_t seen = 0, n = 0;
    int ladders = 0, floors = 0;
    for (int16_t y = 0x10; y < 0xC0; y += 0x10)
        for (int16_t x = 0x18; x < 0xF0; x += 0x10) {
            uint16_t row = rd16(FloorMap + (uint32_t)((y + 0x10) >> 4) * 2);
            int floor = row >> (x >> 4) & 1 && (~row >> ((x >> 4) + 1) & 1 || ~row >> ((x >> 4) - 1) & 1); /* an end */
            int ladder = rd16(LadderMap + (uint32_t)((y + 0xF) >> 4) * 2) >> (x >> 4) & 1;
            if (ladder ? ladders == 3 : !floor)
                continue;
            ladder ? ladders++ : floors++;
            for (size_t k = 0; k < sizeof kinds; k++)
                for (size_t s = 0; s < 4; s++)
                    for (size_t p = 0; p < sizeof near / sizeof *near; p++, n++) {
                        enemy_case(o, kinds[k], x, y, states[s], n, (int16_t)(x + near[p][0]), (int16_t)(y + near[p][1]), -1);
                        seen |= 1u << rd16(o + 0x134);
                    }
        }
    assert(ladders == 3 && floors == 2 && seen == (1u << 0 | 1u << 1 | 1u << 2 | 1u << 6 | 1u << 7 | 1u << 8));

    /* kind $14 turning at a floor cell's centre, level with its player
       either side: it goes away ($944C) */
    for (int16_t px = 0x18; px <= 0x78; px += 0x60)
        for (uint32_t m = 9; m <= 41; m += 32)
            enemy_case(o, 0x14, 0x48, 0x60, 0, m, px, 0x60, -1);

    /* state 8, the charge ($89C0): each kind's branch, timers either side
       of its thresholds, mirrored or not, near a screen edge, with one
       enemy left or more; player 1 out of reach */
    static const uint8_t charging[] = {1, 3, 4, 6, 9, 0xA, 0xB, 0xC, 0xD, 0xE, 0x14};
    static const int timers[] = {0, 1, 7, 8, 0xF, 0x10, 0x11, 0x1F, 0x20, 0x31, 0x32, 0x46, 0x47, 0x50, 0x51, 0x70};
    for (size_t k = 0; k < sizeof charging; k++)
        for (size_t t = 0; t < sizeof timers / sizeof *timers; t++)
            for (uint32_t m = 0; m < 8; m++) {
                int16_t x = m & 4 ? 0xF4 : 0x48;
                both16(EnemiesLeft, m & 2 ? 1 : 5);
                enemy_case(o, charging[k], x, 0x60, 8, m & 3, (int16_t)(x - 0x70), 0x60, timers[t]);
            }

    /* state 0 on a lift ($840A): player 1 not above it, so it rides
       ($848A), kind $F walking on the spot; seeds either side of the 1 in
       128 that turns it round; player 1 above, so it walks on */
    both8(Lifts + 6, 0);
    static const uint32_t seeds[] = {0x10F2B4E5, 0x5A728879, 0x00000040, 0x80000000};
    for (size_t k = 0; k < sizeof kinds; k++)
        for (size_t s = 0; s < sizeof seeds / sizeof *seeds; s++)
            for (int16_t py = 0x20; py <= 0x80; py += 0x30) {
                both8(Lifts, 0xFF), both16(Lifts + 2, 0x4C), both16(Lifts + 4, 0x60 + 0x1A);
                both32(RandomSeed, seeds[s]);
                enemy_case(o, kinds[k], 0x48, 0x60, 0, (uint32_t)s, 0xA0, py, -1);
            }
}

/* A kind 2 attacking ($882E, level 9 on): with its timer at $20 it lets out
   an enemy ($96DA), one more left, path 1's bonus, 10 pixels to the side it
   faces, facing the other way; then 150 frames of the new one on the VBL
   list, dropping and walking off (one onto a ladder), each side mirrored. */
static void test_enemy_let_out(void)
{
    const uint32_t o = 0x70000;
    for (uint32_t m = 0; m < 2; m++) {
        assert(diff_load(CHIP524, 0) == 0);
        TaskListsInit();
        diff_sync();
        both16(LevelIndex, 9), both16(EnemiesLeft, 2), both8(DemoMode, 0);
        both32(o + OBJ_WATCH, EnemyEpoch), both16(o + OBJ_WATCHED, rd16(EnemyEpoch));
        enemy_case(o, 2, 0x48, 0x60, 7, m, 0xC8, 0x20, 0x21);
        uint32_t b = rd32(TaskListVbl) & 0x7FFFF;
        assert(b != TaskListVbl && rd16(EnemiesLeft) == 3 && rd32(b + 0x158) == 0x9E9C);
        int n = 0;
        for (; n < 150 && rd32(TaskListVbl) != TaskListVbl; n++) {
            both32(TickCount, rd32(TickCount) + 1);
            orig_call(0x5112);
            RunTaskListVbl();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
        }
        assert(n == 150 && rd16(b + 0x134) <= 2); /* out of the drop: walking or climbing */
    }
}

/* A kind 8 attacking ($887A, level 14 on): from its timer at $64, flapping
   on the spot, then swooping, pulled up or down ($16C) and back from $10
   left, at most a pixel a frame, half a pixel a frame the way it faces;
   then it walks. Up and down, each side mirrored. */
static void test_enemy_swoop(void)
{
    const uint32_t o = 0x70000;
    for (uint32_t m = 0; m < 4; m++) {
        assert(diff_load(CHIP524, 0) == 0);
        both32(o + 0x16C, m & 2 ? 0xFFFFF000u : 0x1000), both32(o + OBJ_DY, 0);
        enemy_case(o, 8, 0x80, 0x60, 7, m & 1, 0x10, 0x10, 0x64);
        int n = 0, moved = 0;
        for (; n < 0x70 && rd16(o + 0x134) == 7; n++) {
            uint32_t y = rd32(o + OBJ_Y);
            m68k_set_reg(M68K_REG_A5, o);
            orig_call(0x8398);
            CurrentTask = o;
            EnemyThink();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
            moved += rd32(o + OBJ_Y) != y;
        }
        assert(n == 0x64 && moved > 0x40);
    }
}

/* The tasks on the VBL list. */
static int vbl_tasks(void)
{
    int n = 0;
    for (uint32_t t = rd32(TaskListVbl); t != TaskListVbl && n < 100; t = rd32(t))
        n++;
    return n;
}

/* A kind $A attacking ($8942, level 15 on) on a floor: from its timer at $12
   it shoots at $10, 8 and 0, each shot ($95CC) straight up off the top of
   the screen; player 1 above it dies, beside it doesn't. Each side mirrored. */
static void test_enemy_shot_up(void)
{
    const uint32_t o = 0x70000;
    for (uint32_t m = 0; m < 4; m++) {
        assert(diff_load(CHIP524, 0) == 0);
        TaskListsInit();
        diff_sync();
        both8(DemoMode, 0), both8(Player2 + P_HIT, 0);
        both32(o + OBJ_WATCH, EnemyEpoch), both16(o + OBJ_WATCHED, rd16(EnemyEpoch));
        int16_t x = 0x18, y = 0x30;
        while (!(rd16(FloorMap + (uint32_t)((y + 0x10) >> 4) * 2) >> (x >> 4) & 1))
            x = (int16_t)(x + 0x10);
        enemy_case(o, 0xA, x, y, 7, m & 1, m & 2 ? x : (int16_t)(x + 0x60), (int16_t)(y - 0x20), 0x12);
        int n = 0, shots = 0;
        for (; n < 150 && (rd16(o + 0x134) == 7 || rd32(TaskListVbl) != TaskListVbl); n++) {
            if (rd16(o + 0x134) == 7) {
                int before = vbl_tasks();
                m68k_set_reg(M68K_REG_A7, TaskListMain + TASK_PRIO); /* masked, as in test_bank_load */
                m68k_set_reg(M68K_REG_A5, o);
                orig_call(0x8398);
                CurrentTask = o;
                EnemyThink();
                shots += vbl_tasks() > before;
            }
            both32(TickCount, rd32(TickCount) + 1);
            orig_call(0x5112);
            RunTaskListVbl();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
        }
        assert(n < 150 && shots == 3 && !rd8(Player1 + P_DYING) == !(m & 2));
    }
}

/* A kind $D attacking ($88C8, LevelIndex 25 on, master12's $4011) on a
   floor: at $66 it throws its boomerang ($9622), out the way it faces and
   back over $64 frames, Shot following it and cleared at the end; player 1
   ahead dies, far behind doesn't. Each side mirrored. */
static void test_enemy_boomerang(void)
{
    const uint32_t o = 0x70000;
    if (diff_load("work/ref/master12/chip_4011.bin", 0)) {
        puts("skip: boomerang, no work/ref/master12");
        return;
    }
    for (uint32_t m = 0; m < 4; m++) {
        assert(diff_load("work/ref/master12/chip_4011.bin", 0) == 0);
        TaskListsInit();
        diff_sync();
        both8(DemoMode, 0), both8(Player2 + P_HIT, 0);
        both32(o + OBJ_WATCH, EnemyEpoch), both16(o + OBJ_WATCHED, rd16(EnemyEpoch));
        int16_t x = 0x58, y = 0x30;
        while (!(rd16(FloorMap + (uint32_t)((y + 0x10) >> 4) * 2) >> (x >> 4) & 1))
            y = (int16_t)(y + 0x10);
        int16_t ahead = m & 1 ? 0x30 : -0x30;
        enemy_case(o, 0xD, x, y, 7, m & 1, (int16_t)(x + (m & 2 ? ahead : -2 * ahead)), (int16_t)(y - 8), 0x68);
        int n = 0, shots = 0, shot_seen = 0;
        for (; n < 200 && (rd16(o + 0x134) == 7 || rd32(TaskListVbl) != TaskListVbl); n++) {
            if (rd16(o + 0x134) == 7) {
                int before = vbl_tasks();
                m68k_set_reg(M68K_REG_A7, TaskListMain + TASK_PRIO); /* masked, as in test_bank_load */
                m68k_set_reg(M68K_REG_A5, o);
                orig_call(0x8398);
                CurrentTask = o;
                EnemyThink();
                shots += vbl_tasks() > before;
            }
            both32(TickCount, rd32(TickCount) + 1);
            orig_call(0x5112);
            RunTaskListVbl();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
            shot_seen |= rd32(Shot) != 0;
        }
        assert(n < 200 && shots == 1 && shot_seen && !rd32(Shot) && !rd8(Player1 + P_DYING) == !(m & 2));
    }
}

/* PlayerTerrain ($ACB0) on an object at $70000 in master1's level: each
   direction byte, along five rows, at heights through a cell. */
static void test_player_terrain(void)
{
    const uint32_t o = 0x70000;
    assert(diff_load(CHIP524, 0) == 0);
    both8(o + OBJ_ON_LIFT, 0);
    int changed = 0;
    for (int16_t row = 0x30; row < 0xC0; row += 0x20)
        for (int16_t dy = 0; dy < 0x10; dy += 3)
            for (int16_t x = 0; x < 0x100; x += 5) {
                both16(o + OBJ_X, (uint16_t)x), both16(o + OBJ_Y, (uint16_t)(row + dy));
                for (uint8_t in = 0; in < 0x20; in++) {
                    m68k_set_reg(M68K_REG_A5, o);
                    m68k_set_reg(M68K_REG_D7, in);
                    orig_call(0xACB0);
                    CurrentTask = o;
                    uint8_t got = PlayerTerrain(in);
                    assert(!CoreStopReason());
                    assert(got == (uint8_t)orig_reg(M68K_REG_D7));
                    changed += got != in;
                }
            }
    /* off either edge, the column past 15: the floor bit from d3's upper
       half, LeftD3's (master8's $5FCD at x $FFF7) */
    static const int16_t edges[] = {-0x10, -9, -1, 0x100, 0x105, 0x10F};
    static const uint32_t d3s[] = {0, 0xFFFFFFFFu, 0x80010000u};
    int walls = 0, open = 0;
    for (size_t e = 0; e < sizeof edges / sizeof *edges; e++)
        for (size_t d = 0; d < sizeof d3s / sizeof *d3s; d++)
            for (int16_t row = 0x30; row < 0xC0; row += 0x20) {
                both16(o + OBJ_X, (uint16_t)edges[e]), both16(o + OBJ_Y, (uint16_t)row);
                for (uint8_t in = 0; in < 0x20; in++) {
                    m68k_set_reg(M68K_REG_A5, o);
                    m68k_set_reg(M68K_REG_D7, in);
                    m68k_set_reg(M68K_REG_D3, d3s[d]);
                    orig_call(0xACB0);
                    CurrentTask = o;
                    LeftD3 = d3s[d];
                    uint8_t got = PlayerTerrain(in);
                    assert(!CoreStopReason());
                    assert(got == (uint8_t)orig_reg(M68K_REG_D7));
                    walls += got != in && in & 0xA; /* left or right */
                    open += got == in && in & 0xA;
                }
            }
    assert(changed && walls && open && diff_compare(stderr) == 0);
}

/* PlayerTouching ($8EF0), PlayerNear ($8F2E) and PlayerHolding ($8D90) on
   an object at $70000, a $C x $18 box (d0, d1): each player in or out, hit-able
   and its rod out or not, at offsets in, on and past the box's edges. The
   original answers in d7 and leaves a4 on the player it stopped at. */
static void test_player_checks(void)
{
    static const uint32_t entries[] = {0x8EF0, 0x8F2E, 0x8D90};
    static uint32_t (*const fns[])(uint16_t, uint16_t) = {PlayerTouching, PlayerNear, PlayerHolding};
    static const int16_t offs[] = {-0x20, -0x18, -0x17, -0xC, -0xB, 0, 0xB, 0xC, 0x17, 0x18};
    const size_t n = sizeof offs / sizeof *offs;
    const uint32_t o = 0x70000;
    int found[3] = {0}, none = 0;
    assert(diff_load(CHIP524, 0) == 0);
    both16(o + OBJ_X, 0x80), both16(o + OBJ_Y, 0x60);
    for (int f = 0; f < 3; f++)
        for (unsigned flags = 0; flags < 16; flags++)
            for (size_t i = 0; i < n; i++)
                for (size_t j = 0; j < n; j++) {
                    /* player 1 at (i, j), player 2 at (j, i) */
                    for (int k = 0; k < 2; k++) {
                        uint32_t p = k ? Player2 : Player1;
                        uint16_t x = (uint16_t)(0x80 + offs[k ? j : i]), y = (uint16_t)(0x60 + offs[k ? i : j]);
                        int armed = flags >> (k + 2) & 1;
                        both8(p, flags >> k & 1 ? 0xFF : 0);
                        both8(p + P_HIT, armed ? 0xFF : 0);
                        both16(p + P_X, x), both16(p + P_Y, y);
                        both32(p + P_HOLD, armed ? (uint32_t)x << 16 | y : 0);
                    }
                    m68k_set_reg(M68K_REG_A5, o);
                    m68k_set_reg(M68K_REG_D0, 0xC);
                    m68k_set_reg(M68K_REG_D1, 0x18);
                    orig_call(entries[f]);
                    CurrentTask = o;
                    LeftA4 = 0;
                    uint32_t got = fns[f](0xC, 0x18);
                    assert(!CoreStopReason());
                    assert(diff_compare(stderr) == 0);
                    assert(!got == !orig_reg(M68K_REG_D7));
                    assert(LeftA4 == orig_reg(M68K_REG_A4));
                    assert(!got || got == LeftA4);
                    found[f] += got != 0, none += !got;
                }
    assert(found[0] && found[1] && found[2] && none);
}

/* ObjectOnLift ($8C04) on an object at $70000: each lift in use or not,
   its top on, near and past the object's feet and across, and the same
   with the lift's top at the top of the screen. Nonzero d0 on the original. */
static void test_object_on_lift(void)
{
    static const int16_t dys[] = {-6, -5, -4, 0, 4, 5, 6};
    static const int16_t dxs[] = {-0xA, -9, 0, 9, 0xA};
    const uint32_t o = 0x70000;
    int on = 0, off = 0;
    assert(diff_load(CHIP524, 0) == 0);
    for (unsigned use = 0; use < 4; use++)
        for (int16_t y = -0x10; y <= 0x60; y += 0x70)
            for (size_t i = 0; i < sizeof dys / sizeof *dys; i++)
                for (size_t j = 0; j < sizeof dxs / sizeof *dxs; j++) {
                    both16(o + OBJ_X, 0x80), both16(o + OBJ_Y, (uint16_t)y), both8(o + OBJ_ON_LIFT, 0x55);
                    both8(Lifts, use & 1 ? 0xFF : 0);
                    both16(Lifts + 2, (uint16_t)(0x80 + dxs[j])), both16(Lifts + 4, (uint16_t)(y + 0x18 + dys[i]));
                    both8(Lifts + 6, use & 2 ? 0xFF : 0);
                    both16(Lifts + 8, (uint16_t)(0x80 - dxs[j])), both16(Lifts + 10, (uint16_t)(y + 0x18 - dys[i]));
                    m68k_set_reg(M68K_REG_A5, o);
                    orig_call(0x8C04);
                    CurrentTask = o;
                    int got = ObjectOnLift();
                    assert(!CoreStopReason());
                    assert(diff_compare(stderr) == 0);
                    assert(!got == !orig_reg(M68K_REG_D0));
                    on += got, off += !got;
                }
    assert(on && off);
}

/* PrintNumber ($C73C) for values of every width in widths 1 to 7, each
   followed by PrintSpace ($C76A). */
static void test_print_number(void)
{
    static const uint32_t values[] = {0, 7, 42, 1234, 99999, 1234567, 9999999, 12345678};
    load();
    both16(PrintDelay, 0);
    both32(PrintColours, 0x4C86);
    for (uint16_t digits = 1; digits <= 7; digits++)
        for (size_t i = 0; i < sizeof values / sizeof *values; i++) {
            both16(PrintCol, 1), both16(PrintRow, (uint16_t)(digits * 2));
            m68k_set_reg(M68K_REG_D0, values[i]);
            m68k_set_reg(M68K_REG_D1, digits);
            orig_call(0xC73C);
            PrintNumber(values[i], digits);
            orig_call(0xC76A);
            PrintSpace();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
        }
}

/* ScrollDownFrom ($C0B4): 1, 8 and $DF rows from a patterned source into
   the list being drawn, the shown list's play area under them. */
static void test_scroll_down_from(void)
{
    static const uint16_t rows[] = {1, 8, 0xDF};
    const uint32_t src = 0x70000;
    load();
    for (uint32_t a = 0; a < 4 * 0x1DC0; a++)
        both8(src + a, (uint8_t)(a * 7 + 3));
    for (size_t i = 0; i < sizeof rows / sizeof *rows; i++) {
        m68k_set_reg(M68K_REG_D0, rows[i]);
        m68k_set_reg(M68K_REG_A0, src);
        orig_call(0xC0B4);
        ScrollDownFrom(rows[i], src);
        assert(!CoreStopReason());
        assert(diff_compare(stderr) == 0);
    }
}

/* Ticket 02's flows run several tasks, some spawned on the way, so these
   tests run both schedulers: each side's own RunTaskListVbl and
   RunTaskListMain passes over the same lists. Loads take no frames. */

static InputFrame NoFrames[2];
static InputLoad NoLoads[64];
static InputLog NoLog = {.frames = NoFrames, .nframes = 2, .loads = NoLoads, .nloads = 64};
static InputSource NoTime = {.log = &NoLog};

static void disk_instant(const uint8_t *adf)
{
    NoTime.next_load = 0;
    CoreAttachInput(&NoTime);
    Frame = 1; /* every load is logged at frame 0 with 0 VBLs */
    diff_disk(adf);
}

static void disk_off(void)
{
    diff_disk(NULL);
    CoreAttachInput(NULL);
}

/* PlayerLadderBuild ($AC20) for player 1's object at $70000 on a floor in
   master1's level, with up and with down, then the ladder piece's VBL task
   ($A6F4, $A6EE) for 16 frames: drawn into LadderMap, its sound, its
   animation. Down from low on the screen builds nothing, and a piece
   whose cell below is a ladder already goes at once ($A794). */
static void test_player_ladder_build(void)
{
    static const struct { uint8_t in; int16_t y; int spawns, taken; } cases[] = {
        {1, 0x60, 1, 0}, {4, 0x60, 1, 0}, {4, 0xA0, 0, 0}, {1, 0x60, 1, 1}};
    const uint32_t o = 0x70000;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        assert(diff_load(CHIP524, 0) == 0);
        TaskListsInit();
        diff_sync();
        orig_call(0x517C); /* TaskListsInit */
        int16_t y = cases[i].y;
        both32(o + OBJ_RECORD, Player1), both8(Player1 + P_BUSY, 0);
        both16(o + OBJ_X, 0x40), both16(o + OBJ_Y, (uint16_t)y);
        both16(FloorMap + (uint32_t)((y + 0x10) >> 4) * 2, 1u << 4);
        if (cases[i].taken) /* the piece goes at y - 8: its row's next */
            both16(LadderMap + (uint32_t)((y - 8) >> 4) * 2 + 2, 1u << 4);
        m68k_set_reg(M68K_REG_A5, o), m68k_set_reg(M68K_REG_A4, Player1);
        m68k_set_reg(M68K_REG_D7, cases[i].in);
        m68k_set_reg(M68K_REG_A7, TaskListMain + TASK_PRIO); /* masked, as in test_bank_load */
        orig_call(0xAC20);
        CurrentTask = o;
        PlayerLadderBuild(cases[i].in);
        assert(!CoreStopReason());
        assert(diff_compare(stderr) == 0);
        assert((rd32(TaskListVbl) != TaskListVbl) == cases[i].spawns);
        for (int n = 0; n < 16; n++) {
            both32(TickCount, rd32(TickCount) + 1);
            orig_call(0x5112);
            RunTaskListVbl();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
        }
    }
}

/* SpriteDraw ($C292) in the play area: a 32x16 frame at $70000 (its mask at
   $71000), its 4 planes blitted onto a list at $60000, clipped at each edge,
   the top too, and once wholly above; with the bottom at $E0 and at the boss
   stage's $D0 ($551E), which cuts $C8 and $D8. */
static void test_sprite_draw(void)
{
    static const int16_t at[][2] = {{8, 3}, {7, -5}, {-4, -1}, {0xF8, 0xD8}, {0x41, -0xF}, {0x20, -0x10}, {0x40, 0xC8}};
    const uint32_t f = 0x70000, list = 0x6F000;
    for (int16_t bottom = 0xE0; bottom >= 0xD0; bottom -= 0x10)
    for (size_t i = 0; i < sizeof at / sizeof *at; i++) {
        load();
        both16(f, 0x20), both16(f + 2, 0x10), both16(f + 4, 0), both16(f + 6, 0);
        both32(f + 8, 0x71000);
        both16(f + 0x10, 2), both16(f + 0x12, 0x40), both16(f + 0x14, 0);
        for (uint32_t a = 0; a < 0x100; a += 2) {
            both16(f + 0x16 + a, (uint16_t)(a * 0x0101 ^ 0x5A3C));
            both16(0x71000 + a, (uint16_t)(a & 4 ? 0xFF0F : 0x0FF0));
        }
        both32(list, 0x60000), both32(list + 4, list + 0x10);
        diff_sync();
        m68k_set_reg(M68K_REG_A0, f), m68k_set_reg(M68K_REG_A1, list);
        m68k_set_reg(M68K_REG_D0, (uint16_t)at[i][0]), m68k_set_reg(M68K_REG_D1, (uint16_t)at[i][1]);
        m68k_set_reg(M68K_REG_D2, 0), m68k_set_reg(M68K_REG_D3, 0xFFFF0000u | (uint16_t)bottom);
        m68k_set_reg(M68K_REG_D4, 0), m68k_set_reg(M68K_REG_D5, 0x100);
        orig_call(0xC292);
        LeftD3 = 0xFFFF0000u;
        SpriteDraw(f, at[i][0], at[i][1], bottom, list);
        assert(!CoreStopReason());
        assert(diff_compare(stderr) == 0);
        assert(LeftD3 >> 16 == orig_reg(M68K_REG_D3) >> 16); /* cleared only by a blit, as PlayerTerrain reads it */
    }
}

/* PlaySfx ($DC38) from an object at $70000 in master1's level, on either
   side of the screen, then its VBL task a frame at a time until it ends:
   effects 0 (the rod, $DCD4), 1 (a smash, $DF08), 3 (a fall, $E2E6), 5 (the
   last smash, $E46A), 6 (a bonus out, $E50C), 7 (a bounce, $E762), 8 (a
   blast, $E7D6), $A (one taken, $E5CE), $B (path 4's rebound, $E572), $C (a boss hit, $E648) and $D (a lift
   shot, $E7A0). */
static void test_sfx(void)
{
    static const struct { uint16_t n; int frames; } fx[] = {{0, 13}, {1, 14}, {3, 13}, {5, 16}, {6, 8}, {7, 9}, {8, 51}, {0xA, 25}, {0xB, 9}, {0xC, 28}, {0xD, 13}}; /* the steps, then SfxEnd */
    for (size_t e = 0; e < sizeof fx / sizeof *fx; e++)
    for (uint16_t x = 0x40; x <= 0xC0; x += 0x80) {
        assert(diff_load(CHIP524, 0) == 0);
        TaskListsInit();
        diff_sync();
        orig_call(0x517C); /* TaskListsInit */
        both8(DemoMode, 0);
        both16(0x70000 + OBJ_X, x);
        m68k_set_reg(M68K_REG_A5, 0x70000);
        m68k_set_reg(M68K_REG_D1, fx[e].n);
        m68k_set_reg(M68K_REG_A7, TaskListMain + TASK_PRIO); /* masked, as in test_bank_load */
        orig_call(0xDC38);
        CurrentTask = 0x70000;
        PlaySfx(fx[e].n);
        assert(rd32(TaskListVbl) != TaskListVbl);
        assert(diff_compare(stderr) == 0);
        int n = 0;
        for (; n < 60 && rd32(TaskListVbl) != TaskListVbl; n++) {
            both32(TickCount, rd32(TickCount) + 1);
            orig_call(0x5112);
            RunTaskListVbl();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
        }
        assert(n == fx[e].frames);
    }
}

/* fn on the port, and on Musashi a task that runs "moveq #d0,d0; jmp
   entry" from +$122 of its block and idles at +$11C (jsr Yield; bra.s)
   when entry returns. +$116 is left for a task's argument (TaskPlayer's
   record). Call diff_sync() and orig_entries() after the last. */
#define MAX_BOTH 6
static uint32_t BothBlk[MAX_BOTH];
static int NBoth;

static uint32_t spawn_both(TaskFn fn, uint32_t entry, int vbl, int16_t prio, uint8_t d0)
{
    uint32_t b = vbl ? SpawnTaskVbl(prio, 0x130, fn) : SpawnTaskMain(prio, 0x130, fn);
    assert(b && NBoth < MAX_BOTH);
    wr32(b + 0x11C, 0x4EB85122), wr16(b + 0x120, 0x60FA);
    wr16(b + 0x122, (uint16_t)(0x7000 | d0)), wr16(b + 0x124, 0x4EF9), wr32(b + 0x126, entry);
    return BothBlk[NBoth++] = b;
}

/* Musashi's tasks start at their stubs and return into their idle loops. */
static void orig_entries(void)
{
    for (int i = 0; i < NBoth; i++) {
        uint32_t b = BothBlk[i];
        m68k_write_memory_32(b + TASK_SP, b + 0x10A);
        m68k_write_memory_32(b + 0x10A, b + 0x122);
        m68k_write_memory_32(b + 0x10E, b + 0x11C);
    }
    NBoth = 0;
}

/* A frame as the oracle runs it, less VblHandler's own work: the tick, a
   VBL pass, then main passes, each side's scheduler on its own RAM. */
static void frame_both(int passes)
{
    both32(TickCount, rd32(TickCount) + 1);
    orig_call(0x5112);
    RunTaskListVbl();
    for (int i = 0; i < passes; i++) {
        orig_call(0x510A);
        RunTaskListMain();
    }
    if (CoreStopReason())
        fprintf(stderr, "core stopped: %s\n", CoreStopReason());
    assert(!CoreStopReason());
    assert(diff_compare(stderr) == 0);
}

/* An object task on the VBL list of both sides, alone: the port's fn, and
   on Musashi entry, parked as if it had yielded into it. */
static uint32_t spawn_obj_both(TaskFn fn, uint32_t entry)
{
    TaskListsInit();
    uint32_t b = SpawnTaskVbl(0, 0x18C, fn);
    assert(b);
    diff_sync();
    m68k_write_memory_32(b + TASK_SP, b + TASK_PRIO - 8);
    m68k_write_memory_32(b + TASK_PRIO - 8, entry);
    return b;
}

/* A boss of kind $16 ($7B3A, from TaskEnemy) alone on the VBL list in
   master8's boss stage at $7081 (its bank, map and second screen in), each
   side, player 1 below it and player 2 above: in from the side, still in
   the screen (ObjectVanish), moving a row up and down into a free slot,
   letting out minions ($7EBA) that arc out, walk, hop and are knocked away
   by the rod; from frame 300 a rod tip on it three frames in every 40 (the
   flash, sound $C, 200 points, knocked back, ObjectReappear), until the
   ninth hit (1000) and it backs off and ends. */
static void test_boss16(void)
{
    for (uint32_t m = 0; m < 2; m++) {
        assert(diff_load("work/ref/master8/chip_7081.bin", 0) == 0);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        uint32_t b = SpawnTaskVbl(0, 0x18C, TaskEnemy);
        diff_sync();
        orig_entries();
        m68k_write_memory_32(b + TASK_SP, b + TASK_PRIO - 8); /* as spawn_obj_both */
        m68k_write_memory_32(b + TASK_PRIO - 8, 0x82BE);
        both8(InGame, 0xFF), both8(BossStageOn, 0xFF), both8(DemoMode, 0);
        both16(EnemiesLeft, 1), both16(Vars + 0x15D8, 0), both8(Vars + 0x188C, 0);
        both8(Vars + 0x1890, m ? 0x20 : 0x02); /* only its own slot taken */
        both8(b + OBJ_FRAME, 0x16), both8(b + OBJ_FRAME + 1, 0), both8(b + OBJ_FLAGS, (uint8_t)m);
        both16(b + OBJ_X, m ? 0x40 : 0xC0), both16(b + OBJ_Y, 0x68);
        both32(b + OBJ_ANIM, 0), both32(b + OBJ_ANIM_START, 0), both32(b + OBJ_PARENT, 0), both32(b + OBJ_CHILDREN, 0);
        for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN) /* 1 below it, 2 above */
            both8(p, 0xFF), both8(p + P_HIT, 0xFF), both8(p + P_DYING, 0), both32(p + P_HOLD, 0), both32(p + P_CARRY, 0),
                both16(p + P_X, 0x80), both16(p + P_Y, p == Player1 ? 0xA8 : 0x20);
        int n = 0, hits = 0, moved = 0, minions = 0;
        for (; n < 3000 && rd16(EnemiesLeft); n++) {
            moved |= rd16(b + 0x134) == 1 ? 1 : rd16(b + 0x134) == 2 ? 2 : 0; /* up, down */
            minions |= rd16(Vars + 0x15D8) != 0;
            int hold = n >= 300 && n % 40 < 3;
            both32(Player1 + P_HOLD, hold ? (uint32_t)rd16(b + OBJ_X) << 16 | rd16(b + OBJ_Y) : 0);
            uint16_t e = rd16(b + 0x140);
            frame_both(0);
            hits += rd16(b + 0x140) == (uint16_t)(e - 1);
        }
        assert(n < 3000 && hits == 9 && moved == 3 && minions);
        for (int i = 0; i < 600; i++) /* the minions, popups and sounds run out */
            frame_both(0);
    }
}

/* A boss of kind $17 ($76CC, from TaskEnemy) alone on the VBL list in
   master11's boss stage at $78E6 (its bank, map and second screen in),
   player 1 on the floor: up from below at one of four columns, its part
   beside it or one each side in the middle ($792A), the spout over it
   ($7A28) letting out kind $17 minions that fall, hop, walk and are knocked
   away; down again and up elsewhere. A rod tip on a part two frames in
   every 16 (the flash, sound $C, the part's anim) until the twentieth hit,
   then it shakes, sinks and ends. Each seed gives other columns; across
   them it rises in the middle and sinks early at least once. */
static void test_boss17(void)
{
    int middle = 0, states = 0;
    if (diff_load("work/ref/master11/chip_78E6.bin", 0)) {
        puts("skip: boss17, no work/ref/master11");
        return;
    }
    for (uint32_t seed = 0; seed < 4; seed++) {
        assert(diff_load("work/ref/master11/chip_78E6.bin", 0) == 0);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        uint32_t b = SpawnTaskVbl(0, 0x18C, TaskEnemy);
        diff_sync();
        orig_entries();
        m68k_write_memory_32(b + TASK_SP, b + TASK_PRIO - 8); /* as spawn_obj_both */
        m68k_write_memory_32(b + TASK_PRIO - 8, 0x82BE);
        both8(InGame, 0xFF), both8(BossStageOn, 0xFF), both8(DemoMode, 0);
        both16(EnemiesLeft, 1), both16(Vars + 0x15D8, 0), both8(Vars + 0x188C, 0);
        both32(RandomSeed, 0x12345678u * (seed + 1));
        both8(b + OBJ_FRAME, 0x17), both8(b + OBJ_FRAME + 1, 0), both8(b + OBJ_FLAGS, 0);
        both16(b + OBJ_X, 0xA0), both16(b + OBJ_Y, 0xA0);
        both32(b + OBJ_ANIM, 0), both32(b + OBJ_ANIM_START, 0), both32(b + OBJ_PARENT, 0), both32(b + OBJ_CHILDREN, 0);
        for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
            both8(p, p == Player1 ? 0xFF : 0), both8(p + P_HIT, 0xFF), both8(p + P_DYING, 0), both32(p + P_HOLD, 0),
                both32(p + P_CARRY, 0), both16(p + P_X, 0x80), both16(p + P_Y, 0xC8);
        int n = 0, hits = 0, minions = 0;
        for (; n < 8000 && rd16(EnemiesLeft); n++) {
            uint16_t s = rd16(b + 0x134);
            states |= s == 1 ? 1 : s == 2 ? 2 : s == 9 ? 4 : 0;
            middle |= rd8(Vars + 0x1891) != 0;
            minions |= rd16(Vars + 0x15D8) != 0;
            int16_t off = rd8(Vars + 0x1891) ? 0x29 : rd8(b + OBJ_FLAGS) & 1 ? 0x30 : -0x30;
            int hold = s == 0xB && n % 16 < 2;
            both32(Player1 + P_HOLD, hold ? (uint32_t)(uint16_t)(rd16(b + OBJ_X) + off) << 16 | rd16(b + OBJ_Y) : 0);
            both8(Player1 + P_DYING, 0);
            uint16_t e = rd16(b + 0x140);
            frame_both(0);
            if (e <= 0x14 && rd16(b + 0x140) < e) /* $14 once set; both parts can be hit in one frame */
                hits += e - rd16(b + 0x140);
        }
        assert(n < 8000 && hits == 20 && (states & 5) == 5 && minions);
        for (int i = 0; i < 600; i++) /* the minions, flashes and sounds run out */
            frame_both(0);
    }
    assert(middle && states == 7);
}

/* A boss of kind $18 ($70AC, from TaskEnemy) alone on the VBL list in
   master13's boss stage at $4395 (its bank, map and second screen in),
   player 1 on the floor: in from the top, its arms, eye parts and mouth
   with it ($745E, $754A, $75D0, $74A6); it swings, rises and falls,
   hovers and drops to the floor with a quake ($B990), and its mouth lets
   out kind $18 minions. From frame $600 a rod tip on it two frames in every
   16 until the thirtieth hit; then it rises, falls off the bottom with
   another quake and ends, the level over. Each seed gives other paths. */
static void test_boss18(void)
{
    int states = 0;
    if (diff_load("work/ref/master13/chip_4395.bin", 0)) {
        puts("skip: boss18, no work/ref/master13");
        return;
    }
    for (uint32_t seed = 0; seed < 4; seed++) {
        assert(diff_load("work/ref/master13/chip_4395.bin", 0) == 0);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        uint32_t b = SpawnTaskVbl(0, 0x18C, TaskEnemy);
        diff_sync();
        orig_entries();
        m68k_write_memory_32(b + TASK_SP, b + TASK_PRIO - 8); /* as spawn_obj_both */
        m68k_write_memory_32(b + TASK_PRIO - 8, 0x82BE);
        both8(InGame, 0xFF), both8(BossStageOn, 0xFF), both8(DemoMode, 0), both8(FrameSkip, 0);
        both16(EnemiesLeft, 1), both16(Vars + 0x15D8, 0), both8(Vars + 0x188C, 0), both8(LevelOver, 0);
        both32(RandomSeed, 0x12345678u * (seed + 1));
        both8(b + OBJ_FRAME, 0x18), both8(b + OBJ_FRAME + 1, 0), both8(b + OBJ_FLAGS, 0);
        both16(b + OBJ_X, 0xA0), both16(b + OBJ_Y, 0xA0);
        both32(b + OBJ_ANIM, 0), both32(b + OBJ_ANIM_START, 0), both32(b + OBJ_PARENT, 0), both32(b + OBJ_CHILDREN, 0);
        for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
            both8(p, p == Player1 ? 0xFF : 0), both8(p + P_HIT, 0xFF), both8(p + P_DYING, 0), both32(p + P_HOLD, 0),
                both32(p + P_CARRY, 0), both16(p + P_X, 0x80), both16(p + P_Y, 0xC8);
        int n = 0, hits = 0, minions = 0, quakes = 0;
        for (; n < 12000 && !rd8(LevelOver); n++) {
            uint16_t s = rd16(b + 0x134);
            states |= s == 1 ? 1 : s == 2 ? 2 : s == 0xB ? 4 : s == 7 ? 8 : s == 9 ? 16 : 0;
            minions |= rd16(Vars + 0x15D8) != 0;
            quakes += rd16(Vars + 0x189A) == 6;
            int hold = n >= 0x600 && n % 16 < 2;
            both32(Player1 + P_HOLD, hold ? (uint32_t)rd16(b + OBJ_X) << 16 | rd16(b + OBJ_Y) : 0);
            both8(Player1 + P_DYING, 0);
            uint16_t e = rd16(b + 0x140);
            frame_both(0);
            if (e <= 0x1E && rd16(b + 0x140) < e)
                hits += e - rd16(b + 0x140);
        }
        assert(n < 12000 && hits == 30 && minions && quakes >= 2);
        for (int i = 0; i < 600; i++) /* the minions, flashes and sounds run out */
            frame_both(0);
    }
    assert(states == 31);
}

/* A boss of kind $19 ($6106, from TaskEnemy) alone on the VBL list in
   master15's last boss stage at $5D5D (its bank, map and second screen in),
   player 1 on the floor: the first form blinks in and jumps at the players;
   beaten, the change's four parts ($6446) and the second form ($6498),
   which flies at them with a spark at each hit ($675E, at PlaySfx's d0);
   the third ($67D6) with its halo and hands letting out kind $1B shots
   ($6B18, $7EBA), off elsewhere now and then; the last ($6C4A), its mouth
   spitting fireballs ($6FA8) and its eyes letting rain fall with a quake
   ($6EF6). A rod tip at BossAt two frames in every 32 beats each form;
   then GameWon, the fall ($634C) and the end. Each seed gives other paths. */
static void test_boss19(void)
{
    int states = 0;
    if (diff_load("work/ref/master15/chip_5D5D.bin", 0)) {
        puts("skip: boss19, no work/ref/master15");
        return;
    }
    for (uint32_t seed = 0; seed < 3; seed++) {
        assert(diff_load("work/ref/master15/chip_5D5D.bin", 0) == 0);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        uint32_t b = SpawnTaskVbl(0, 0x18C, TaskEnemy);
        diff_sync();
        orig_entries();
        m68k_write_memory_32(b + TASK_SP, b + TASK_PRIO - 8); /* as spawn_obj_both */
        m68k_write_memory_32(b + TASK_PRIO - 8, 0x82BE);
        both8(InGame, 0xFF), both8(BossStageOn, 0xFF), both8(DemoMode, 0), both8(FrameSkip, 0), both8(GameWon, 0);
        both16(EnemiesLeft, 1), both16(Vars + 0x15D8, 0), both8(Vars + 0x188C, 0), both8(LevelOver, 0);
        both32(RandomSeed, 0x12345678u * (seed + 1));
        both8(b + OBJ_FRAME, 0x19), both8(b + OBJ_FRAME + 1, 0), both8(b + OBJ_FLAGS, 0);
        both16(b + OBJ_X, 0xA0), both16(b + OBJ_Y, 0xA0);
        both32(b + OBJ_ANIM, 0), both32(b + OBJ_ANIM_START, 0), both32(b + OBJ_PARENT, 0), both32(b + OBJ_CHILDREN, 0);
        for (uint32_t p = Player1; p <= Player2; p += PLAYER_LEN)
            both8(p, p == Player1 ? 0xFF : 0), both8(p + P_HIT, 0xFF), both8(p + P_DYING, 0), both32(p + P_HOLD, 0),
                both32(p + P_CARRY, 0), both16(p + P_X, 0x80), both16(p + P_Y, 0xC8);
        int n = 0, beaten = 0, minions = 0, poses = 0, quakes = 0;
        uint8_t was = 0;
        for (; n < 16000 && rd16(EnemiesLeft); n++) {
            uint16_t pose = rd16(Vars + 0x189C);
            poses |= pose == 9 ? 1 : pose == 0xA ? 2 : pose == 0xB ? 4 : pose == 0xC ? 8 : 0;
            minions |= rd16(Vars + 0x15D8) != 0;
            quakes += rd16(Vars + 0x189A) == 6; /* the eyes' rain */
            states |= rd8(Vars + 0x188C) ? 1 : 0; /* the third form busy */
            int hold = n % 32 < 2;
            both32(Player1 + P_HOLD, hold ? rd32(Vars + 0x1894) : 0);
            both8(Player1 + P_DYING, 0);
            frame_both(0);
            beaten += !was && rd8(Vars + 0x1893);
            was = rd8(Vars + 0x1893);
        }
        assert(n < 16000 && beaten == 4 && rd8(GameWon) && poses == 15 && minions && quakes);
        for (int i = 0; i < 600; i++) /* the shots, flashes and sounds run out */
            frame_both(0);
    }
    assert(states == 1);
}

/* LevelCellPairs ($5D6C) in master1's level 0, with the records of
   LevelIndex 17, 19, 22 and 30 (each two pairs: their ends into CellPairs,
   tiles $15..$18 drawn into the screen), and level 0's own (none: cleared). */
static void test_level_cell_pairs(void)
{
    static const uint16_t levels[] = {17, 19, 22, 30, 0};
    for (size_t i = 0; i < sizeof levels / sizeof *levels; i++) {
        assert(diff_load(CHIP524, 0) == 0);
        both32(CellPairs, 0x11111111), both32(CellPairs + 12, 0x11111111);
        both32(LevelRecord, 0x267Au + levels[i] * 0x74u);
        orig_call(0x5D6C);
        LevelCellPairs(rd32(LevelRecord));
        assert(!CoreStopReason());
        assert(diff_compare(stderr) == 0);
        assert(!levels[i] == !rd32(CellPairs));
    }
}

/* BossClear ($4B3E) from master8's $7BA2, after the boss stage, with
   TaskRender and TaskCopperSwap: the two lines printed into both lists and
   the screen, the fireworks (six bursts of sparks in bank $1A), 10000
   points for player 1 only, $122 ticks. */
static void test_boss_clear(void)
{
    assert(diff_load("work/ref/master8/chip_7BA2.bin", 0) == 0);
    TaskListsInit();
    spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
    spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
    spawn_both(TaskBody, 0x4B3E, 0, 0, 0);
    Body = BossClear, Done = 0;
    both8(Player1, 0xFF), both8(Player2, 0), both8(DemoMode, 0), both8(InGame, 0), both8(RenderInGame, 0);
    uint32_t s1 = rd32(Player1 + P_SCORE), s2 = rd32(Player2 + P_SCORE);
    diff_sync();
    orig_entries();
    int n = 0;
    for (; n < 600 && !Done; n++)
        frame_both(3);
    assert(Done && n > 0x122);
    assert(rd32(Player1 + P_SCORE) == s1 + 10000 && rd32(Player2 + P_SCORE) == s2);
}

/* TaskFlash ($BC28, from the boss's hit at $76AE) in master8's boss stage:
   the palette tinted white by $30, back by 2 a frame, then exits. */
static void test_task_flash(void)
{
    assert(diff_load("work/ref/master8/chip_7081.bin", 0) == 0);
    TaskListsInit();
    spawn_both(TaskFlash, 0xBC28, 1, 0, 0);
    diff_sync();
    orig_entries();
    int n = 0;
    for (; n < 40 && rd32(TaskListVbl) != TaskListVbl; n++)
        frame_both(0);
    assert(n == 0x19 && rd16(FadeTint) == 0);
}

/* TaskFireworks ($9838) alone on the main list in master8's boss stage,
   with TaskRender and TaskCopperSwap: six bursts ($9872) $28 ticks apart,
   each 16 sparks ($9896) thrown up in bank $1A, falling until they end. */
static void test_fireworks(void)
{
    assert(diff_load("work/ref/master8/chip_7BA2.bin", 0) == 0);
    TaskListsInit();
    spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
    spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
    spawn_both(TaskFireworks, 0x9838, 0, 0, 0);
    diff_sync();
    orig_entries();
    int n = 0, sparks = 0;
    for (; n < 600 && (rd32(TaskListMain) != TaskListMain || rd32(rd32(rd32(TaskListVbl))) != TaskListVbl); n++) {
        frame_both(1);
        uint32_t c = 0;
        for (uint32_t b = rd32(TaskListVbl); b != TaskListVbl; b = rd32(b))
            c++;
        if ((int)c - 2 > sparks)
            sparks = (int)c - 2;
    }
    assert(n < 600 && sparks >= 16); /* a burst's 16 at once, and all ended */
}

/* ObjectVanish ($5CB8) then ObjectReappear ($5CD8) on a boss frame in
   master8's boss stage: drawn into the screen as well ($5542) and hidden,
   then its entry copied onto the shown list and the screen ($558A); with
   BossStageOn and without (the bottom at $D0, $551E), high and low enough
   to be cut, and with ObjectsHidden held for its first two frames. */
static void BodyVanish(void)
{
    ObjectVanish();
    ObjectReappear();
}

static void test_object_vanish(void)
{
    for (int c = 0; c < 8; c++) {
        assert(diff_load("work/ref/master8/chip_7081.bin", 0) == 0);
        Body = BodyVanish, Done = 0;
        uint32_t b = spawn_obj_both(TaskBody, 0);
        /* Musashi's side: jsr ObjectVanish; jsr ObjectReappear; then jsr Yield; bra.s */
        static const uint16_t stub[] = {0x4EB9, 0, 0x5CB8, 0x4EB9, 0, 0x5CD8, 0x4EB8, 0x5122, 0x60FA};
        for (uint32_t i = 0; i < sizeof stub / sizeof *stub; i++)
            both16(b + 0x178 + i * 2, stub[i]);
        m68k_write_memory_32(b + TASK_PRIO - 8, b + 0x178);
        both8(BossStageOn, c & 1 ? 0xFF : 0), both8(ObjectsHidden, c & 4 ? 0xFF : 0);
        both8(b + OBJ_FRAME, 0x16), both8(b + OBJ_FRAME + 1, 0), both8(b + OBJ_FLAGS, 0);
        both16(b + OBJ_X, 0x80), both16(b + OBJ_Y, c & 2 ? 0xD8 : 0x60);
        both32(b + OBJ_WATCH, EnemyEpoch), both16(b + OBJ_WATCHED, rd16(EnemyEpoch));
        both32(b + OBJ_ANIM, 0), both32(b + OBJ_ANIM_START, 0), both32(b + OBJ_PARENT, 0), both32(b + OBJ_CHILDREN, 0);
        int n = 0;
        for (; n < 12 && !Done; n++) {
            if (n == 2)
                both8(ObjectsHidden, 0);
            frame_both(0);
        }
        assert(Done && !(rd8(b + OBJ_FLAGS) & 0x74));
    }
}

/* BossStage ($46D2) from master8's $6F54, level 9 cleared, player 1 in (no
   TaskPlayer: it would wait for fire to join), with TaskRender and
   TaskCopperSwap: loaded (instant), the boss map drawn, six kind $16
   bosses in for 400 frames, song 8; then the bosses ended, the stage over,
   BossClear (fireworks, 10000 points) and the second screen freed. */
static void test_boss_stage(const uint8_t *adf)
{
    assert(diff_load("work/ref/master8/chip_6F54.bin", 0) == 0);
    disk_instant(adf);
    both8(FrameSkip, 0);
    TaskListsInit();
    spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
    spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
    spawn_both(TaskBody, 0x46D2, 0, 0, 0);
    Body = BossStage, Done = 0;
    both8(Player1, 0xFF), both8(Player2, 0), both8(DemoMode, 0);
    uint32_t score = rd32(Player1 + P_SCORE);
    uint16_t count = rd16(LevelCount);
    diff_sync();
    orig_entries();
    int i = 0, moved = 0, in_game = 0, bosses = 0;
    for (; i < 400 && !Done; i++) {
        /* as test_demo: TaskLoading first runs after BossStage moved LevelCount on */
        if (!moved && !rd8(InGame) && rd16(FadeDark) == 0x100 && rd16(LevelCount) == count + 1) {
            both16(LevelCount, (uint16_t)(rd16(LevelCount) + 1));
            moved = 1;
        }
        frame_both(3);
        in_game += rd8(InGame) && rd8(BossStageOn);
        if (rd16(EnemiesLeft) > bosses)
            bosses = rd16(EnemiesLeft);
    }
    both16(EnemyEpoch, (uint16_t)(rd16(EnemyEpoch) + 1)); /* the bosses end */
    for (; i < 2000 && !Done; i++)
        frame_both(3);
    assert(Done && in_game > 100 && bosses == 6 && rd16(SongRequest) == 0);
    assert(rd32(Player1 + P_SCORE) >= score + 10000 && rd32(Vars + 0x10BC) == Vars + 0x89C);
    disk_off();
}

/* The EXTRA letter an enemy leaves while the hurry is paused ($A4AC, from
   BonusTask): it rises, settles onto the floor, cycles and blinks through
   the letters, until player 1 comes near and takes it (the popup with
   it), or until the shot epoch moves on. Sounds are off (DemoMode). */
static void test_bonus_extra(void)
{
    for (int taken = 0; taken < 2; taken++) {
        assert(diff_load(CHIP524, 0) == 0);
        uint32_t b = spawn_obj_both(BonusTask(0xA4AC), 0xA4AC);
        both8(DemoMode, 0xFF), both8(Player1 + P_EXTRA, 0x0F);
        both16(Player1 + P_X, 0x10), both16(Player1 + P_Y, 0x10);
        both32(b + OBJ_WATCH, ObjectEpoch), both16(b + OBJ_WATCHED, rd16(ObjectEpoch));
        both16(b + OBJ_X, 0x48), both16(b + OBJ_Y, 0x50), both8(b + OBJ_FLAGS, 0);
        both32(b + OBJ_ANIM, 0), both32(b + OBJ_ANIM_START, 0);
        both32(b + OBJ_PARENT, 0), both32(b + OBJ_CHILDREN, 0);
        int n = 0;
        for (; n < 400 && rd32(TaskListVbl) != TaskListVbl; n++) {
            if (n == 300 && taken)
                both16(Player1 + P_X, rd16(b + OBJ_X)), both16(Player1 + P_Y, rd16(b + OBJ_Y));
            if (n == 300 && !taken)
                both16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
            both32(TickCount, rd32(TickCount) + 1);
            orig_call(0x5112);
            RunTaskListVbl();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
        }
        assert(n > 300 && n < 400 && rd8(Player1 + P_EXTRA) != 0x0F == taken);
    }
}

/* The bonuses of enemy paths 1 ($9E9C, a ball bouncing along the floor away
   from the player, sound 7 a bounce), 3 ($A31E, two halves shooting
   out either way, faster each frame), 4 ($A0B6, four balls bouncing off
   the walls, sound $B, for $FA ticks) and 5 ($A20E, a fountain of sparks
   for $FA frames, thrown at random and falling) and 6 ($9F94, $28 rounds of
   four bolts from player 1's x, away from where it was), from BonusTask,
   with sounds: each rises and settles, then player 1 takes it at frame 300,
   or the shot epoch moves on, and all of it (sounds too) runs to its end.
   Path 6 again with ticks skipped for 13 frames: its rounds end early. */
static void test_bonus_paths(void)
{
    static const uint32_t paths[] = {0x9E9C, 0xA31E, 0xA0B6, 0xA20E, 0x9F94};
    for (size_t i = 0; i < sizeof paths / sizeof *paths; i++)
    for (int taken = 0; taken < (paths[i] == 0x9F94 ? 3 : 2); taken++) { /* 2: taken, ticks skipped */
        int many = paths[i] >= 0xA0B6 || paths[i] == 0x9F94; /* more than one sprite, Beams pairs cleared by hits */
        assert(diff_load(CHIP524, 0) == 0);
        uint32_t b = spawn_obj_both(BonusTask(paths[i]), paths[i]);
        both8(DemoMode, 0);
        both8(Beams, 0), both8(Beams + 0x1A, 0);
        both16(Player1 + P_X, 0x10), both16(Player1 + P_Y, 0x10);
        both32(b + OBJ_WATCH, ObjectEpoch), both16(b + OBJ_WATCHED, rd16(ObjectEpoch));
        both16(b + OBJ_X, 0x48), both16(b + OBJ_Y, 0x50), both8(b + OBJ_FLAGS, 0);
        both32(b + OBJ_ANIM, 0), both32(b + OBJ_ANIM_START, 0);
        both32(b + OBJ_PARENT, 0), both32(b + OBJ_CHILDREN, 0);
        int n = 0, bounces = 0;
        for (; n < 900 && rd32(TaskListVbl) != TaskListVbl; n++) {
            if (n == 300 && taken)
                both16(Player1 + P_X, (uint16_t)(rd16(b + OBJ_X) - 4)), both16(Player1 + P_Y, rd16(b + OBJ_Y));
            if (n == 300 && !taken)
                both16(ShotEpoch, (uint16_t)(rd16(ShotEpoch) + 1));
            if (n == 330 && taken && many) /* a hit clears a ball's (spark's, bolt's) Beams pair ($A1BC) */
                for (uint32_t e = Beams; e <= Beams + 0x1A; e += 0x1A)
                    if (rd32(e + 0xA))
                        both32(e + 0xA, 0), e = Beams + 0x1A;
            uint32_t dy = rd32(b + OBJ_DY);
            if (many) { /* TaskRender's reset, as paths 4's, 5's and 6's five sprites would */
                uint32_t list = rd32(CopperListOther); /* run the restore records over code */
                both32(list + 4, list + 0x1B0);
            }
            both32(TickCount, rd32(TickCount) + (taken == 2 && n >= 400 && n < 413 ? 2 : 1));
            orig_call(0x5112);
            RunTaskListVbl();
            assert(!CoreStopReason());
            assert(diff_compare(stderr) == 0);
            bounces += n > 301 && dy != 0xFFF80000u && rd32(b + OBJ_DY) == 0xFFF80000u + 0x6000;
        }
        assert(n > 300 && n < 900);
        if (paths[i] == 0x9F94 && taken == 1)
            assert(n > 800); /* all $28 rounds */
        if (taken == 2)
            assert(n < 430); /* a skipped tick ended them */
        assert(paths[i] == 0x9E9C && taken ? bounces > 0 : 1); /* the floor bounce, sound 7 */
        assert(!rd8(Beams) && !rd8(Beams + 0x1A)); /* let go */
        assert(taken ? n > 340 : n < 340);
    }
}

/* EnemyLook ($8D22) as an enemy's task in master1's level: kind $10 shown
   as bank $11, with the hurry paused (bank $14), frozen ($F and speed $12),
   neither (back to its kind), and already right (nothing). The puff
   ($A798) steps it $18 frames. Caught (state 4) through the puff, it is
   where player 1 carries it ($A7B8), unless that's let go. */
static void test_enemy_look(void)
{
    static const struct { uint16_t freeze; uint8_t bank; int frames, held; } cases[] = {
        {0x00FF, 0x11, 0x19, 0}, {0xFF00, 0x11, 0x19, 0}, {0, 0x11, 0x19, 0}, {0, 0x10, 1, 0},
        {0x00FF, 0x11, 0x19, 1}, {0x00FF, 0x11, 0x19, 2}}; /* held: caught (state 4), carried or let go */
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        assert(diff_load(CHIP524, 0) == 0);
        Body = EnemyLook, Done = 0;
        spawn(TaskBody, 0x8D22, 1, 0x18C, 0);
        both16(HurryOn, cases[i].freeze);
        both8(Blk + OBJ_KIND, 0x10), both8(Blk + OBJ_FRAME, cases[i].bank), both8(Blk + OBJ_FRAME + 1, 0);
        both32(Blk + OBJ_WATCH, ObjectEpoch), both16(Blk + OBJ_WATCHED, rd16(ObjectEpoch));
        both16(Blk + OBJ_X, 0x60), both16(Blk + OBJ_Y, 0x60), both16(Blk + 0x134, cases[i].held ? 4 : 0), both16(Blk + 0x132, 0xA);
        both32(Blk + OBJ_RECORD, Player1), both32(Player1 + P_CARRY, 0);
        both8(Blk + OBJ_FLAGS, 0), both32(Blk + OBJ_ANIM, 0), both32(Blk + OBJ_ANIM_START, 0);
        int n = 0;
        for (; n < 0x20 && !Done; n++) {
            if (cases[i].held == 1) /* the carry point moving */
                both32(Player1 + P_CARRY, (uint32_t)(0x40 + n) << 16 | (uint16_t)(0x50 + 2 * n));
            turn();
        }
        assert(Done && orig_reg(M68K_REG_PC) == ORIG_SENTINEL && n == cases[i].frames);
        assert(cases[i].held != 1 || rd16(Blk + OBJ_X) != 0x60);
    }
}

/* TaskFlowersAll ($99DC) in master1's level, on the VBL list alone: its two
   messages ($9A54, $9A5C) stepping and then frozen with everything else
   (ObjectStep's $54B6), the song, the hurry paused and the shots' epoch,
   through to its end; and its quick exits once the hurry is on or no
   enemies are left. */
static void test_task_flowers_all(void)
{
    static const struct { uint8_t freeze; uint16_t left; int frames; } cases[] = {{0, 3, 1300}, {0xFF, 3, 2}, {0, 0, 2}};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        assert(diff_load(CHIP524, 0) == 0);
        TaskListsInit();
        wr8(HurryOn, cases[i].freeze), wr16(EnemiesLeft, cases[i].left);
        wr8(HurryPaused, 0), wr16(SongRequest, 0);
        spawn_both(TaskFlowersAll, 0x99DC, 1, 0, 0);
        diff_sync();
        orig_entries();
        int paused = 0;
        for (int n = 0; n < cases[i].frames; n++) {
            frame_both(0);
            paused |= rd8(HurryPaused) != 0;
        }
        assert(paused == (cases[i].frames == 1300) && !rd8(HurryPaused)); /* paused, then on again */
    }
}

/* TaskHurry ($9A82) in master1's level, on the VBL list alone: $BB8 frames,
   less while the hurry is paused, then the hurry ($9AA4) for $5DC and the
   enemies' epoch moved on; or ended early by the objects' epoch in the
   hurry, the enemies left alone. */
static void test_task_hurry(void)
{
    /* the first frame is the task's start, which counts nothing, paused or not */
    static const struct { int pause, bump, frames, ended; } cases[] = {
        {0, 0, 1 + 0xBB8 + 0x5DC, 1}, {100, 0, 100 + 0xBB8 + 0x5DC, 1}, {0, 0xBB8 + 10, 0xBB8 + 11, 0}};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        assert(diff_load(CHIP524, 0) == 0);
        TaskListsInit();
        wr16(HurryOn, cases[i].pause ? 0x00FF : 0); /* HurryPaused is its low byte */
        uint16_t epoch = rd16(EnemyEpoch);
        spawn_both(TaskHurry, 0x9A82, 1, 0, 0);
        diff_sync();
        orig_entries();
        int n = 0;
        for (; n < 0x2000 && rd32(TaskListVbl) != TaskListVbl; n++) {
            if (cases[i].pause && n == cases[i].pause)
                both8(HurryPaused, 0);
            if (cases[i].bump && n == cases[i].bump)
                both16(ObjectEpoch, (uint16_t)(rd16(ObjectEpoch) + 1));
            frame_both(0);
        }
        assert(n == cases[i].frames && rd8(HurryOn) == 0xFF && !rd8(HurryPaused));
        assert(rd16(EnemyEpoch) == (uint16_t)(epoch + cases[i].ended));
    }
}

/* HiScoreInit ($C7B8): ten fresh entries, then the disk's over them. */
static void test_hiscore_init(const uint8_t *adf)
{
    load();
    dirty_free_memory();
    disk_instant(adf);
    m68k_set_reg(M68K_REG_A7, TaskListMain + TASK_PRIO); /* masked, as in test_bank_load */
    orig_call(0xC7B8);
    HiScoreInit();
    assert(!CoreStopReason());
    assert(diff_compare(stderr) == 0);
    assert(rd32(rd32(Vars + 0x34C8) + 0x12) == 100000);
    disk_off();
}

/* HiScoreNew ($C7E4) alone: what the disk overwrites in HiScoreInit. */
static void test_hiscore_new(void)
{
    load();
    dirty_free_memory();
    both32(Vars + 0x34C8, Vars + 0x34C8), both32(Vars + 0x34CC, Vars + 0x34C8);
    for (int i = 0; i < 2; i++) {
        orig_call(0xC7E4);
        assert(HiScoreNew() == orig_reg(M68K_REG_A0));
    }
    assert(diff_compare(stderr) == 0);
}

/* Attract ($44CA) from master1's frame $105, with TaskRender and
   TaskCopperSwap to run the blit queues: bank 2 and the
   title picture loaded, the title drawn and cycling until a player joins,
   then the rest of the loop skipped and the title freed. */
static void test_attract(const uint8_t *adf)
{
    assert(diff_load("work/ref/master1overlay/chip_105.bin", 0) == 0);
    dirty_free_memory();
    disk_instant(adf);
    TaskListsInit();
    spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
    spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
    spawn_both(TaskBody, 0x44CA, 0, 0, 0);
    Body = Attract, Done = 0;
    diff_sync();
    orig_entries();
    for (int i = 0; i < 40; i++)
        frame_both(3);
    assert(!Done && rd16(Vars + 0x34F8) < 8); /* cycling */
    both8(Player1, 0xFF);
    for (int i = 0; i < 20 && !Done; i++)
        frame_both(3);
    assert(Done);
    disk_off();
}

/* LevelPictures ($464A) from master1's frame $105 with player 1 in, after
   levels 1, $D and $27: song 7 and pictures 2, 3 and 4 ($4674,
   PictureScreen), every page in full, with TaskRender and TaskCopperSwap.
   After level 2, none. */
static void test_level_pictures(const uint8_t *adf)
{
    static const uint16_t levels[] = {1, 0xD, 0x27, 2};
    for (int i = 0; i < 4; i++) {
        assert(diff_load("work/ref/master1overlay/chip_105.bin", 0) == 0);
        dirty_free_memory();
        disk_instant(adf);
        both8(Player1, 0xFF), both8(Player2, 0), both8(DemoMode, 0), both8(AbortOnFire, 0xFF); /* in a game, as PlayGame */
        both16(LevelIndex, levels[i]), both16(SongRequest, 0), both16(JoyPort1, 0);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        spawn_both(TaskBody, 0x464A, 0, 0, 0);
        Body = LevelPictures, Done = 0;
        diff_sync();
        orig_entries();
        int n = 0, printing = 0;
        for (; n < 3000 && !Done; n++) {
            printing += rd8(Vars + 0x3523) != 0; /* a page's text is printing */
            frame_both(3);
        }
        int picture = levels[i] != 2;
        assert(Done && !printing == !picture && rd16(SongRequest) == (picture ? 7 : 0));
        disk_off();
    }
}

/* PlayGameEnd ($4600) from master1's frame $105 at level $27, as the last
   boss stage leaves it: once won (GameWon), picture 5 ($4626, PictureScreen)
   every page in full, then GAME OVER and Please Try Again; once not, GAME
   OVER alone after the fade, with TaskRender and TaskCopperSwap. */
static void test_play_game_end(const uint8_t *adf)
{
    for (int won = 1; won >= 0; won--) {
        assert(diff_load("work/ref/master1overlay/chip_105.bin", 0) == 0);
        dirty_free_memory();
        disk_instant(adf);
        both8(Player1, 0), both8(Player2, 0), both8(DemoMode, 0), both8(AbortOnFire, 0xFF);
        both8(GameWon, won ? 0xFF : 0), both16(LevelIndex, 0x27), both16(SongRequest, 7), both16(JoyPort1, 0);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        spawn_both(TaskBody, 0x4600, 0, 0, 0);
        Body = PlayGameEnd, Done = 0;
        diff_sync();
        orig_entries();
        int n = 0, printing = 0;
        for (; n < 4000 && !Done; n++) {
            printing += rd8(Vars + 0x3523) != 0; /* a page's text is printing */
            frame_both(3);
        }
        assert(Done && !printing == !won && !rd8(AbortOnFire) && !rd16(SongRequest));
        disk_off();
    }
}

/* ExtraCheck ($49BC) from master1's frame $105 with player 1 in and all of
   EXTRA: song 9 and the bonus ($CF34): the letters spiralling in and out,
   the flash, picture 44, the texts, 10000 points and a life, with
   TaskRender and TaskCopperSwap. Once with no input; once with fire held
   from the first text, cutting it and the waits short. With EXTRA short of
   a letter, nothing. */
static void test_extra_bonus(const uint8_t *adf)
{
    static const struct { uint8_t extra; int fire; } cases[] = {{0x1F, 0}, {0x1F, 1}, {0x1E, 0}};
    for (int i = 0; i < 3; i++) {
        assert(diff_load("work/ref/master1overlay/chip_105.bin", 0) == 0);
        dirty_free_memory();
        disk_instant(adf);
        both8(Player1, 0xFF), both8(Player2, 0), both8(DemoMode, 0), both8(AbortOnFire, 0xFF); /* in a game, as PlayGame */
        both8(Player1 + P_EXTRA, cases[i].extra), both16(Player1 + P_LIVES, 2), both32(Player1 + P_SCORE, 1234);
        both16(SongRequest, 0), both16(JoyPort1, 0);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        spawn_both(TaskBody, 0x49BC, 0, 0, 0);
        Body = ExtraCheck, Done = 0;
        diff_sync();
        orig_entries();
        int n = 0, printed = 0;
        for (; n < 3000 && !Done; n++) {
            if (rd8(Vars + 0x3523) && !printed++ && cases[i].fire) /* the first text is printing */
                both16(JoyPort1, 0x80);
            frame_both(3);
        }
        int bonus = cases[i].extra == 0x1F;
        assert(Done && !printed == !bonus && rd16(SongRequest) == (bonus ? 9 : 0));
        assert(rd16(Player1 + P_LIVES) == (bonus ? 3 : 2) && rd32(Player1 + P_SCORE) == (bonus ? 1234 + 10000 : 1234));
        assert(rd8(Player1 + P_EXTRA) == (bonus ? 0 : 0x1E));
        disk_off();
    }
}

/* GameFlowMain ($44AE) from frame 0 with player 1 in: the high scores, the
   attract loop passed by, PlayGame's story picture (paged, fire held from
   the first text for 120 frames) and level 0's setup up to InGame, with
   TaskRender, TaskCopperSwap and player 1's TaskPlayer. Then level 0's
   first frames: the flowers, the enemies walking, the player blinking in,
   building a ladder (fire and up) and climbing it, past a flower put in
   its way. */
static void test_game_flow(const uint8_t *adf)
{
    load();
    dirty_free_memory();
    disk_instant(adf);
    both8(Player1, 0xFF), both8(Player2, 0);
    both8(Player1 + 0xB, 0), both8(Player1 + 0xC, 0);
    both32(Player1 + 0x16, JoyPort1);
    both16(JoyPort1, 0), both16(JoyPort0, 0);
    TaskListsInit();
    spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
    spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
    uint32_t player = spawn_both(TaskPlayer, 0xB23E, 1, 0, 0);
    wr32(player + 0x116, Player1);
    spawn_both(TaskBody, 0x44AE, 0, 0, 0);
    Body = GameFlowMain, Done = 0;
    both8(JoinBlocked, 0);
    both16(JoyPort1, 0x80); /* TaskPlayer clears the record, then joins on fire */
    diff_sync();
    orig_entries();
    frame_both(3);
    frame_both(3);
    assert(rd8(Player1));
    both16(JoyPort1, 0);
    int n = 0, fired = 0;
    for (; n < 2000 && !rd8(InGame); n++) {
        if (!fired && rd8(Vars + 0x3523)) { /* a page's text is printing */
            both16(JoyPort1, 0x80);
            fired = n;
        } else if (fired && n == fired + 120) { /* held across page starts */
            both16(JoyPort1, 0);
        }
        frame_both(3);
    }
    assert(rd8(InGame) && fired);

    uint32_t score = rd32(Player1 + 0x28);
    for (int i = 0; i < 100; i++) {
        if (i == 30)
            both16(JoyPort1, 0x81); /* fire and up: a ladder */
        if (i == 34)
            both16(JoyPort1, 0x01); /* up: climb it */
        if (i == 40) { /* a flower two cells up the player's column */
            uint16_t col = (uint16_t)(rd16(Player1 + 0x1C) >> 4), row = (uint16_t)((rd16(Player1 + 0x1E) + 8) >> 4);
            both16(FlowerMap + (row - 2) * 2u, (uint16_t)(rd16(FlowerMap + (row - 2) * 2u) | 1u << col));
        }
        frame_both(3);
    }
    fprintf(stderr, "score %u ladders %u y %u\n", rd32(Player1 + 0x28), rd16(Player1 + 0x1A), rd16(Player1 + 0x1E));
    assert(rd32(Player1 + 0x28) > score); /* the flower */

    /* Then it stands still until an enemy gets it (ticket 04): the enemies
       climb, the one that touches it stops to gloat, it's knocked off the
       screen, its ladder crumbles, and the next life takes a life. */
    both16(JoyPort1, 0);
    uint16_t lives = rd16(Player1 + P_LIVES), ladders = rd16(Player1 + P_LADDERS);
    int states = 0, deaths = 0, dying = 0, i = 0;
    for (; i < 3000 && rd16(Player1 + P_LIVES) == lives; i++) {
        frame_both(3);
        for (uint32_t t = rd32(TaskListVbl); t != TaskListVbl; t = rd32(t))
            if (rd32(t + OBJ_WATCH) == EnemyEpoch)
                states |= 1 << (rd16(t + 0x134) & 15);
        deaths += !dying && rd8(Player1 + P_DYING);
        dying = rd8(Player1 + P_DYING);
    }
    assert(i < 3000 && deaths == 1 && rd16(Player1 + P_LIVES) == lives - 1);
    assert(states == (1 << 0 | 1 << 1 | 1 << 2 | 1 << 6) && rd16(Player1 + P_LADDERS) == ladders + 2);
    disk_off();
}

/* HiScoreShow ($C824) from demo1's frame $453, with TaskRender and
   TaskCopperSwap: the screen filled, the table printed and scrolled in a
   row a frame, the three walkers, then the epoch bumped after $226 ticks.
   Then again with fire pressed half way through the reveal, and again with
   Space as the last key, so walker 2 drops what it carries ($CE70, $CD38). */
static void test_hiscore_show(void)
{
    for (int cut = 0; cut < 3; cut++) {
        assert(diff_load("work/ref/demo1/chip_453.bin", 0) == 0);
        dirty_free_memory();
        if (cut == 2)
            wr16(LastKeyCode, 0x40);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        spawn_both(TaskBody, 0xC824, 0, 0, 0);
        Body = HiScoreShow, Done = 0;
        uint16_t epoch = rd16(ObjectEpoch);
        diff_sync();
        orig_entries();
        int i = 0, walkers = 0;
        for (; i < 1000 && !Done; i++) {
            if (cut == 1 && i == 0x70)
                both8(AttractAbort, 0xFF);
            frame_both(3);
            int n = 0;
            for (uint32_t t = rd32(TaskListVbl); t != TaskListVbl; t = rd32(t))
                n += rd32(t + OBJ_WATCH) == ObjectEpoch;
            walkers = n > walkers ? n : walkers;
        }
        assert(Done);
        assert(cut == 1 ? walkers == 0 && rd16(ObjectEpoch) == epoch
                        : walkers == 3 + (cut == 2) && rd16(ObjectEpoch) == epoch + 1);
    }
}

/* GameOver ($C93A) from demo1's frame $453, with TaskRender and
   TaskCopperSwap: nobody's best beats the table, so nothing; then player 1's
   does, and its name entry ($CBB0) takes up (held, so it repeats), fire,
   up, fire, down, fire, and the abort flag ends it; then both players' do
   and the abort flag ends both entries. The table goes to sector $6DF ($C872), a write that changes
   nothing on either side. */
static void test_game_over(const uint8_t *adf)
{
    static const struct { uint16_t from, to, in; } script[] = {
        {300, 330, 1}, {335, 338, 0x80}, {345, 347, 1}, {350, 352, 0x80}, {360, 362, 4}, {365, 367, 0x80}};
    for (int c = 0; c < 3; c++) {
        assert(diff_load("work/ref/demo1/chip_453.bin", 0) == 0);
        dirty_free_memory();
        disk_instant(adf);
        both32(Player1 + P_HISCORE, c ? 55555 : 9999), both32(Player2 + P_HISCORE, c == 2 ? 77777 : 0);
        both8(AttractAbort, 0), both8(FireReleased, 0);
        uint32_t joy = rd32(Player1 + P_JOY);
        both16(joy, 0);
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        spawn_both(TaskBody, 0xC93A, 0, 0, 0);
        Body = GameOver, Done = 0;
        diff_sync();
        orig_entries();
        int i = 0;
        for (; i < 1500 && !Done; i++) {
            uint16_t in = 0;
            for (size_t s = 0; s < sizeof script / sizeof *script; s++)
                if (c == 1 && i >= script[s].from && i < script[s].to)
                    in = script[s].in;
            both16(joy, in);
            if (i == (c == 2 ? 400 : 500))
                both8(AttractAbort, 0xFF);
            frame_both(3);
        }
        assert(Done && (c ? i > 360 : i == 1));
        uint32_t e = rd32(Vars + 0x34C8); /* HiScores */
        while (e != Vars + 0x34C8 && rd32(e + 0x12) != 55555)
            e = rd32(e);
        assert((e != Vars + 0x34C8) == (c != 0) && (rd32(Player1 + P_HISCORE) == 0) == (c != 0));
        if (c == 1)
            assert(rd8(e + 8) != ' ' && rd8(e + 9) != ' ');
    }
    disk_off();
}

/* RunDemo ($4536) from demo1's frame $A29, as both demos (DemoIndex 0,
   level 4, then 1, level 11): both players join on their streams, with
   TaskRender, TaskCopperSwap and both TaskPlayers. Loads take no frames, so
   the demos don't play as captured, but both sides play the same. After
   1500 frames the enemies are ended, and the level, the game and the demo
   wind down as the captured ones do. */
static void test_demo(const uint8_t *adf)
{
    for (uint16_t demo = 0; demo < 2; demo++) {
        /* free memory as the dump has it: a lift's record pointer is
           whatever its block held, and the $A5 filler isn't an address */
        assert(diff_load("work/ref/demo1/chip_A29.bin", 0) == 0);
        disk_instant(adf);
        orig_call(0xD4AC); /* the attract loop's PictureFree, which comes before RunDemo */
        PictureFree();
        both16(DemoIndex, demo);
        both8(Player1, 0), both8(Player2, 0);
        both8(JoinBlocked, 0);
        both8(FrameSkip, 0); /* VblHandler, which clears it, doesn't run here */
        TaskListsInit();
        spawn_both(TaskRender, 0x4A74, 1, (int16_t)0x8001, 0);
        spawn_both(TaskCopperSwap, 0x4AA8, 1, 0x7FFF, 0);
        wr32(spawn_both(TaskPlayer, 0xB23E, 1, 0, 0) + 0x116, Player1);
        wr32(spawn_both(TaskPlayer, 0xB23E, 1, 0, 0) + 0x116, Player2);
        /* the lifts take their record from here (ObjectSpawn copies +$15C):
           in the capture, $7F80FFC, in Kickstart ROM */
        both32(spawn_both(TaskBody, 0x4536, 0, 0, 0) + 0x15C, 0x07F80FFC);
        Body = RunDemo, Done = 0;
        diff_sync();
        orig_entries();
        int i = 0, in_game = 0, moved = 0;
        for (; i < 1500 && !Done; i++) {
            /* with no frames for its loads, TaskLoading first runs after
               LevelPlay moved LevelCount on, so it would walk (and keep the
               queues busy) for good: move it on again once faded out */
            if (!moved && !rd8(InGame) && rd16(FadeDark) == 0x100 && rd16(LevelCount)) {
                both16(LevelCount, (uint16_t)(rd16(LevelCount) + 1));
                moved = 1;
            }
            frame_both(3);
            in_game += rd8(InGame) != 0;
        }
        /* the captured demos end when their enemies are gone; here the
           enemies are ended before the hurry-up ($BB8 ticks) comes */
        both16(EnemyEpoch, (uint16_t)(rd16(EnemyEpoch) + 1));
        for (; i < 3000 && !Done; i++)
            frame_both(3);
        fprintf(stderr, "demo %u: %d frames, %d in game, scores %u %u\n", demo, i, in_game, rd32(Player1 + P_SCORE),
                rd32(Player2 + P_SCORE));
        assert(Done && in_game > 100 && rd16(DemoIndex) == demo + 1);
        disk_off();
    }
}

/* The boot path (widen-parity ticket 05), from the bare main image:
   MainInit's inits one by one, then TaskGameFlow from its entry for two
   main-list passes, which spawns the frame's tasks, builds the tile masks
   and the players and stops in TitleScreen's ScreenClear, with TaskHud
   drawing behind it. HardwareInit and KeyboardInit touch COLOR00 and the
   CIAs, which the harness has no model for; parity_boot covers them, with
   Copylock's effects and MainInit itself. */
static void test_boot(void)
{
    if (diff_load("out/main.bin", 0x100)) {
        puts("skip: boot tests, no out/main.bin");
        return;
    }
    /* VarsClear clears the supervisor stack too: Start runs on the
       bootblock's, at the top of chip RAM */
    m68k_set_reg(M68K_REG_A7, RAM_SIZE);
    VarsClear();
    orig_call(0x4B26);
    m68k_write_memory_32(RAM_SIZE - 4, 0); /* the sentinel */
    m68k_set_reg(M68K_REG_A7, SUPER_SP_TOP);
    assert(diff_compare(stderr) == 0);
    both32(0x60, 0x12345678); /* a key for InstallVblHandler to save */
    static const struct {
        uint32_t addr;
        void (*fn)(void);
    } inits[] = {{0x4F56, MemInit},  {0xBB26, CopperInit}, {0x517C, TaskListsInit},
                 {0xC474, TextInit}, {0xE80C, AudioInit},  {0xBD98, InstallVblHandler}};
    for (size_t i = 0; i < sizeof inits / sizeof *inits; i++) {
        inits[i].fn();
        orig_call(inits[i].addr);
        assert(diff_compare(stderr) == 0);
    }
    uint32_t blk = SpawnTaskMain(0, 0x116, TaskGameFlow);
    diff_sync();
    m68k_write_memory_32(blk + TASK_SP, blk + 0x10E); /* SpawnTask pushes the entry */
    m68k_write_memory_32(blk + 0x10E, 0x4412);
    for (int pass = 0; pass < 2; pass++) {
        RunTaskListMain();
        orig_call(0x510A);
        assert(!CoreStopReason());
        assert(diff_compare(stderr) == 0);
    }
    assert(rd32(TaskListVbl) != TaskListVbl && rd32(rd32(TaskListMain)) != TaskListMain); /* spawned, and TaskHud */
}

int main(void)
{
    test_boot();
    FILE *f = fopen(CHIP0, "rb");
    if (!f) {
        printf("skip: no %s\n", CHIP0);
        return 0;
    }
    fclose(f);
    test_task_render();
    test_task_copper_swap();
    test_task_player();
    test_task_code_sum();
    test_task_image_sum();
    test_task_hud();
    test_task_music();
    test_screen_clear();
    test_game_over_screen();
    test_fade_in();
    test_print_string();
    test_music_notes();
    test_music_song3();
    test_music_song6();
    test_music_loop_end();
    test_hiscore_new();
    test_task_loading();
    test_task_slide_in();
    test_task_scroll_in();
    test_bank_free();
    test_enemy_go_along();
    test_enemy_think();
    test_enemy_let_out();
    test_boss16();
    test_boss17();
    test_boss18();
    test_boss19();
    test_enemy_boomerang();
    test_level_cell_pairs();
    test_player_terrain();
    test_player_checks();
    test_object_on_lift();
    test_sfx();
    test_sprite_draw();
    test_player_ladder_build();
    test_task_flowers_all();
    test_task_hurry();
    test_enemy_look();
    test_bonus_extra();
    test_boss_clear();
    test_task_flash();
    test_fireworks();
    test_object_vanish();
    test_bonus_paths();
    test_enemy_swoop();
    test_enemy_shot_up();
    test_print_number();
    test_scroll_down_from();

    static uint8_t adf[ADF_LEN];
    char err[REFLOG_ERR_LEN];
    const char *path = getenv("ADF") ? getenv("ADF") : "rom/Rodland (1991)(Sales Curve)[cr CSL].adf";
    if (!(f = fopen(path, "rb")) || fread(adf, 1, ADF_LEN, f) != ADF_LEN || CoreLoadAdf(adf, ADF_LEN, err)) {
        printf("skip: loader tests, no ADF at %s\n", path);
        return 0;
    }
    fclose(f);
    test_bank_load(adf);
    test_hiscore_init(adf);
    test_attract(adf);
    test_level_pictures(adf);
    test_play_game_end(adf);
    test_extra_bonus(adf);
    test_boss_stage(adf);
    test_game_flow(adf);
    if ((f = fopen("work/ref/demo1/chip_453.bin", "rb"))) {
        fclose(f);
        test_hiscore_show();
        test_game_over(adf);
        test_demo(adf);
    } else {
        puts("skip: no work/ref/demo1");
    }
    puts("ok");
    return 0;
}
