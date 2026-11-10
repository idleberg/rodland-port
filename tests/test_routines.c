#undef NDEBUG /* the checks must run in every build type */
#include "diff.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* Differential tests for the routines master1's first settled frame needs
   (port-routines ticket 01), from master1's frame 0 RAM. Skipped without
   work/ref/master1; the loader tests also need the ADF. */

#define CHIP0 "work/ref/master1/chip_0.bin"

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
    /* the freed block's stack: the original's leftovers, never the port's */
    for (uint32_t a = Blk + TASK_SP; a < Blk + TASK_PRIO; a++)
        ram[a] = orig_ram[a];
    assert(diff_compare(stderr) == 0);
    assert(rd32(TaskListVbl) == TaskListVbl); /* gone */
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
   queues one more and waits for TaskRender again. */
static void test_screen_clear(void)
{
    load();
    Body = ScreenClear, Done = 0;
    for (uint32_t a = 0; a < 0x380 * 34; a++)
        wr8(rd32(Vars + 0x89C) + a, 0x5A);
    spawn(TaskBody, 0xBBD6, 0, 0x116, 0);
    turn(); /* master1's queues still full */
    queues_empty();
    turn();
    turn();
    assert(!Done);
    queues_empty();
    turn();
    assert(Done && orig_reg(M68K_REG_PC) == ORIG_SENTINEL);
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
    static InputSource src = {&log, 0};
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

int main(void)
{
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
    test_task_hud();
    test_task_music();
    test_screen_clear();
    test_fade_in();
    test_print_string();

    static uint8_t adf[ADF_LEN];
    char err[REFLOG_ERR_LEN];
    const char *path = getenv("ADF") ? getenv("ADF") : "rom/Rodland (1991)(Sales Curve)[cr CSL].adf";
    if (!(f = fopen(path, "rb")) || fread(adf, 1, ADF_LEN, f) != ADF_LEN || CoreLoadAdf(adf, ADF_LEN, err)) {
        printf("skip: loader tests, no ADF at %s\n", path);
        return 0;
    }
    fclose(f);
    test_bank_load(adf);
    puts("ok");
    return 0;
}
