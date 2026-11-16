#undef NDEBUG /* the checks must run in every build type */
#include "paula.h"

#include <assert.h>

/* At period 10000 a word costs 20000 Paula clocks, and a PAL frame is
   3546895 / 50 = 70937.9 clocks: 3 words in frame 1, 7 by frame 2, 10 by
   frame 3. */
#define PER 10000

static void set_sample(Paula *p, int n, uint32_t lc, uint16_t len)
{
    uint16_t base = (uint16_t)(AUD0LCH + n * 0x10);
    paula_write(p, base, (uint16_t)(lc >> 16));
    paula_write(p, base + 2, (uint16_t)lc);
    paula_write(p, base + 4, len);
}

static void test_dma_on_latches(void)
{
    Paula p = {0};
    set_sample(&p, 1, 0x12340, 8);
    assert(!p.ch[1].on);

    paula_write(&p, DMACON, DMAF_SETCLR | DMAF_MASTER | 0x2);
    assert(p.ch[1].on);
    assert(p.ch[1].ptr == 0x12340);
    assert(p.ch[1].remain == 8);
    assert(!p.ch[0].on && !p.ch[2].on);
    paula_free(&p);
}

static void test_new_sample_waits_for_loop_end(void)
{
    Paula p = {0};
    set_sample(&p, 0, 0x10000, 8);
    paula_write(&p, AUD0PER, PER);
    paula_write(&p, DMACON, DMAF_SETCLR | DMAF_MASTER | 0x1);
    set_sample(&p, 0, 0x20000, 4);
    assert(p.ch[0].ptr == 0x10000 && p.ch[0].remain == 8);

    paula_frame(&p, NULL, NULL); /* 3 words of the old sample */
    assert(p.ch[0].ptr == 0x10006 && p.ch[0].remain == 5);
    paula_frame(&p, NULL, NULL); /* 7 */
    assert(p.ch[0].ptr == 0x1000E && p.ch[0].remain == 1);
    paula_frame(&p, NULL, NULL); /* 10: the old 8, then 2 of the new */
    assert(p.ch[0].ptr == 0x20004 && p.ch[0].remain == 2);
    paula_free(&p);
}

static void test_dma_off_stops(void)
{
    Paula p = {0};
    set_sample(&p, 2, 0x10000, 8);
    paula_write(&p, AUD0PER + 0x20, PER);
    paula_write(&p, DMACON, DMAF_SETCLR | DMAF_MASTER | 0x4);
    paula_frame(&p, NULL, NULL);

    paula_write(&p, DMACON, 0x4);
    assert(!p.ch[2].on);
    paula_frame(&p, NULL, NULL);
    assert(p.ch[2].ptr == 0x10006 && p.ch[2].remain == 5);

    /* the master bit gates every channel */
    set_sample(&p, 2, 0x20000, 4);
    paula_write(&p, DMACON, DMAF_SETCLR | 0x4);
    paula_write(&p, DMACON, DMAF_MASTER);
    assert(!p.ch[2].on);

    /* back on: a fresh latch, not a resume */
    paula_write(&p, DMACON, DMAF_SETCLR | DMAF_MASTER);
    assert(p.ch[2].on && p.ch[2].ptr == 0x20000 && p.ch[2].remain == 4);
    paula_free(&p);
}

static void test_interrupt_writes_change_nothing(void)
{
    Paula p = {0};
    set_sample(&p, 3, 0x10000, 8);
    paula_write(&p, AUD0PER + 0x30, PER);
    paula_write(&p, DMACON, DMAF_SETCLR | DMAF_MASTER | 0x8);
    Paula before = p;

    assert(paula_write(&p, INTENA, 0x8780));
    assert(paula_write(&p, INTREQ, 0x0780));
    assert(paula_write(&p, INTENA, 0x0780));
    assert(p.dmacon == before.dmacon);
    for (int n = 0; n < 4; n++) {
        assert(p.ch[n].on == before.ch[n].on);
        assert(p.ch[n].lc == before.ch[n].lc && p.ch[n].len == before.ch[n].len);
        assert(p.ch[n].ptr == before.ch[n].ptr && p.ch[n].remain == before.ch[n].remain);
    }
    paula_free(&p);
}

