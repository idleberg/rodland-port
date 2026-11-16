/* Paula as the sound driver sees it (ADR 0007): the audio registers, the
   DMACON enable bits, the DMA counters that LC/LEN latch into, and a mixer:
   no interpolation, no filter, channels 0 and 3 left, 1 and 2 right. */
#ifndef RODLAND_PAULA_H
#define RODLAND_PAULA_H

#include <stddef.h>
#include <stdint.h>

/* Register offsets from $DFF000; channel n's block is at AUD0 + n * $10.
   ponytail: unprefixed Amiga names, prefix with PAULA_ if they clash with the
   Musashi glue or another header. */
#define DMACON 0x096
#define INTENA 0x09A
#define INTREQ 0x09C
#define AUD0LCH 0x0A0
#define AUD0LCL 0x0A2
#define AUD0LEN 0x0A4
#define AUD0PER 0x0A6
#define AUD0VOL 0x0A8
#define AUD0DAT 0x0AA

#define DMAF_SETCLR 0x8000
#define DMAF_MASTER 0x0200

typedef struct {
    uint32_t lc; /* as written; the counters only see it at DMA start and loop end */
    uint16_t len, per, vol;
    int on;          /* DMACON master and channel bit both set */
    uint32_t ptr;    /* next word DMA fetches */
    uint32_t remain; /* words left before the loop end reload */
    uint64_t clock;  /* Paula clocks into the playing byte, scaled by 50 */
    int odd;         /* playing the low byte of the word at ptr */
} PaulaChannel;

typedef struct {
    uint16_t reg; /* offset from $DFF000 */
    uint16_t value;
    uint32_t frame;
} PaulaWrite;

typedef struct {
    PaulaChannel ch[4];
    uint16_t dmacon;
    uint32_t frame;
    /* every accepted write, in order; the owner may reset log_len */
    PaulaWrite *log;
    size_t log_len, log_cap;
} Paula;

/* A zeroed Paula is a reset one. */
void paula_free(Paula *p);

/* A 16-bit write at offset reg (a long write is two, high word first).
   Returns 0 and changes nothing if reg isn't a register the sink takes. */
int paula_write(Paula *p, uint16_t reg, uint16_t value);

#define PAULA_RATE 48000 /* host output rate, Hz */
#define PAULA_FRAME_SAMPLES (PAULA_RATE / 50) /* stereo samples per PAL frame */
#define PAULA_CHIP_SIZE 0x80000u /* sample addresses wrap at 512 KB */

/* Runs the channels' DMA for one PAL frame (1/50 s) at their current
   periods, reloading at loop ends, then counts the frame. With out, also
   mixes the frame from chip (PAULA_CHIP_SIZE bytes) into out:
   PAULA_FRAME_SAMPLES interleaved left, right signed 16-bit samples. Without
   it, chip isn't read and the counters move just the same. */
void paula_frame(Paula *p, const uint8_t *chip, int16_t *out);

#endif
