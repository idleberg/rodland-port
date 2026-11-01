#undef NDEBUG /* the checks must run in every build type */
#include "diff.h"

#include <assert.h>
#include <string.h>

/* The harness's self-tests on the real main image, skipped without it. */

#define MAIN_BIN "out/main.bin"

static void load(void) { assert(diff_load(MAIN_BIN, 0x100) == 0); }

static const uint32_t Seeds[] = {0, 1, 0x80000000u, 0x7FFFFFFFu, 0x12345678u, 0xFFFFFFFFu};

static void test_random_next(void)
{
    for (size_t i = 0; i < sizeof Seeds / sizeof *Seeds; i++) {
        load();
        wr32(RandomSeed, Seeds[i]);
        diff_sync();
        orig_call(0x4A5E);
        assert(RandomNext() == orig_reg(M68K_REG_D0));
        assert(diff_compare(stderr) == 0);
    }
}

/* RandomNext without its swap */
static void RandomNextWrong(void)
{
    uint32_t old = rd32(RandomSeed), s = old << 1;
    if ((old & 0x80000000u) || !s)
        s ^= 0x1D872B41u;
    wr32(RandomSeed, s);
}

static void test_wrong_translation_names_symbol(void)
{
    char report[512] = {0};
    FILE *out = tmpfile();
    assert(out);
    load();
    wr32(RandomSeed, 0x12345678u);
    diff_sync();
    orig_call(0x4A5E);
    RandomNextWrong();
    assert(diff_compare(out) > 0);
    rewind(out);
    assert(fread(report, 1, sizeof report - 1, out) > 0);
    fclose(out);
    assert(strstr(report, "RandomSeed"));
}

static int Waited;

static void TaskWait(void)
{
    WaitTicks(3);
    Waited = 1;
    for (;;)
        Yield();
}

/* WaitTicks ($515A) as a task: its entry to the first Yield, one Yield to
   the next with the tick unchanged, then out once the tick reaches the
   target. The original returns to a sentinel under its entry. */
static void test_wait_ticks_yield_to_yield(void)
{
    load();
    MemInit();
    TaskListsInit();
    wr32(TickCount, 100);
    uint32_t blk = SpawnTaskMain(0, 0x116, TaskWait);
    assert(blk);
    Waited = 0;
    diff_sync();
    m68k_write_memory_32(blk + TASK_PRIO - 4, ORIG_SENTINEL);
    m68k_set_reg(M68K_REG_A5, blk);
    m68k_set_reg(M68K_REG_A7, blk + TASK_PRIO - 4);
    m68k_set_reg(M68K_REG_D0, 3);
    m68k_set_reg(M68K_REG_PC, 0x515A);
    for (int turn = 0; turn < 3; turn++) {
        if (turn == 2) {
            wr32(TickCount, 103);
            m68k_write_memory_32(TickCount, 103);
        }
        orig_run_task();
        RunTaskListMain();
        assert(diff_compare(stderr) == 0);
        assert((orig_reg(M68K_REG_PC) == ORIG_SENTINEL) == (turn == 2));
        assert(Waited == (turn == 2));
    }
    assert(orig_reg(M68K_REG_A7) == blk + TASK_PRIO); /* the target popped too */
    assert(rd32(rd32(TaskListMain) + TASK_NEXT) == TaskListMain); /* still the only task */
}

static void test_paula_logs_compared(void)
{
    load();
    paula_write(&orig_paula, AUD0VOL, 0x40);
    assert(diff_compare(NULL) == 1);
    paula_write(&paula, AUD0VOL, 0x40);
    assert(diff_compare(NULL) == 0);
}

int main(void)
{
    FILE *f = fopen(MAIN_BIN, "rb");
    if (!f) {
        printf("skip: no %s\n", MAIN_BIN);
        return 0;
    }
    fclose(f);
    test_random_next();
    test_wrong_translation_names_symbol();
    test_wait_ticks_yield_to_yield();
    test_paula_logs_compared();
    puts("ok");
    return 0;
}
