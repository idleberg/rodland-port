#include "core.h"

#define MINICORO_IMPL
#include "minicoro.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef _MSC_VER
#include <intrin.h>
#define CALLER() ((uintptr_t)_ReturnAddress())
#else
#define CALLER() ((uintptr_t)__builtin_return_address(0))
#endif

/* The task scheduler, $510A..$5276, with each task as a native coroutine
   (ADR 0006). Blocks, links, priorities and sizes stay in RAM. Where the
   original saves sp at +$E, the port saves a handle: 0 is the context that
   called RunTaskList*, anything else indexes Coros. Parity masks the field.

   The original switches straight from one task to the next. Here a task
   hands back to the dispatcher loop in Switch, which resumes whichever
   handle the new CurrentTask holds; the order of RAM effects is the same. */

uint32_t CurrentTask;
uint64_t YieldSites;
void (*TaskExitHook)(uint32_t blk);
void (*ResidueCopyHook)(uint32_t dst, uint32_t src, uint32_t len);
void (*CoreStopHook)(void);
static char StopReason[160];

#define MAX_TASKS 256 /* ponytail: fixed table, grow it if a level runs out */
static mco_coro *Coros[MAX_TASKS];
static TaskFn Entries[MAX_TASKS];  /* NULL: rebuilt from a dump, see TasksResume */
static uint32_t ResumeSp[MAX_TASKS]; /* the original sp such a task saved */
static uint32_t Running; /* handle of the running context */
static uint32_t Exited;  /* a task that just exited; freed after the switch */

static void Fatal(const char *msg)
{
    fprintf(stderr, "scheduler: %s\n", msg);
    abort();
}

/* A stopped task is suspended for good; whoever resumed it sees StopReason
   and unwinds. */
static void Park(void)
{
    mco_yield(Coros[Running]);
    fprintf(stderr, "scheduler: %s\n", StopReason);
    Fatal("stopped task resumed");
}

void CoreStop(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(StopReason, sizeof StopReason, fmt, ap);
    va_end(ap);
    /* outside a task there's nothing to park: the hook, else exit */
    if (!Running) {
        if (CoreStopHook)
            CoreStopHook();
        fprintf(stderr, "%s\n", StopReason);
        exit(1);
    }
    Park();
}

const char *CoreStopReason(void) { return StopReason[0] ? StopReason : NULL; }

void Untranslated(const char *name, uint32_t addr)
{
    CoreStop("untranslated: %s at $%X", name, (unsigned)addr);
}

static void TaskStart(mco_coro *co)
{
    (void)co;
    if (Entries[Running])
        Entries[Running]();
    else
        Resume(ResumeSp[Running]);
    TaskExit(); /* the original would rts into garbage */
}

static uint32_t NewCoro(TaskFn entry, uint32_t sp)
{
    uint32_t h = 1;
    while (h < MAX_TASKS && Coros[h])
        h++;
    if (h == MAX_TASKS)
        Fatal("too many tasks");
    mco_desc desc = mco_desc_init(TaskStart, 0);
    if (mco_create(&Coros[h], &desc) != MCO_SUCCESS)
        Fatal("can't create a coroutine");
    Entries[h] = entry;
    ResumeSp[h] = sp;
    return h;
}

/* movea.l $E(a5),sp; rts */
static void Switch(void)
{
    if (Running) {
        mco_yield(Coros[Running]);
        return;
    }
    uint32_t h;
    while ((h = rd32(CurrentTask + TASK_SP)) != 0) {
        if (h >= MAX_TASKS || !Coros[h])
            Fatal("bad saved sp");
        Running = h;
        mco_resume(Coros[h]);
        Running = 0;
        if (Exited) {
            mco_destroy(Coros[Exited]);
            Coros[Exited] = NULL;
            Exited = 0;
        }
        if (StopReason[0])
            return;
    }
}

static void YieldOn(void)
{
    wr32(CurrentTask + TASK_SP, Running);
    CurrentTask = rd32(CurrentTask + TASK_NEXT);
    Switch();
}

/* $5122 */
void Yield(void)
{
    if (Running) /* a task's yield, not the dispatcher's */
        YieldSites = (YieldSites ^ CALLER() ^ CurrentTask) * 0x100000001B3u;
    YieldOn();
}

uint32_t HudSite;
int HudHold;

void YieldHud(uint32_t site)
{
    HudSite = site;
    do
        YieldOn();
    while (HudHold);
}

/* $510A, $5112: the head is the caller, so one pass runs every task once,
   up to its next yield. The VBL list also runs from inside a task, as the
   interrupt did on the original: the caller is that task until it returns. */
static void RunTaskList(uint32_t head)
{
    uint32_t caller = Running;
    Running = 0;
    CurrentTask = head;
    Yield();
    Running = caller;
    if (StopReason[0] && Running)
        Park();
}

