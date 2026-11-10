/* The Musashi differential harness (ADR 0005): runs an original routine on
   Musashi and its C translation on the core, from the same RAM, then
   compares RAM minus the parity mask, and the Paula write logs. Tests only;
   run from the source dir. Any trouble on the Musashi side (unexpected
   hardware access, runaway code) prints the reason and exits 1. */
#ifndef RODLAND_DIFF_H
#define RODLAND_DIFF_H

#include "core.h"
#include "m68k.h"

#include <stdio.h>

/* Musashi's RAM, Paula sink, blitter and COP1LC; the core's are ram, paula,
   blitter and Cop1lc. Custom-chip writes go to those (INTENA and INTREQ are
   taken and ignored), DMACONR reads 0 so BBUSY spins end, and nothing else
   outside RAM is allowed. */
extern uint8_t orig_ram[RAM_SIZE];
extern Paula orig_paula;
extern Blitter orig_blitter;
extern uint32_t orig_cop1lc;

#define ORIG_YIELD 0x5122u
/* Unmapped: a run stops before fetching it, whatever else it waits for. */
#define ORIG_SENTINEL 0xF00000u

/* Clears both RAMs, loads the file at addr into each (out/main.bin at $100,
   or a chip dump at 0), empties both Paula logs and resets Musashi with
   a6 = Vars and sp at the top of the supervisor stack. Returns -1 if the
   file can't be read, so the test can skip. */
int diff_load(const char *path, uint32_t addr);

/* Gives Musashi the port's DiskIo seam ($E934): a read copies sectors from
   adf (a write changes nothing), sets DiskHeadPos and returns 0, without
   running the trackloader. NULL turns it off. */
void diff_disk(const uint8_t *adf);

/* Copies the core's RAM to Musashi's, after a test has built its start state
   with core calls. */
void diff_sync(void);

/* Runs the original from entry, with the registers as set, until it returns
   to a sentinel pushed on the current sp. */
void orig_call(uint32_t entry);

/* Task code, with a5 the task's block and sp in it: runs until the task
   calls Yield (pc at ORIG_YIELD), or returns to an ORIG_SENTINEL the test
   pushed. If it's at Yield already, it first carries on from that call's
   return, as on the task's next turn. */
void orig_run_task(void);

static inline uint32_t orig_reg(m68k_register_t r) { return m68k_get_reg(NULL, r); }

/* The core's RAM against Musashi's as expected, named like parity's report,
   then the Paula logs (register and value, in order) and COP1LC. Prints
   differences to out and returns how many bytes and writes differ. */
uint32_t diff_compare(FILE *out);

#endif
