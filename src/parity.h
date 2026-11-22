/* The parity compare: one port RAM state against one reference frame, minus
   the parity mask. Shared by the parity runner and the Musashi tests. Steps
   nothing. */
#ifndef RODLAND_PARITY_H
#define RODLAND_PARITY_H

#include "reflog.h"

/* Exit codes. An untranslated stop is PARITY_DIFF too. */
enum { PARITY_OK = 0, PARITY_DIFF = 1, PARITY_ERROR = 2 };

/* re/symbols.txt, sorted by address, for naming differences. */
typedef struct {
    uint32_t addr;
    char name[64];
} Symbol;

typedef struct {
    Symbol *sym;
    uint32_t n;
} Symbols;

/* MainInit: lea $3632(a6),sp. The top of the supervisor stack, which the
   mask covers from below; the Musashi harness pushes its sentinel here. */
#define SUPER_SP_TOP 0x22ABAu

int symbols_load(Symbols *s, FILE *symbols, char err[REFLOG_ERR_LEN]);
void symbols_free(Symbols *s);

/* Sets mask[a] for each chip address the compare skips: +$E..+$111 of every
   block linked into TaskListMain, TaskListVbl or TaskList3 (heads too), the
   supervisor stack, VblRegSave, the text routines' scratch, and the track buffer
   [track, track + track_len). Reads the lists from port, a CHIP_LEN image. */
void parity_mask(const uint8_t *port, uint32_t track, uint32_t track_len, uint8_t mask[CHIP_LEN]);

/* Freed track buffers' bytes as the port held them when an allocation took
   the buffer over (ADR 0010). The new owner leaves some unwritten, and there
   the original still has its MFM, which the port never writes. Each byte
   stays masked while the port holds the value it had then. Zero it to start. */
typedef struct {
    uint8_t held[CHIP_LEN], val[CHIP_LEN];
} Residue;

/* Records [addr, addr + len) from port, a CHIP_LEN image. */
void residue_take(Residue *r, const uint8_t *port, uint32_t addr, uint32_t len);
/* Records an ended task's stack range in its block, +$E..+$111 (ADR 0011). */
void residue_take_task(Residue *r, const uint8_t *port, uint32_t blk);
/* After the port copied [src, src + len) to dst: each byte that is recorded
   and still held is recorded at dst too. */
void residue_copy(Residue *r, const uint8_t *port, uint32_t dst, uint32_t src, uint32_t len);
/* Sets bit 1 of mask[a] for each recorded byte port still holds. */
void residue_mask(const Residue *r, const uint8_t *port, uint8_t mask[CHIP_LEN]);

/* ScreenBlit's blit ($7700 bytes from Screen, ascending) when log has its
   sync point ($BBE4) in the frame before: the real blitter can still be at
   it at frame's VBL, the port's and the oracle's blits being instant (ADR
   0016). Sets bit 2 of mask[a] from the first byte of the rectangle where
   expected (a CHIP_LEN dump) differs from port to the rectangle's end; the
   part the blitter had reached is still compared. */
#define SYNC_SCREEN_BLIT 0xBBE4u
#define SCREEN_BLIT_LEN 0x7700u /* $E011: $380 rows of $22 bytes */
void blit_tail_mask(const InputLog *log, uint32_t frame, const uint8_t *port, const uint8_t *expected,
                    uint8_t mask[CHIP_LEN]);

/* Prints each run of unmasked differences in [start, start + len) as
   "Symbol+off: expected .. actual ..". port and expected hold that range.
   Returns the number of differing bytes; with out NULL, only counts. */
uint32_t parity_diff(FILE *out, const Symbols *syms, const uint8_t *port, const uint8_t *expected,
                     uint32_t start, uint32_t len, const uint8_t *mask);

/* One reference run's compares and coverage. Zero it, then set the fields
   above the line. */
typedef struct {
    Trace *trace;
    const Symbols *syms;
    FILE *out;
    uint32_t track, track_len; /* 0 length: no track buffer to mask */
    Residue *residue;          /* NULL: none */
    const InputLog *log;       /* NULL: no blit_tail_mask */
    /* ---- */
    uint32_t compared, gap, longest_gap;
    int has_good_chip;
    uint32_t last_good_chip;
} Parity;

/* Compares port (CHIP_LEN) against the reference at frame: tier 2 if the
   trace has that frame's chip dump, else tier 1. Unsettled frames are only
   counted. Call once per frame, in order. On a difference prints the report
   and returns PARITY_DIFF; PARITY_ERROR if the trace can't be read. After a
   match, each residue byte port still holds takes the reference's value and
   is residue no more (ADR 0015). */
int parity_frame(Parity *p, uint8_t *port, uint32_t frame);

/* Prints the coverage line, and a warning if an unsettled gap ran above 500
   frames. Returns status. */
int parity_finish(Parity *p, int status);

#endif
