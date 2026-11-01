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

    paula_frame(&p); /* 3 words of the old sample */
    assert(p.ch[0].ptr == 0x10006 && p.ch[0].remain == 5);
    paula_frame(&p); /* 7 */
    assert(p.ch[0].ptr == 0x1000E && p.ch[0].remain == 1);
    paula_frame(&p); /* 10: the old 8, then 2 of the new */
    assert(p.ch[0].ptr == 0x20004 && p.ch[0].remain == 2);
    paula_free(&p);
}

static void test_dma_off_stops(void)
{
    Paula p = {0};
    set_sample(&p, 2, 0x10000, 8);
    paula_write(&p, AUD0PER + 0x20, PER);
    paula_write(&p, DMACON, DMAF_SETCLR | DMAF_MASTER | 0x4);
    paula_frame(&p);

    paula_write(&p, DMACON, 0x4);
    assert(!p.ch[2].on);
    paula_frame(&p);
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
    paula_frame(&p);
    paula_frame(&p);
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

int main(void)
{
    test_dma_on_latches();
    test_new_sample_waits_for_loop_end();
    test_dma_off_stops();
    test_interrupt_writes_change_nothing();
    test_write_log_keeps_order();
    return 0;
}
