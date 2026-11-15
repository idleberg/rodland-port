#undef NDEBUG /* the checks must run in every build type */
#include "core.h"

#include <assert.h>
#include <setjmp.h>
#include <string.h>

/* MemInit frees $25368..$80000, AllocMem is first fit and rounds $116 up to
   $118, so a fresh heap hands out task blocks at these addresses. */
#define BLOCK0 0x25368u
#define BLOCK1 0x25480u
#define BLOCK2 0x25598u

static void reset(void)
{
    memset(ram, 0, RAM_SIZE);
    MemInit();
    TaskListsInit();
}

static char Log[64];
static int LogLen;

#define TASK(name, ch)          \
    static void name(void)      \
    {                           \
        for (;;) {              \
            Log[LogLen++] = ch; \
            Yield();            \
        }                       \
    }
TASK(TaskA, 'a')
TASK(TaskB, 'b')
TASK(TaskC, 'c')
TASK(TaskD, 'd')
TASK(TaskE, 'e')

static void test_spawn_order(void)
{
    reset();
    assert(SpawnTaskMain(5, 0x116, TaskA) == BLOCK0);
    SpawnTaskMain(-2, 0x116, TaskB);
    SpawnTaskMain(5, 0x116, TaskC);
    SpawnTaskMain(0x7FFF, 0x116, TaskD);
    SpawnTaskMain(-0x7FFF, 0x116, TaskE);

    static const int16_t want[] = {-0x7FFF, -2, 5, 5, 0x7FFF};
    uint32_t t = TaskListMain;
    for (int i = 0; i < 5; i++) {
        uint32_t next = rd32(t + TASK_NEXT);
        assert(rd32(next + TASK_PREV) == t);
        assert((int16_t)rd16(next + TASK_PRIO) == want[i]);
        assert(rd16(next + TASK_SIZE) == 0x116);
        t = next;
    }
    assert(rd32(t + TASK_NEXT) == TaskListMain);
    assert(rd32(TaskListMain + TASK_PREV) == t);
    assert(rd16(TaskListMain + TASK_PRIO) == 0x8000);
    assert(rd16(TaskCount) == 5);
    assert(rd16(IntsOffNest) == 0);

    /* one pass runs every task once, in list order; equal priorities FIFO */
    LogLen = 0;
    RunTaskListMain();
    assert(LogLen == 5 && memcmp(Log, "ebacd", 5) == 0);
    RunTaskListMain();
    assert(LogLen == 10 && memcmp(Log + 5, "ebacd", 5) == 0);
    assert(CurrentTask == TaskListMain);
}

static void test_lists_are_separate(void)
{
    reset();
    SpawnTaskMain(0, 0x116, TaskA);
    SpawnTaskVbl(0, 0x116, TaskB);
    LogLen = 0;
    RunTaskListVbl();
    RunTaskListVbl();
    RunTaskListMain();
    assert(LogLen == 3 && memcmp(Log, "bba", 3) == 0);
}

static uint32_t Resumed;

static void TaskWait3(void)
{
    WaitTicks(3);
    Resumed = rd32(TickCount);
    for (;;)
        Yield();
}

static void test_wait_ticks(void)
{
    reset();
    wr32(TickCount, 10);
    Resumed = 0;
    SpawnTaskMain(0, 0x116, TaskWait3);
    int passes = 0;
    while (!Resumed) {
        RunTaskListMain();
        passes++;
        if (passes % 2 == 0) /* two main passes per tick */
            wr32(TickCount, rd32(TickCount) + 1);
        assert(passes < 100);
    }
    assert(Resumed == 13);
    assert(passes == 7);
}

static void TaskOnce(void)
{
    Log[LogLen++] = 'x';
    TaskExit();
}

static void test_task_exit(void)
{
    reset();
    assert(SpawnTaskMain(-1, 0x116, TaskOnce) == BLOCK0);
    assert(SpawnTaskMain(0, 0x116, TaskA) == BLOCK1);
    LogLen = 0;
    RunTaskListMain();
    /* the task after the one that exited still runs in the same pass */
    assert(LogLen == 2 && memcmp(Log, "xa", 2) == 0);

    assert(rd32(TaskListMain + TASK_NEXT) == BLOCK1);
    assert(rd32(TaskListMain + TASK_PREV) == BLOCK1);
    assert(rd32(BLOCK1 + TASK_PREV) == TaskListMain);
    assert(rd16(TaskCount) == 1);

    /* freed block back at the front of the chip list, not merged with the
       rest of the heap because BLOCK1 sits between them */
    assert(rd32(FreeListChip) == BLOCK0);
    assert(rd32(BLOCK0 + 4) == 0x118);
    assert(rd32(BLOCK0) == BLOCK2);
    assert(rd32(BLOCK2 + 4) == 0x80000 - BLOCK2);

    RunTaskListMain();
    assert(LogLen == 3 && Log[2] == 'a');
    assert(SpawnTaskMain(0, 0x116, TaskB) == BLOCK0);
}

static void test_free_merges(void)
{
    reset();
    uint32_t a = AllocMem(0x20), b = AllocMem(0x20);
    assert(a == BLOCK0 && b == BLOCK0 + 0x20);
    FreeMem(a, 0x20);
    FreeMem(b, 0x20);
    /* back to a single free block */
    assert(rd32(FreeListChip) == BLOCK0);
    assert(rd32(BLOCK0) == 0);
    assert(rd32(BLOCK0 + 4) == 0x80000 - BLOCK0);
}

static jmp_buf Stopped;
static void stopped(void) { longjmp(Stopped, 1); }

/* Outside a task, a stop goes to CoreStopHook when one is set. */
static void test_stop_hook(void)
{
    reset();
    TasksResume(); /* no stop left over */
    CoreStopHook = stopped;
    if (!setjmp(Stopped)) {
        CoreStop("outside $%X", 0x1234u);
        assert(!"CoreStop returned");
    }
    assert(strcmp(CoreStopReason(), "outside $1234") == 0);
    CoreStopHook = NULL;
    TasksResume();
}

int main(void)
{
    test_stop_hook();
    test_spawn_order();
    test_lists_are_separate();
    test_wait_ticks();
    test_task_exit();
    test_free_merges();
    return 0;
}
