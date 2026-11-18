/* The parity runner behind tools/parity.c: steps the core through an input
   log from a reference run's frame-0 dump and compares at each step start. */
#ifndef RODLAND_RUNNER_H
#define RODLAND_RUNNER_H

#include "parity.h"

/* Seeds the core from <refdir>/chip_<from>.bin, then steps log's frames from
   there (input_seek skips the loads and syncs before it), calling
   parity_frame before each step (and for frames a DiskIo ran inside one).
   Stops at the first difference or core stop. The core's ADF must already
   be loaded. Also fails when slow_first.bin and slow_last.bin in refdir
   differ. Prints the report and coverage line to out. Returns PARITY_*. */
int parity_run(const InputLog *log, const char *refdir, uint32_t from, const Symbols *syms, FILE *out);

/* Called after each of parity_run's steps that didn't stop, with the Frame
   it started on (it ran Frame - at frames) and its host time in ns, the
   parity compares not counted. NULL: none. The frame-cost replay's seam. */
extern void (*RunnerStepHook)(uint32_t at, uint64_t ns);

/* A monotonic host clock, in ns. */
uint64_t host_ns(void);

/* The boot-path check: CoreBoot from cleared RAM, TaskHud synced to the
   reference's site at frame 0, then compares all of chip RAM with
   <refdir>/chip_0.bin minus the parity mask and the boot residue (ADR 0013).
   The core's ADF must already be loaded. Returns PARITY_*. */
int parity_boot(const char *refdir, const Symbols *syms, FILE *out);

#endif
