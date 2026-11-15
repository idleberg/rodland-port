/* The display model (ADR 0004): the frame a copper list draws, as a pure
   function of chip RAM and COP1LC. It runs the list's MOVEs and WAITs line
   by line and handles only the registers Rodland's lists write (re/notes.md,
   "Display"): any other write is a stop. No cycle timing, no SDL. */
#ifndef RODLAND_DISPLAY_H
#define RODLAND_DISPLAY_H

#include <stdint.h>

#define DISPLAY_RAM 0x80000u /* the chip RAM image, from address 0 */
/* The frame: PAL low resolution, 320 x 256 from beam position ($81, $2C).
   Outside the display window it shows COLOR00, as the border does. */
#define DISPLAY_W 320
#define DISPLAY_H 256
#define DISPLAY_LEFT 0x81
#define DISPLAY_TOP 0x2C
#define DISPLAY_ERR_LEN 160

/* Fills out with 0xRRGGBB pixels, rows top down, 12-bit colours widened as
   FS-UAE does (each nibble n to n * $11). Returns 0, or -1 with the stop in
   err: the register written (or the instruction) and its list address. out
   is partial then. */
int DisplayRender(const uint8_t ram[DISPLAY_RAM], uint32_t cop1lc, uint32_t out[DISPLAY_W * DISPLAY_H],
                  char err[DISPLAY_ERR_LEN]);

#endif
