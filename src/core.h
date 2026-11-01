/* Game core: translated routines, named after the originals. Register
   arguments become parameters; results that the original left in a0 or in
   the Z flag become return values. */
#ifndef RODLAND_CORE_H
#define RODLAND_CORE_H

#include "ram.h"

/* a5 in the original: the running task's block, or a list head while the
   scheduler itself runs. */
extern uint32_t CurrentTask;

/* Allocator, core.c. Blocks are 8-byte aligned; 0 means no memory. */
void MemInit(void);
uint32_t AllocMem(uint32_t size);
uint32_t AllocMemWait(uint32_t size);
void FreeMem(uint32_t addr, uint32_t size);

/* Scheduler, sched.c */
typedef void (*TaskFn)(void);
void TaskListsInit(void);
void RunTaskListMain(void);
void RunTaskListVbl(void);
void Yield(void);
void WaitTicks(int16_t ticks);
void WaitFrame(void);
int WaitTicksAbortable(int16_t ticks); /* nonzero: aborted, see sched.c */
uint32_t SpawnTaskMain(int16_t prio, uint16_t size, TaskFn entry);
uint32_t SpawnTaskVbl(int16_t prio, uint16_t size, TaskFn entry);
uint32_t SpawnTaskVblRetry(int16_t prio, uint16_t size, TaskFn entry);
void TaskExit(void);

/* A routine the core reached but doesn't have yet. Doesn't return. */
void Untranslated(const char *name, uint32_t addr);

/* move.w #$0024,INTENA; addq.w #1,IntsOffNest ... subq.w #1,IntsOffNest;
   bne; move.w #$8020,INTENA. The INTENA writes are a no-op seam. */
static inline void IntsOff(void) { wr16(IntsOffNest, (uint16_t)(rd16(IntsOffNest) + 1)); }
static inline void IntsOn(void) { wr16(IntsOffNest, (uint16_t)(rd16(IntsOffNest) - 1)); }

#endif
