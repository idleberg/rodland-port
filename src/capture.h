/* The capture driver's bookkeeping (tools/capture.c): parsing FS-UAE's
   debugger output and turning breakpoint hits into an input log and a
   reference trace (spec: port loop and verification harness, § Capture
   driver). Nothing here talks to FS-UAE, so it's testable without it. */
#ifndef RODLAND_CAPTURE_H
#define RODLAND_CAPTURE_H

#include "reflog.h"

typedef struct {
    uint32_t bp;    /* "Breakpoint at <addr>", 0 if the text has none */
    uint32_t d0, d1, d2, a7; /* from the register dump printed with the hit */
    long vsync;     /* the vsync the emulator is in, see debug_parse_stop */
} DebugStop;

/* Parses the text FS-UAE printed between two debugger prompts. While a
   recording plays back, FS-UAE prints "<vsync>/<line> (...)" lines and ends
   each vsync with "- <checksum>"; s->vsync follows them, starting from
   vsync. After the recording's end they stop and s->vsync stays put. */
void debug_parse_stop(const char *text, long vsync, DebugStop *s);
/* The 16 bytes of an "m <addr> 1" line. 0, or -1 if the text has none. */
int debug_parse_mem(const char *text, uint32_t addr, uint8_t out[16]);

/* Hits on VblHandler ($BD08), from frame 0 on. Hit k reads the JoyPort
   bytes frame k-1 wrote, so frame k is closed by hit k+1 and the last hit
   only closes the frame before it. */
typedef struct {
    InputLog log;   /* the closed frames; header left to the caller */
    uint32_t nhits;
    uint32_t *pc;   /* interrupted PC per hit */
    InputFrame pending; /* the frame of the last hit, closed by the next */
    uint8_t keys[INPUT_MAX_KEYS], nkeys; /* since the last hit */
} Capture;

void capture_init(Capture *c);
void capture_free(Capture *c);
/* Returns 0, or -1 when out of memory or past INPUT_MAX_KEYS. */
int capture_hit(Capture *c, uint32_t pc, uint8_t joy1, uint8_t joy0);
int capture_key(Capture *c, uint8_t code); /* decoded at $B908 */
void capture_overrun(Capture *c, int vertb); /* INTREQR VERTB as $BD44 read it */
int capture_load(Capture *c, uint32_t frame, uint32_t vbls, uint32_t sector, uint32_t count); /* a DiskIo call */
int capture_sync(Capture *c, uint32_t frame, uint32_t addr); /* a sync point reached */

/* Sets each load's busy count (see reflog.h) from the settled flags and
   trace pcs, one per log->nframes: up to the next settled frame, or one
   where the VBL caught TaskHud (trace_hud_site); 0 when another load or a
   sync point comes first. */
void capture_busy(const uint8_t *settled, const uint32_t *pc, InputLog *log);

/* Marks the frames that get a tier 2 dump: frame 0 (settled or not), the first settled frame
   at or after each 50-frame mark, and the first settled frame after each
   DiskIo return. pick holds log->nframes entries. */
void capture_tier2(const uint8_t *settled, const InputLog *log, uint8_t *pick);

/* FS-UAE's floppy write overlay for emu/rodland.fs-uae with adf in drive 0:
   <home>/Documents/FS-UAE/Save States/rodland/<adf's name less .adf>.sdf.
   The original's high-score saves land there and later runs read them back,
   so every master run starts with it removed (mise.toml's record task too).
   Removes it: 0 when it's gone or was never there, else -1 with errno set. */
int capture_remove_overlay(const char *home, const char *adf);

/* Splits the text of emu/<run>.fs-uae-args, the FS-UAE options a run was
   recorded with (one per line; blank and '#' lines skipped), in place into
   argv. Returns the count, or -1 past max. */
int capture_split_args(char *text, char **argv, int max);

#endif
