/* Game core: translated routines, named after the originals. Register
   arguments become parameters; results that the original left in a0 or in
   the Z flag become return values. */
#ifndef RODLAND_CORE_H
#define RODLAND_CORE_H

#include "blit.h"
#include "paula.h"
#include "ram.h"
#include "reflog.h"

#include <stddef.h>

/* a5 in the original: the running task's block, or a list head while the
   scheduler itself runs. */
extern uint32_t CurrentTask;

/* Allocator, core.c. Blocks are 8-byte aligned; 0 means no memory. */
void MemInit(void);
uint32_t AllocMem(uint32_t size);
/* Called with each block AllocMem hands out, if set. Parity watches the
   track buffer with it. */
extern void (*AllocHook)(uint32_t addr, uint32_t size);
uint32_t AllocMemWait(uint32_t size);
void FreeMem(uint32_t addr, uint32_t size);

uint32_t RandomNext(void); /* core.c */

/* Scheduler, sched.c */
typedef void (*TaskFn)(void);
void TaskListsInit(void);
void RunTaskListMain(void);
void RunTaskListVbl(void);
void Yield(void);
void WaitTicks(int16_t ticks);
void WaitFrame(void);
int WaitTicksAbortable(int16_t ticks); /* nonzero: aborted, see sched.c */
void YieldN(uint16_t n);
int FireEdge(void); /* $4AE2 */
uint32_t SpawnTaskMain(int16_t prio, uint16_t size, TaskFn entry);
uint32_t SpawnTaskVbl(int16_t prio, uint16_t size, TaskFn entry);
uint32_t SpawnTaskVblRetry(int16_t prio, uint16_t size, TaskFn entry);
void TaskExit(void);

/* Drops every coroutine and any stop, then gives each block linked into a
   task list a coroutine that starts at the resume point named by the
   original sp at its +$E. Run after RAM is loaded from a dump. */
void TasksResume(void);
/* Carries on at the return address at sp, in the old 68000 stack: looks it
   up in sched.c's ResumePoints, or stops "untranslated: resume point". */
void Resume(uint32_t sp);

/* Bumped at each task's Yield with its block and call site; MainLoop
   compares it between passes. */
extern uint64_t YieldSites;

/* A named fatal stop. Inside a task it parks the task and the step returns
   STEP_STOPPED with the reason; outside one it prints and exits. */
void CoreStop(const char *fmt, ...);
const char *CoreStopReason(void); /* NULL until a stop */
/* "untranslated: <name> at $<addr>" */
void Untranslated(const char *name, uint32_t addr);

/* Translated tasks and routines. A ...Resume(sp) carries on at the return
   address at sp, as Resume does (see sched.c's ResumePoints). */

/* gfx.c: blits, the blit queue, copper lists, palette, text */
void BlitStart(uint32_t con, uint32_t masks, uint32_t c, uint32_t b, uint32_t a, uint32_t d, uint16_t cmod,
               uint16_t bmod, uint16_t amod, uint16_t dmod, uint16_t size);
void BlitQueueWait(void);
void ScreenClear(void);
void PaletteSet(uint32_t pal);
void FadeIn(void);
void TextPrint(uint32_t s);
void TextNumber(uint32_t value, uint16_t digits);
void PrintString(uint32_t s);
void TaskRender(void);
void TaskRenderResume(uint32_t sp);
void TaskCopperSwap(void);
void TaskCopperSwapResume(uint32_t sp);
void FadeInResume(uint32_t sp);

/* hud.c */
void TaskHud(void);
void TaskHudResume(uint32_t sp);

/* music.c */
void TaskMusic(void);
void TaskMusicResume(uint32_t sp);

/* bank.c: loader and sprite banks */
void BankRef(uint16_t bank);
void BankFreeUnused(void);
void BankLoadPending(void);

/* flow.c */
void TaskCodeSum(void);
void TaskCodeSumResume(uint32_t sp);
void TaskPlayer(void);
void TaskPlayerResume(uint32_t sp);
void BlitQueueWaitResume(uint32_t sp);
void TitleScreenResume(uint32_t sp);
void TitleScreenEndResume(uint32_t sp);
void GameFlowLoadResume(uint32_t sp);
void GameFlowHiScoreResume(uint32_t sp);

/* Frame step, hardware seams and startup, frame.c */
extern Paula paula;
extern Blitter blitter;
extern uint32_t Cop1lc; /* COP1LC as last written; the display model will read it */
extern uint32_t Frame;  /* VblHandler entries so far */
extern int MainPasses;  /* main-list passes in the last step */

/* Checks the disk is a supported release and every runtime pack unpacks to
   its PackTable size (or 2 more). Keeps a pointer to adf. Returns 0, or -1
   with the reason in err. */
int CoreLoadAdf(const uint8_t *adf, size_t len, char err[REFLOG_ERR_LEN]);
/* Copies a chip dump into RAM and restarts its tasks (TasksResume), if
   given, then seeds the Copylock key. */
void CoreSeedRam(const uint8_t *chip);
/* From cleared RAM to the first VblHandler entry, as parity --boot checks. */
void CoreBoot(void);
/* NULL for no log: no input, nominal load times. */
void CoreAttachInput(InputSource *src);

enum { STEP_SETTLED, STEP_CAPPED, STEP_STOPPED };
#define STEP_MAX_PASSES 64
/* One frame: its key events, VblHandler, then main-list passes until two in
   a row yield at the same sites. STEP_CAPPED: STEP_MAX_PASSES ran without
   settling; the core can still step. STEP_STOPPED: see CoreStopReason; the
   core can't. A DiskIo inside the passes runs more frames, so Frame can
   grow by more than 1. */
int CoreStep(void);

/* $E934, replaced by a sector copy from the ADF. d0 (the drive) is cleared
   on entry and a1 (the track buffer) isn't touched. */
uint32_t DiskIo(uint16_t sector, uint16_t count, uint16_t flags, uint32_t dest);

/* $EEEC: spins on DMACONR BBUSY. Blits are synchronous in the port, so the
   spin returns at once; BlitStart ($C3A4) drops its spin the same way. */
static inline void LoaderBlitWait(void) {}

/* A word write to $DFF000 + reg from translated code: blitter, COP1LC or
   Paula. Anything else stops the core. */
void CustomWrite(uint16_t reg, uint16_t value);

/* move.w #$0024,INTENA; addq.w #1,IntsOffNest ... subq.w #1,IntsOffNest;
   bne; move.w #$8020,INTENA. The INTENA writes are a no-op seam. */
static inline void IntsOff(void) { wr16(IntsOffNest, (uint16_t)(rd16(IntsOffNest) + 1)); }
static inline void IntsOn(void) { wr16(IntsOffNest, (uint16_t)(rd16(IntsOffNest) - 1)); }

#endif
