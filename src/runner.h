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

/* The boot-path check: CoreBoot from cleared RAM, then compares all of chip
   RAM with <refdir>/chip_0.bin minus the boot residue. Returns PARITY_*.
   Until the boot path is translated, CoreBoot stops and the process exits 1. */
int parity_boot(const char *refdir, const Symbols *syms, FILE *out);

#endif