void RunTaskListMain(void) { RunTaskList(TaskListMain); }
void RunTaskListVbl(void) { RunTaskList(TaskListVbl); }

/* $512E. The original switches stacks first and frees the block on the next
   task's stack; a coroutine can't free its own, so Switch does that part. */
void TaskExit(void)
{
    uint32_t blk = CurrentTask, size = rd16(blk + TASK_SIZE);
    if (!Running)
        Fatal("TaskExit outside a task");
    CurrentTask = rd32(blk + TASK_NEXT);
    uint32_t next = rd32(blk + TASK_NEXT), prev = rd32(blk + TASK_PREV);
    wr32(prev + TASK_NEXT, next);
    wr32(next + TASK_PREV, prev);
    wr16(TaskCount, (uint16_t)(rd16(TaskCount) - 1));
    if (TaskExitHook)
        TaskExitHook(blk);
    FreeMem(blk, size);
    Exited = Running;
    Switch(); /* never resumed */
}

/* $515A: yields at least once. */
void WaitTicks(int16_t ticks)
{
    uint32_t until = (uint32_t)ticks + rd32(TickCount);
    do
        Yield();
    while ((rd32(TickCount) - until) & 0x80000000u);
}

/* $5158 */
void WaitFrame(void) { WaitTicks(1); }

/* $5170: n Yields, 65536 for 0. */
void YieldN(uint16_t n)
{
    do
        Yield();
    while (--n);
}

/* $463A */
int AnyPlayerActive(void) { return (rd8(Player1) | rd8(Player2)) != 0; }

/* $4632 */
int AttractAbortCheck(void) { return rd8(AttractAbort) || AnyPlayerActive(); }

/* $4AE2: fire pressed on either port, after having been released once. */
int FireEdge(void)
{
    uint8_t joy = (uint8_t)(rd16(JoyPort1) | rd16(JoyPort0));
    if (!(joy & 0x80))
        wr8(FireReleased, rd8(FireReleased) | 0x80);
    return joy & rd8(FireReleased) & 0x80;
}

/* $49F2. Returns the Z flag inverted: nonzero when cut short. A wait that
   runs out returns TickCount != target, as the original does, so a task
   starved past its deadline also looks aborted. No caller tests it. */
int WaitTicksAbortable(int16_t ticks)
{
    wr8(AttractAbort, 0);
    uint32_t until = (uint32_t)ticks + rd32(TickCount);
    for (;;) {
        if ((int32_t)rd32(TickCount) >= (int32_t)until)
            return rd32(TickCount) != until;
        if (rd8(AbortOnFire) ? FireEdge() : AttractAbortCheck())
            return 1;
        WaitFrame();
    }
}

/* $518C */
static void TaskListInit(uint32_t head)
{
    wr32(head + TASK_NEXT, head);
    wr32(head + TASK_PREV, head);
    wr16(head + TASK_PRIO, 0);
    wr32(head + TASK_SP, head + TASK_PRIO);
}

/* $517C */
void TaskListsInit(void)
{
    TaskListInit(TaskListMain);
    TaskListInit(TaskListVbl);
    TaskListInit(TaskList3);
}

/* $520A: lists run in ascending priority; a new task goes after any of
   equal priority. Returns the block, or 0 where the original sets Z. */
static uint32_t SpawnTask(uint32_t head, int16_t prio, uint16_t size, TaskFn entry)
{
    uint32_t blk = AllocMemWait(size), at = head;
    if (!blk)
        return 0;
    IntsOff();
    wr16(head + TASK_PRIO, 0x8000); /* sentinel: the walk stops here */
    do
        at = rd32(at + TASK_PREV);
    while (prio < (int16_t)rd16(at + TASK_PRIO));
    wr32(blk + TASK_NEXT, rd32(at + TASK_NEXT));
    wr32(at + TASK_NEXT, blk);
    wr32(blk + TASK_PREV, at);
    wr32(rd32(blk + TASK_NEXT) + TASK_PREV, blk);
    wr16(blk + TASK_PRIO, (uint16_t)prio);
    wr16(blk + TASK_SIZE, size);
    /* the original pushes entry at +$10E and saves that as sp */
    wr32(blk + TASK_SP, NewCoro(entry, 0));
    wr16(TaskCount, (uint16_t)(rd16(TaskCount) + 1));
    IntsOn();
    return blk;
}

/* $51BE, $51E2 */
uint32_t SpawnTaskMain(int16_t prio, uint16_t size, TaskFn entry)
{
    return SpawnTask(TaskListMain, prio, size, entry);
}

uint32_t SpawnTaskVbl(int16_t prio, uint16_t size, TaskFn entry)
{
    return SpawnTask(TaskListVbl, prio, size, entry);
}