static void test_write_log_keeps_order(void)
{
    Paula p = {0};
    paula_write(&p, AUD0VOL, 64);
    paula_write(&p, INTREQ, 0x0080);
    paula_frame(&p, NULL, NULL);
    paula_frame(&p, NULL, NULL);
    paula_write(&p, DMACON, DMAF_SETCLR | DMAF_MASTER | 0x1);
    assert(!paula_write(&p, 0x180, 0x0FFF)); /* COLOR00: not ours, not logged */
    for (int i = 0; i < 1000; i++)
        paula_write(&p, AUD0PER, (uint16_t)i);

    assert(p.log_len == 1003);
    assert(p.log[0].reg == AUD0VOL && p.log[0].value == 64 && p.log[0].frame == 0);
    assert(p.log[1].reg == INTREQ && p.log[1].value == 0x0080 && p.log[1].frame == 0);
    assert(p.log[2].reg == DMACON && p.log[2].value == 0x8201 && p.log[2].frame == 2);
    for (int i = 0; i < 1000; i++)
        assert(p.log[3 + i].reg == AUD0PER && p.log[3 + i].value == i);
    paula_free(&p);
}

/* Mixer tests: samples in a 512 KB chip RAM, one PAL frame of output. */
static uint8_t chip[PAULA_CHIP_SIZE];
static int16_t pcm[2 * PAULA_FRAME_SAMPLES];

static void fill(uint32_t at, uint32_t n, int8_t a, int8_t b)
{
    for (uint32_t i = 0; i < n; i += 2) {
        chip[at + i] = (uint8_t)a;
        chip[at + i + 1] = (uint8_t)b;
    }
}

/* Channel n playing len words at at, period per, volume vol. */
static void play(Paula *p, int n, uint32_t at, uint16_t len, uint16_t per, uint16_t vol)
{
    set_sample(p, n, at, len);
    paula_write(p, (uint16_t)(AUD0PER + n * 0x10), per);
    paula_write(p, (uint16_t)(AUD0VOL + n * 0x10), vol);
    paula_write(p, DMACON, (uint16_t)(DMAF_SETCLR | DMAF_MASTER | 1 << n));
}

/* A byte of 64 at volume v comes out as 64 * v * 2 on its side (the mix
   scale: two full-volume channels on a side reach -32768 and never clip). */
static void test_volume_is_linear_and_clamps(void)
{
    static const uint16_t vol[] = {16, 32, 64, 100};
    static const int16_t want[] = {2048, 4096, 8192, 8192};
    fill(0x10000, 0x100, 64, 64);
    for (int i = 0; i < 4; i++) {
        Paula p = {0};
        play(&p, 0, 0x10000, 0x80, 1000, vol[i]);
        paula_frame(&p, chip, pcm);
        for (int s = 0; s < PAULA_FRAME_SAMPLES; s++)
            assert(pcm[2 * s] == want[i]);
        paula_free(&p);
    }
}

/* At period 1000 a byte lasts 1000 clocks, and an output sample is
   3546895 / 48000 = 73.9 of them: runs of 13 or 14 samples a byte, and the
   frame's 70937.9 clocks show bytes 0 to 70, so 70 changes. */
static void test_samples_per_byte(void)
{
    fill(0x10000, 0x200, 40, -40);
    Paula p = {0};
    play(&p, 0, 0x10000, 0x100, 1000, 64);
    paula_frame(&p, chip, pcm);
    assert(pcm[0] > 0);
    int changes = 0, run = 1;
    for (int s = 1; s < PAULA_FRAME_SAMPLES; s++) {
        if (pcm[2 * s] == pcm[2 * s - 2]) {
            run++;
            continue;
        }
        assert(pcm[2 * s] == -pcm[2 * s - 2]);
        assert(run == 13 || run == 14);
        changes++, run = 1;
    }
    assert(changes == 70);
    paula_free(&p);
}

