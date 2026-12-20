#undef NDEBUG /* the checks must run in every build type */
#include "net.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Sock;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
#define INVALID_SOCKET (-1)
#define closesocket close
#endif

#define PORT 47777 /* not the default, so a running rodland doesn't clash */

static const uint8_t Sha[32] = {1, 2, 3};
static const uint8_t Table[HISCORES_LEN] = {0x0F, 0x42, 0x40, [511] = 0xA5}; /* the host's high scores */
static uint64_t Ms;

static void set_drop(const char *percent)
{
#ifdef _WIN32
    _putenv_s("RODLAND_NET_DROP", percent);
#else
    setenv("RODLAND_NET_DROP", percent, 1);
#endif
}

/* A bare UDP socket playing the joiner, so the tests see the wire format
   itself. Open it after the host: on Windows that starts Winsock. */
typedef struct {
    Sock s;
    struct sockaddr_in host;
} Raw;

static Raw raw_open(void)
{
    Raw r = {0};
    r.s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in any = {0};
    any.sin_family = AF_INET;
    assert(bind(r.s, (struct sockaddr *)&any, sizeof any) == 0);
#ifdef _WIN32
    u_long on = 1;
    assert(ioctlsocket(r.s, FIONBIO, &on) == 0);
#else
    assert(fcntl(r.s, F_SETFL, fcntl(r.s, F_GETFL) | O_NONBLOCK) == 0);
#endif
    r.host.sin_family = AF_INET;
    r.host.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    r.host.sin_port = htons(PORT);
    return r;
}