/* $51C4. AllocMemWait never fails, so the retry never runs. */
uint32_t SpawnTaskVblRetry(int16_t prio, uint16_t size, TaskFn entry)
{
    uint32_t blk;
    while (!(blk = SpawnTaskVbl(prio, size, entry)))
        Yield();
    return blk;
}

/* Starting from a dump. A task parked in RAM has its original sp at +$E,
   and the long there is where its rts out of Yield would go: the entry
   address for a task that never ran (SpawnTask pushes it), else a return
   into whatever routine yielded. Each resume point below is the C for "carry
   on from that return": it reads its routine's frame from the old stack in
   the block, runs the rest of the routine, then resumes its own caller one
   frame up. The task's coroutine never sees the 68000 stack again. */

/* $5164, in WaitTicks after bsr Yield; 4(sp) is the target tick. */
static void WaitTicksResume(uint32_t sp)
{
    uint32_t until = rd32(sp + 4);
    while ((rd32(TickCount) - until) & 0x80000000u)
        Yield();
    Resume(sp + 8); /* addq.w #4,sp; rts */
}

/* $5174, in YieldN after bsr Yield; 4(sp) is the word count left. */
static void YieldNResume(uint32_t sp)
{
    uint16_t n = rd16(sp + 4);
    while (--n)
        Yield();
    Resume(sp + 6); /* addq.w #2,sp; rts */
}

/* A task that never ran: its entry address. */
#define ENTRY(name)                                                                                              \
    static void name##Entry(uint32_t sp)                                                                         \
    {                                                                                                            \
        (void)sp;                                                                                                \
        name();                                                                                                  \
    }
ENTRY(TaskRender)
ENTRY(TaskCopperSwap)
ENTRY(TaskMusic)
ENTRY(TaskCodeSum)
ENTRY(TaskPlayer)
ENTRY(TaskHud)

/* Grows as tasks are translated: one entry per task entry address and per
   return address after a call that can yield. */
static const struct {
    uint32_t addr;
    void (*fn)(uint32_t sp);
} ResumePoints[] = {
    {0x5164, WaitTicksResume},
    {0x5174, YieldNResume},
    {0x4A74, TaskRenderEntry},
    {0x4AA6, TaskRenderResume},
    {0x4AA8, TaskCopperSwapEntry},
    {0x4AD4, TaskCopperSwapResume},
    {0xF45A, TaskMusicEntry},
    {0xF4DE, TaskMusicResume},
    {0x4EE4, TaskCodeSumEntry},
    {0x4EFC, TaskCodeSumResume},
    {0xB23E, TaskPlayerEntry},
    {0xB248, TaskPlayerResume},
    {0xAED0, TaskHudEntry},
    {0xAED4, TaskHudResume},
    {0xAED6, TaskHudResume},
    {0xAEDA, TaskHudResume},
    {0xAEDE, TaskHudResume},
    {0xAEE2, TaskHudResume},
    {0xAEE6, TaskHudResume},
    {0xAEEA, TaskHudResume},
    {0xAEEE, TaskHudResume},
    {0xAEF2, TaskHudResume},
    {0xAEF6, TaskHudResume},
    {0xAEFA, TaskHudResume},
    {0xAEFE, TaskHudResume},
    {0xAF02, TaskHudResume},
    /* TaskGameFlow, from master1's frame 0 on */
    {0xBD00, BlitQueueWaitResume},
    {0x4C6C, TitleScreenResume},
    {0xBC6C, FadeInResume},
    {0x4C84, TitleScreenEndResume},
    {0x4484, GameFlowLoadResume},
    {0x44AE, GameFlowHiScoreResume},
};

void Resume(uint32_t sp)
{
    uint32_t at = rd32(sp);
    for (size_t i = 0; i < sizeof ResumePoints / sizeof *ResumePoints; i++)
        if (ResumePoints[i].addr == at) {
            ResumePoints[i].fn(sp);
            return;
        }
    Untranslated("resume point", at);
}

void TasksResume(void)
{
    static const uint32_t heads[3] = {TaskListMain, TaskListVbl, TaskList3};
    for (uint32_t h = 1; h < MAX_TASKS; h++)
        if (Coros[h]) {
            mco_destroy(Coros[h]);
            Coros[h] = NULL;
        }
    Running = Exited = 0;
    StopReason[0] = '\0';
    for (int i = 0; i < 3; i++)
        /* a head's +$E is the dispatcher's, rewritten by the next pass */
        for (uint32_t blk = rd32(heads[i]); blk && blk != heads[i]; blk = rd32(blk + TASK_NEXT))
            wr32(blk + TASK_SP, NewCoro(NULL, rd32(blk + TASK_SP)));
}
