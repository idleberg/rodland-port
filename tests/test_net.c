#undef NDEBUG /* the checks must run in every build type */
#include "net.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define PORT 47777 /* not the default, so a running rodland doesn't clash */

static const uint8_t Sha[32] = {1, 2, 3};
static uint64_t Ms;

/* Pumps both peers, 1 ms a round, until done() or 2 s pass. */
static int pump_until(Net *h, Net *j, int (*done)(Net *, Net *))
{
    for (int i = 0; i < 2000; i++, Ms++) {
        net_pump(h, Ms);
        net_pump(j, Ms);
        if (done(h, j))
            return 1;
    }
    return 0;
}

static int both_connected(Net *h, Net *j) { return net_connected(h) && net_connected(j); }

static void connect(Net **h, Net **j, int delay)
{
    char err[NET_ERR_LEN];
    *h = net_host(PORT, delay, Sha, err);
    if (!*h)
        fprintf(stderr, "%s\n", err);
    assert(*h);
    char addr[32];
    snprintf(addr, sizeof addr, "127.0.0.1:%d", PORT);
    *j = net_join(addr, Sha, err);
    if (!*j)
        fprintf(stderr, "%s\n", err);
    assert(*j);
    assert(pump_until(*h, *j, both_connected));
}

static void test_joiner_learns_the_hosts_delay(void)
{
    Net *h, *j;
    connect(&h, &j, 5);
    assert(net_delay(h) == 5 && net_delay(j) == 5);
    net_close(h);
    net_close(j);
}

static NetInput input(uint8_t joy, uint8_t key)
{
    NetInput in = {.joy = joy};
    if (key)
        in.keys[in.nkeys++] = key;
    return in;
}

static Net *Waiting;
static uint32_t WaitStep;
static int arrived(Net *h, Net *j)
{
    (void)h, (void)j;
    NetInput out[2];
    return net_inputs(Waiting, WaitStep, out);
}

/* Both peers see the same pair for every Step: the host's first, empty
   before the delay, each peer's own input delay Steps after it queued it. */
static void test_peers_play_the_same_inputs(void)
{
    Net *h, *j;
    connect(&h, &j, 2);
    for (uint32_t s = 0; s < 200; s++) {
        NetInput hin = input((uint8_t)(s & 0x8F), s % 7 ? 0 : 0x19);
        NetInput jin = input((uint8_t)(~s & 0x8F), s % 5 ? 0 : 0x45);
        assert(net_local(h, s, &hin) == 1 && net_local(h, s, &hin) == 0); /* once per step */
        assert(net_local(j, s, &jin) == 1);
        NetInput ho[2], jo[2];
        Waiting = h, WaitStep = s;
        assert(pump_until(h, j, arrived));
        Waiting = j;
        assert(pump_until(h, j, arrived));
        assert(net_inputs(h, s, ho) == 1 && net_inputs(j, s, jo) == 1);
        assert(memcmp(ho, jo, sizeof ho) == 0);
        if (s < 2)
            assert(ho[0].joy == 0 && ho[0].nkeys == 0 && ho[1].joy == 0 && ho[1].nkeys == 0);
        else {
            uint32_t q = s - 2; /* queued then */
            assert(ho[0].joy == (q & 0x8F) && ho[1].joy == (~q & 0x8F));
            assert(ho[0].nkeys == (q % 7 ? 0 : 1) && ho[1].nkeys == (q % 5 ? 0 : 1));
            assert(!ho[0].nkeys || ho[0].keys[0] == 0x19);
            assert(!ho[1].nkeys || ho[1].keys[0] == 0x45);
        }
    }
    net_close(h);
    net_close(j);
}

/* A peer that hasn't queued its input for a Step holds the other one there. */
static void test_a_missing_input_stalls(void)
{
    Net *h, *j;
    connect(&h, &j, 1);
    NetInput none = {0}, out[2];
    for (int i = 0; i < 50; i++, Ms++)
        net_pump(h, Ms), net_pump(j, Ms);
    assert(net_inputs(h, 0, out) == 1); /* before the delay: no wait */
    net_local(h, 0, &none);             /* the joiner never queues step 1's */
    for (int i = 0; i < 50; i++, Ms++)
        net_pump(h, Ms), net_pump(j, Ms);
    assert(net_inputs(h, 1, out) == 0);
    assert(net_inputs(j, 1, out) == 0); /* nor has it its own */
    net_close(h);
    net_close(j);
}

int main(void)
{
    test_joiner_learns_the_hosts_delay();
    test_peers_play_the_same_inputs();
    test_a_missing_input_stalls();
    puts("net: ok");
    return 0;
}