/* Channels 0 and 3 on the left, 1 and 2 on the right, each only there. */
static void test_panning(void)
{
    static const int left[] = {1, 0, 0, 1};
    fill(0x10000, 0x100, 64, 64);
    for (int n = 0; n < 4; n++) {
        Paula p = {0};
        play(&p, n, 0x10000, 0x80, 1000, 64);
        paula_frame(&p, chip, pcm);
        for (int s = 0; s < PAULA_FRAME_SAMPLES; s++) {
            assert(pcm[2 * s] == (left[n] ? 8192 : 0));
            assert(pcm[2 * s + 1] == (left[n] ? 0 : 8192));
        }
        paula_free(&p);
    }
    /* full-volume extremes on both channels of a side don't wrap */
    fill(0x20000, 0x100, -128, -128);
    Paula p = {0};
    play(&p, 1, 0x20000, 0x80, 1000, 64);
    play(&p, 2, 0x20000, 0x80, 1000, 64);
    paula_frame(&p, chip, pcm);
    assert(pcm[1] == -32768 && pcm[0] == 0);
    paula_free(&p);
}

/* A one-word loop at period 1000 lasts 2000 clocks: samples 0 to 27 start
   before it ends (27 * 73.9 = 1995), 28 on after. LC written while it plays
   is only taken at that loop end. */
static void test_loop_end_takes_new_lc(void)
{
    fill(0x10000, 2, 10, 10);
    fill(0x20000, 2, 20, 20);
    Paula p = {0};
    play(&p, 0, 0x10000, 1, 1000, 64);
    set_sample(&p, 0, 0x20000, 1);
    paula_frame(&p, chip, pcm);
    for (int s = 0; s < PAULA_FRAME_SAMPLES; s++)
        assert(pcm[2 * s] == (s < 28 ? 1280 : 2560));
    paula_free(&p);

    /* without a new LC it wraps back to the same word */
    fill(0x10000, 2, 10, -10);
    p = (Paula){0};
    play(&p, 0, 0x10000, 1, 1000, 64);
    paula_frame(&p, chip, pcm);
    assert(pcm[0] == 1280 && pcm[2 * 14] == -1280 && pcm[2 * 28] == 1280);
    paula_free(&p);
}

/* No DMA, no sound: never started, or stopped mid-sample. */
static void test_dma_off_is_silent(void)
{
    fill(0x10000, 0x100, 64, 64);
    Paula p = {0};
    set_sample(&p, 0, 0x10000, 0x80);
    paula_write(&p, AUD0PER, 1000);
    paula_write(&p, AUD0VOL, 64);
    paula_frame(&p, chip, pcm);
    for (int s = 0; s < 2 * PAULA_FRAME_SAMPLES; s++)
        assert(pcm[s] == 0);

    paula_write(&p, DMACON, DMAF_SETCLR | DMAF_MASTER | 0x1);
    paula_frame(&p, chip, pcm);
    assert(pcm[0] == 8192);
    paula_write(&p, DMACON, 0x1);
    paula_frame(&p, chip, pcm);
    for (int s = 0; s < 2 * PAULA_FRAME_SAMPLES; s++)
        assert(pcm[s] == 0);
    paula_free(&p);
}

/* Frames run without a buffer leave the channels where frames with one do:
   the next frame mixed from each is the same. */
static void test_no_buffer_moves_the_same(void)
{
    for (uint32_t i = 0; i < 0x400; i++)
        chip[0x10000 + i] = (uint8_t)(i * 7);
    static int16_t other[2 * PAULA_FRAME_SAMPLES];
    Paula a = {0}, b = {0};
    static const uint16_t per[] = {124, 428, 1000, 3000};
    for (int n = 0; n < 4; n++) {
        play(&a, n, 0x10000 + 0x40u * n, (uint16_t)(0x13 + n), per[n], 64);
        play(&b, n, 0x10000 + 0x40u * n, (uint16_t)(0x13 + n), per[n], 64);
    }
    for (int f = 0; f < 5; f++) {
        paula_frame(&a, chip, pcm);
        paula_frame(&b, NULL, NULL);
    }
    paula_frame(&a, chip, pcm);
    paula_frame(&b, chip, other);
    for (int s = 0; s < 2 * PAULA_FRAME_SAMPLES; s++)
        assert(pcm[s] == other[s]);
    assert(a.frame == b.frame);
    paula_free(&a);
    paula_free(&b);
}

int main(void)
{
    test_volume_is_linear_and_clamps();
    test_samples_per_byte();
    test_panning();
    test_loop_end_takes_new_lc();
    test_dma_off_is_silent();
    test_no_buffer_moves_the_same();
    test_dma_on_latches();
    test_new_sample_waits_for_loop_end();
    test_dma_off_stops();
    test_interrupt_writes_change_nothing();
    test_write_log_keeps_order();
    return 0;
}