static void raw_send(Raw *r, const uint8_t *p, int len)
{
    assert(sendto(r->s, (const char *)p, len, 0, (struct sockaddr *)&r->host, sizeof r->host) == len);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

static void nap(void)
{
#ifdef _WIN32
    Sleep(1);
#else
    usleep(1000);
#endif
}

/* Pumps the host, 1 ms a round in real time too (loopback isn't instant),
   until it sends a datagram of len bytes starting with want's first head;
   that datagram, or NULL after 500 ms. */
static const uint8_t *host_sends(Net *h, Raw *r, const uint8_t *want, int head, int len)
{
    static uint8_t p[2048];
    for (int i = 0; i < 500; i++, Ms++) {
        net_pump(h, Ms);
        for (int got; (got = (int)recv(r->s, (char *)p, sizeof p, 0)) >= 0;)
            if (got == len && !memcmp(p, want, head))
                return p;
        nap();
    }
    return NULL;
}

/* The READY the host sends: the version, the delay, then its table. */
static uint8_t Ready[7 + HISCORES_LEN] = {2, 'R', 'O', 'D', 'L', 4};

static const uint8_t *ready_packet(int delay)
{
    Ready[6] = (uint8_t)delay;
    memcpy(Ready + 7, Table, sizeof Table);
    return Ready;
}

static void raw_hello(Raw *r)
{
    uint8_t h[38] = {1, 'R', 'O', 'D', 'L', 4};
    memcpy(h + 6, Sha, 32);
    raw_send(r, h, sizeof h);
}

/* Sends a HELLO that's this one with p's first bytes; the reason the host's
   REJECT gives, or NULL after 500 ms. */
static const char *host_rejects(Net *h, Raw *r, const char *p, int n)
{
    static char why[200];
    uint8_t hello[38] = {1, 'R', 'O', 'D', 'L', 4}, got[200];
    memcpy(hello + 6, Sha, 32);
    memcpy(hello, p, (size_t)n);
    raw_send(r, hello, sizeof hello);
    for (int i = 0; i < 500; i++, Ms++) {
        net_pump(h, Ms);
        int len = (int)recv(r->s, (char *)got, sizeof got - 1, 0);
        if (len >= 5 && !memcmp(got, "\4RODL", 5)) {
            memcpy(why, got + 5, (size_t)len - 5), why[len - 5] = 0;
            return why;
        }
        nap();
    }
    return NULL;
}

/* The host's INPUT with this header and hash: its n records, or NULL if
   none came. */
static const uint8_t *host_sends_hashed(Net *h, Raw *r, uint32_t next, uint32_t first, uint32_t hash_step,
                                        uint32_t hash, int n)
{
    uint8_t head[18] = {3};
    put32(head + 1, next), put32(head + 5, first), put32(head + 9, hash_step), put32(head + 13, hash);
    head[17] = (uint8_t)n;
    const uint8_t *p = host_sends(h, r, head, sizeof head, 18 + n * 18);
    return p ? p + 18 : NULL;
}

/* The same, before any hash. */
static const uint8_t *host_sends_input(Net *h, Raw *r, uint32_t next, uint32_t first, int n)
{
    return host_sends_hashed(h, r, next, first, 0, 0, n);
}

/* The raw joiner's input for a Step: salt tells a resend from the first. */
static uint8_t raw_joy(uint32_t step, uint8_t salt) { return (uint8_t)(step ^ salt); }

static void raw_input(Raw *r, uint32_t next, uint32_t first, int n, uint8_t salt)
{
    uint8_t p[18 + 64 * 18] = {3};
    put32(p + 1, next), put32(p + 5, first), p[17] = (uint8_t)n;
    for (int i = 0; i < n; i++) {
        uint8_t *rec = p + 18 + i * 18;
        rec[0] = raw_joy(first + (uint32_t)i, salt), rec[1] = 1, rec[2] = (uint8_t)(first + (uint32_t)i);
    }
    raw_send(r, p, 18 + n * 18);
}

/* A host with the raw socket as its joiner, past the handshake. */
static Net *raw_pair(Raw *r, int delay)
{
    char err[NET_ERR_LEN];
    Net *h = net_host(PORT, delay, Sha, Table, err);
    assert(h);
    *r = raw_open();
    raw_hello(r);
    assert(host_sends(h, r, ready_packet(delay), sizeof Ready, sizeof Ready));
    return h;
}

static void raw_close(Net *h, Raw *r)
{
    closesocket(r->s);
    net_close(h);
}

/* The host's joy for a Step, as the wire tests queue it. */
static void host_queues(Net *h, uint32_t from, uint32_t to)
{
    for (uint32_t s = from; s < to; s++) {
        NetInput in = {.joy = (uint8_t)(s + (uint32_t)net_delay(h))};
        assert(net_local(h, s, &in) == 1);
    }
}

/* The joiner's input for a Step as the host has it: -1 if not in. */
static int host_has(Net *h, uint32_t step)
{
    NetInput out[2];
    return net_inputs(h, step, out) ? out[1].joy : -1;
}

/* Byte for byte: a HELLO gets READY with the delay and the host's table, and
   INPUT carries the Step needed next, then every unacked input from the first one. */
static void test_the_wire_format(void)
{
    Raw r;
    Net *h = raw_pair(&r, 2);
    assert(host_sends_input(h, &r, 2, 2, 0));
    NetInput a = {.joy = 0x81, .nkeys = 2, .keys = {0x19, 0x45}}, b = {.joy = 0x02};
    net_local(h, 0, &a);
    net_local(h, 1, &b);
    const uint8_t *rec = host_sends_input(h, &r, 2, 2, 2);
    assert(rec);
    static const uint8_t want[36] = {0x81, 2, 0x19, 0x45, [18] = 0x02};
    assert(!memcmp(rec, want, sizeof want));

    raw_input(&r, 2, 2, 3, 0x55); /* the joiner's for Steps 2..4 */
    assert(host_sends_input(h, &r, 5, 2, 2));
    NetInput out[2];
    assert(net_inputs(h, 2, out) && out[0].joy == 0x81 && out[0].nkeys == 2 && out[0].keys[1] == 0x45);
    assert(out[1].joy == raw_joy(2, 0x55) && out[1].nkeys == 1 && out[1].keys[0] == 2);
    assert(host_has(h, 3) == raw_joy(3, 0x55));
    assert(host_has(h, 4) == -1); /* the host's own for 4 isn't queued */
    assert(net_inputs(h, 1, out) && !out[0].joy && !out[1].joy && !out[0].nkeys && !out[1].nkeys);

    raw_input(&r, 4, 5, 0, 0); /* acks the host's 2 and 3 */
    assert(host_sends_input(h, &r, 5, 4, 0));
    raw_input(&r, 3, 5, 0, 0); /* a stale ack, overtaken */
    raw_input(&r, 4, 5, 1, 0x55);
    assert(host_sends_input(h, &r, 6, 4, 0));
    raw_close(h, &r);
}

/* Only the next Step in order is kept: a resend of what's in, or a record
   past a gap, is dropped, and the ack waits for the gap to fill. */
static void test_duplicate_and_stale_records_are_dropped(void)
{
    Raw r;
    Net *h = raw_pair(&r, 0);
    host_queues(h, 0, 10);
    raw_input(&r, 10, 0, 3, 0xA0);
    assert(host_sends_input(h, &r, 3, 10, 0));
    raw_input(&r, 10, 0, 3, 0xB0); /* a duplicate */
    raw_input(&r, 10, 2, 3, 0xB0); /* overlaps: 2 stale, 3 and 4 new */
    assert(host_sends_input(h, &r, 5, 10, 0));
    for (uint32_t s = 0; s < 5; s++)
        assert(host_has(h, s) == raw_joy(s, s < 3 ? 0xA0 : 0xB0));

    raw_input(&r, 10, 6, 2, 0xC0); /* 6 and 7 overtook 5 */
    raw_input(&r, 10, 5, 1, 0xC0);
    assert(host_sends_input(h, &r, 6, 10, 0));
    assert(host_has(h, 6) == -1);
    raw_input(&r, 10, 5, 3, 0xD0); /* the resend fills it */
    assert(host_sends_input(h, &r, 8, 10, 0));
    assert(host_has(h, 5) == raw_joy(5, 0xC0) && host_has(h, 7) == raw_joy(7, 0xD0));
    raw_close(h, &r);
}

/* A packet carries the oldest 64 unacked inputs; past 128 Steps both rings
   wrap and still hand back the right Step's input. */
static void test_64_records_a_packet_and_the_rings_wrap(void)
{
    Raw r;
    Net *h = raw_pair(&r, 2);
    host_queues(h, 0, 100); /* Steps 2..101 */
    const uint8_t *rec = host_sends_input(h, &r, 2, 2, 64);
    assert(rec);
    for (int i = 0; i < 64; i++)
        assert(rec[i * 18] == (uint8_t)(2 + i));
    raw_input(&r, 66, 2, 64, 0x55); /* acks 2..65, sends 2..65 */
    assert((rec = host_sends_input(h, &r, 66, 66, 36)) && rec[35 * 18] == 101);

    host_queues(h, 100, 150); /* Steps 102..151: 128 on wrap */
    assert((rec = host_sends_input(h, &r, 66, 66, 64)));
    for (int i = 0; i < 64; i++)
        assert(rec[i * 18] == (uint8_t)(66 + i));
    raw_input(&r, 130, 66, 64, 0x55);
    raw_input(&r, 130, 130, 22, 0x55);
    assert((rec = host_sends_input(h, &r, 152, 130, 22)));
    for (int i = 0; i < 22; i++)
        assert(rec[i * 18] == (uint8_t)(130 + i));
    NetInput out[2];
    for (uint32_t s = 24; s < 152; s++) /* the ring's last 128 */
        assert(net_inputs(h, s, out) && out[0].joy == (uint8_t)s && out[1].joy == raw_joy(s, 0x55));
    raw_close(h, &r);
}

/* INPUT carries the latest hash the host took, FNV-1a of the RAM given. */
static void test_input_carries_the_latest_hash(void)
{
    Raw r;
    Net *h = raw_pair(&r, 2);
    net_hash(h, 50, 0x123, (const uint8_t *)"a", 1);
    assert(host_sends_hashed(h, &r, 2, 2, 50, 0xE40C292Cu, 0)); /* FNV-1a("a") */
    net_hash(h, 100, 0x234, (const uint8_t *)"foobar", 6);
    assert(host_sends_hashed(h, &r, 2, 2, 100, 0xBF9CF968u, 0)); /* FNV-1a("foobar") */
    raw_close(h, &r);
}

/* The hash --hash-at-end prints is the same FNV-1a, by the published vectors. */
static void test_fnv1a_matches_the_reference_vectors(void)
{
    assert(net_fnv1a((const uint8_t *)"", 0) == 0x811C9DC5u);
    assert(net_fnv1a((const uint8_t *)"a", 1) == 0xE40C292Cu);
    assert(net_fnv1a((const uint8_t *)"foobar", 6) == 0xBF9CF968u);
}

/* Without a fixed delay the host pings the joiner (PING: u8 6, u32 the
   host's ms) every 20 ms for 2 s after its first HELLO, the joiner echoes
   each (PONG: u8 7, the same u32), and only then comes READY, with the
   delay from the round trips. This joiner echoes 260 ms early: an AWDL link. */
static void test_the_auto_delay_handshake(void)
{
    char err[NET_ERR_LEN];
    Net *h = net_host(PORT, NET_AUTO_DELAY, Sha, Table, err);
    assert(h);
    Raw r = raw_open();
    raw_hello(&r);
    uint64_t from = Ms;
    int pings = 0, ready = 0;
    uint8_t p[sizeof Ready];
    for (; !ready && Ms - from < 3000; Ms += 5) {
        net_pump(h, Ms);
        for (int got; (got = (int)recv(r.s, (char *)p, sizeof p, 0)) >= 0;) {
            if (got == 5 && p[0] == 6) {
                uint32_t sent = (uint32_t)p[1] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 8 | p[4];
                assert(sent >= from && sent <= Ms); /* the ms it went at */
                uint8_t pong[5] = {7};
                put32(pong + 1, sent - 260);
                raw_send(&r, pong, sizeof pong);
                pings++;
            } else if (got == (int)sizeof Ready && !memcmp(p, ready_packet(p[6]), sizeof Ready)) {
                assert(p[6] == 8 && Ms - from >= 2000);
                ready = 1;
            }
        }
        if (Ms - from == 500)
            raw_hello(&r); /* one mid-probe gets no READY yet */
        nap();
    }
    assert(ready && pings >= 90 && pings <= 110);
    assert(net_connected(h) && net_delay(h) == 8);
    uint32_t median, p95;
    assert(net_ping(h, &median, &p95) && median >= 260 && median < 280 && p95 >= 260 && p95 < 280);
    raw_close(h, &r);
}

/* With every outgoing packet dropped, a HELLO gets no READY. */
static void test_drop_all_answers_nothing(void)
{
    char err[NET_ERR_LEN];
    set_drop("100");
    Net *h = net_host(PORT, 2, Sha, Table, err);
    set_drop("0");
    assert(h);
    Raw r = raw_open();
    raw_hello(&r);
    assert(!host_sends(h, &r, ready_packet(2), sizeof Ready, sizeof Ready));
    raw_close(h, &r);
}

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

static void pair(Net **h, Net **j, int delay)
{
    char err[NET_ERR_LEN];
    *h = net_host(PORT, delay, Sha, Table, err);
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

/* The host's one socket takes a joiner over IPv6 too. Skipped on a machine
   without IPv6 loopback. */
static void test_peers_connect_over_ipv6(void)
{
    char err[NET_ERR_LEN], addr[32];
    Net *h = net_host(PORT, 2, Sha, Table, err); /* first: on Windows it starts Winsock */
    assert(h);
    Sock s = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in6 lo = {0};
    lo.sin6_family = AF_INET6, lo.sin6_addr = in6addr_loopback;
    int v6 = s != INVALID_SOCKET && bind(s, (struct sockaddr *)&lo, sizeof lo) == 0;
    if (s != INVALID_SOCKET)
        closesocket(s);
    if (!v6) {
        puts("net: no IPv6 loopback, the IPv6 test skipped");
        net_close(h);
        return;
    }
    snprintf(addr, sizeof addr, "[::1]:%d", PORT);
    Net *j = net_join(addr, Sha, err);
    if (!j)
        fprintf(stderr, "%s\n", err);
    assert(j);
    assert(pump_until(h, j, both_connected));
    assert(net_delay(j) == 2);
    net_close(h);
    net_close(j);
}

static void test_joiner_learns_the_hosts_delay(void)
{
    Net *h, *j;
    pair(&h, &j, 5);
    assert(net_delay(h) == 5 && net_delay(j) == 5);
    uint32_t median, p95;
    assert(!net_ping(h, &median, &p95) && !net_ping(j, &median, &p95)); /* --delay: not measured */
    net_close(h);
    net_close(j);
}

/* Lockstep needs both peers to boot with the same RAM: the joiner gets the
   host's high-score table with READY. */
static void test_joiner_gets_the_hosts_table(void)
{
    Net *h, *j;
    pair(&h, &j, 2);
    assert(!memcmp(net_hiscores(j), Table, sizeof Table));
    net_close(h);
    net_close(j);
}

/* Measured on loopback, the delay is the least, on both peers. */
static void test_joiner_learns_the_measured_delay(void)
{
    char err[NET_ERR_LEN], addr[32];
    Net *h = net_host(PORT, NET_AUTO_DELAY, Sha, Table, err);
    assert(h);
    snprintf(addr, sizeof addr, "127.0.0.1:%d", PORT);
    Net *j = net_join(addr, Sha, err);
    assert(j);
    uint64_t from = Ms;
    for (; !both_connected(h, j) && Ms - from < 3000; Ms += 5) /* the fake clock no faster than loopback */
        net_pump(h, Ms), net_pump(j, Ms), nap();
    assert(both_connected(h, j) && Ms - from >= 2000); /* after the probe */
    uint32_t median, p95;
    assert(net_ping(h, &median, &p95) && p95 < 20);
    assert(net_delay(h) == 2 && net_delay(j) == 2);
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
   before the delay, each peer's own input delay Steps after it queued it.
   drop: RODLAND_NET_DROP for both. */
static void test_peers_play_the_same_inputs(const char *drop)
{
    Net *h, *j;
    set_drop(drop);
    pair(&h, &j, 2);
    set_drop("0");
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
    pair(&h, &j, 1);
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

static int both_desynced(Net *h, Net *j)
{
    uint32_t f;
    return net_desync(h, &f) && net_desync(j, &f);
}

/* Pumps both peers for about 30 ms of real time. */
static void pump_a_while(Net *h, Net *j)
{
    for (int i = 0; i < 30; i++, Ms += 5) {
        net_pump(h, Ms), net_pump(j, Ms);
        nap();
    }
}

/* Equal hashes at a Step play on, one taken by one peer only isn't compared,
   and a difference stops both peers, each at its own frame for that Step. */
static void test_a_hash_mismatch_desyncs_both_peers(void)
{
    static uint8_t ram[4096], other[4096];
    other[1234] = 1;
    Net *h, *j;
    uint32_t f;
    pair(&h, &j, 2);
    net_hash(h, 50, 0x100, ram, sizeof ram);
    net_hash(j, 50, 0x100, ram, sizeof ram);
    pump_a_while(h, j);
    assert(!net_desync(h, &f) && !net_desync(j, &f));
    net_hash(h, 100, 0x200, ram, sizeof ram); /* the joiner's 100 isn't in */
    pump_a_while(h, j);
    assert(!net_desync(h, &f) && !net_desync(j, &f));
    net_hash(j, 100, 0x201, other, sizeof other);
    assert(pump_until(h, j, both_desynced));
    assert(net_desync(h, &f) && f == 0x200);
    assert(net_desync(j, &f) && f == 0x201);
    net_close(h);
    net_close(j);
}

/* REJECT: u8 4, the magic, then the reason; a HELLO the host can't take
   gets one each time and leaves the host waiting for the next. */
static void test_a_bad_hello_gets_reject_with_the_reason(void)
{
    char err[NET_ERR_LEN];
    Net *h = net_host(PORT, 2, Sha, Table, err);
    assert(h);
    Raw r = raw_open();
    const char *why = host_rejects(h, &r, "\1RODL\3", 6); /* the version before the table in READY */
    assert(why && !strcmp(why, "the host has netplay version 4, this rodland 3"));
    assert((why = host_rejects(h, &r, "\1RODX", 5)) && !strcmp(why, "not Rodland netplay"));
    assert((why = host_rejects(h, &r, "\1RODL\4\7", 7)) && !strcmp(why, "the host has a different ADF"));
    assert(!net_connected(h));
    raw_hello(&r);
    assert(host_sends(h, &r, ready_packet(2), sizeof Ready, sizeof Ready));
    raw_close(h, &r);
}

static int joiner_stopped(Net *h, Net *j)
{
    (void)h;
    return net_stopped(j) != NULL;
}

/* A joiner with another ADF is turned away with the reason; the host waits on. */
static void test_a_different_adf_is_rejected(void)
{
    static const uint8_t other[32] = {9};
    char err[NET_ERR_LEN], addr[32];
    Net *h = net_host(PORT, 2, Sha, Table, err);
    assert(h);
    snprintf(addr, sizeof addr, "127.0.0.1:%d", PORT);
    Net *j = net_join(addr, other, err);
    assert(j);
    assert(pump_until(h, j, joiner_stopped));
    assert(strstr(net_stopped(j), "ADF"));
    assert(!net_connected(j) && !net_connected(h) && !net_stopped(h));
    net_close(h);
    net_close(j);
}

/* A peer that goes quiet (killed: no BYE) has left after NET_LEFT_MS. */
static void test_silence_is_a_peer_that_left(void)
{
    Net *h, *j;
    pair(&h, &j, 2);
    pump_a_while(h, j);
    for (int i = 0; i < 5; i++) /* what the joiner sent is in */
        net_pump(h, Ms), nap();
    net_pump(h, Ms + NET_LEFT_MS - 10); /* the joiner, no longer pumped, is as quiet as a killed one */
    assert(!net_stopped(h));
    net_pump(h, Ms + NET_LEFT_MS);
    assert(net_stopped(h) && !strcmp(net_stopped(h), "peer left"));
    net_close(h);
    net_close(j);
}

/* A joiner with nobody at the address gives up after NET_LEFT_MS. */
static void test_a_joiner_without_a_host_gives_up(void)
{
    char err[NET_ERR_LEN], addr[32];
    snprintf(addr, sizeof addr, "127.0.0.1:%d", PORT + 1);
    Net *j = net_join(addr, Sha, err);
    assert(j);
    net_pump(j, Ms);
    net_pump(j, Ms + NET_LEFT_MS - 1);
    assert(!net_stopped(j));
    net_pump(j, Ms + NET_LEFT_MS);
    assert(net_stopped(j) && !strcmp(net_stopped(j), "no answer from the host"));
    net_close(j);
}

/* A peer quitting says BYE: the other one stops at once, not NET_LEFT_MS on. */
static void test_closing_says_bye(void)
{
    Net *h, *j;
    pair(&h, &j, 2);
    net_close(j);
    for (int i = 0; i < 100 && !net_stopped(h); i++, Ms++)
        net_pump(h, Ms), nap();
    assert(net_stopped(h) && !strcmp(net_stopped(h), "peer left"));
    net_close(h);
}

/* Half the 95th-percentile round trip, in Steps rounded up, plus 1, kept to
   2..NET_MAX_DELAY; the median and the 95th percentile come back too. */
static void test_the_delay_comes_from_the_95th_percentile_ping(void)
{
    uint32_t rtt[100], median, p95;
    for (int i = 0; i < 100; i++)
        rtt[i] = 8;
    assert(net_pick_delay(rtt, 100, &median, &p95) == 2 && median == 8 && p95 == 8);
    for (int i = 0; i < 100; i++)
        rtt[i] = 281;
    assert(net_pick_delay(rtt, 100, &median, &p95) == 9); /* 140.5 ms is 8 Steps rounded up */
    for (int i = 0; i < 100; i++) /* AWDL: each ping lands at another point of its cycle */
        rtt[i] = 80 + (uint32_t)(i * 37 % 100) * 2;
    int d = net_pick_delay(rtt, 100, &median, &p95);
    assert(d >= 7 && d <= 8 && median >= 170 && median <= 190 && p95 >= 260 && p95 <= 280);
    for (int i = 0; i < 100; i++)
        rtt[i] = 5000;
    assert(net_pick_delay(rtt, 100, &median, &p95) == NET_MAX_DELAY);
}

static void split(const char *addr, const char *host, const char *port)
{
    char h[NET_ADDR_LEN], p[NET_PORT_LEN];
    assert(net_split_addr(addr, h, p) == 0);
    assert(!strcmp(h, host) && !strcmp(p, port));
}

/* What net_join and a paste into the launch screen's HOST read: the host
   without brackets, and the port's text, "" if there's none. More than one
   colon outside brackets is a bare IPv6 address, all of it the host. */
static void test_an_address_splits_into_host_and_port(void)
{
    char h[NET_ADDR_LEN], p[NET_PORT_LEN];
    split("192.168.1.20:7800", "192.168.1.20", "7800");
    split("[2001:db8::20]:7800", "2001:db8::20", "7800");
    split("[::1]", "::1", "");
    split("2001:db8::20", "2001:db8::20", "");
    split("fe80::1%en0", "fe80::1%en0", "");
    split("rodland.example", "rodland.example", "");
    assert(net_split_addr("[::1", h, p) == -1);      /* no ] */
    assert(net_split_addr("[::1]7800", h, p) == -1); /* no : before the port */
}

/* What START checks on the launch screen before it opens anything:
   nothing is looked up. */
static void test_a_host_and_a_port_are_checked(void)
{
    assert(!net_check_host("rodland.example") && !net_check_host("192.168.1.20"));
    assert(!net_check_host("2001:db8::20") && !net_check_host("fe80::1%en0"));
    assert(!strcmp(net_check_host(""), "type the host's address"));
    assert(!strcmp(net_check_host("rodland.example:7800"), "not a host name or address"));
    assert(!strcmp(net_check_host("rod%land"), "not a host name or address"));
    assert(!strcmp(net_check_host("fe80::1-2"), "not an IPv6 address"));
    assert(!net_check_port("1") && !net_check_port("7777") && !net_check_port("65535"));
    assert(!strcmp(net_check_port("0"), "the port is 1 to 65535"));
    assert(!strcmp(net_check_port("65536"), "the port is 1 to 65535"));
    assert(net_check_port("") && net_check_port("077777") && net_check_port("12a"));
}

/* What the AWDL warning asks of awdl0: loopback is always up, a made-up
   interface never; Windows says no to both. */
static void test_an_interface_is_up_or_not(void)
{
#ifdef _WIN32
    assert(!net_iface_up("lo"));
#else
    assert(net_iface_up("lo") || net_iface_up("lo0"));
#endif
    assert(!net_iface_up("rodland0"));
}

int main(void)
{
    test_the_delay_comes_from_the_95th_percentile_ping();
    test_joiner_learns_the_hosts_delay();
    test_joiner_gets_the_hosts_table();
    test_peers_connect_over_ipv6();
    test_joiner_learns_the_measured_delay();
    test_peers_play_the_same_inputs("0");
    test_peers_play_the_same_inputs("20"); /* a fifth of each side's packets lost */
    test_a_missing_input_stalls();
    test_the_wire_format();
    test_the_auto_delay_handshake();
    test_duplicate_and_stale_records_are_dropped();
    test_64_records_a_packet_and_the_rings_wrap();
    test_drop_all_answers_nothing();
    test_input_carries_the_latest_hash();
    test_fnv1a_matches_the_reference_vectors();
    test_a_hash_mismatch_desyncs_both_peers();
    test_a_different_adf_is_rejected();
    test_a_bad_hello_gets_reject_with_the_reason();
    test_silence_is_a_peer_that_left();
    test_a_joiner_without_a_host_gives_up();
    test_closing_says_bye();
    test_an_interface_is_up_or_not();
    test_an_address_splits_into_host_and_port();
    test_a_host_and_a_port_are_checked();
    puts("net: ok");
    return 0;
}
