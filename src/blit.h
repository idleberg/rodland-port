/* The blitter as the game drives it (ADR 0004): the A/B/C/D channels with
   shifts, first/last word masks, minterms and modulos, run to completion on
   the BLTSIZE write. No line or fill mode, no timing. */
#ifndef RODLAND_BLIT_H
#define RODLAND_BLIT_H

#include <stdint.h>

/* Register offsets from $DFF000 */
#define BLTCON0 0x040
#define BLTCON1 0x042
#define BLTAFWM 0x044
#define BLTALWM 0x046
#define BLTCPTH 0x048
#define BLTBPTH 0x04C
#define BLTAPTH 0x050
#define BLTDPTH 0x054
#define BLTSIZE 0x058
#define BLTCMOD 0x060
#define BLTBMOD 0x062
#define BLTAMOD 0x064
#define BLTDMOD 0x066
#define BLTCDAT 0x070
#define BLTBDAT 0x072
#define BLTADAT 0x074

typedef struct {
    uint16_t con0, con1, afwm, alwm;
    uint32_t pt[4]; /* C, B, A, D, in register order */
    int16_t mod[4]; /* C, B, A, D */
    uint16_t cdat, bdat, adat;
    uint16_t aold, bold; /* the shifters' previous words, kept across blits */
} Blitter;

/* A 16-bit write at offset reg. A BLTSIZE write runs the blit on mem, a
   512 KB chip image. Returns 0 if reg isn't a blitter register; stops the
   program on a mode the model doesn't have (line, fill). */
int blit_write(Blitter *b, uint8_t *mem, uint16_t reg, uint16_t value);

#endif
