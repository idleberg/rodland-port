/* Netplay transport and lockstep: see net.h. */
#include "net.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Sock;
#define closesock closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
#define INVALID_SOCKET (-1)
#define closesock close
#endif

#define MAGIC 0x524F444Cu /* "RODL" */
#define VERSION 4
#define PKT_HELLO 1
#define PKT_READY 2
#define PKT_INPUT 3
#define PKT_REJECT 4
#define PKT_BYE 5
#define PKT_PING 6
#define PKT_PONG 7
#define PING_LEN 5
#define PROBE_MS 2000 /* several AWDL cycles */
#define MAX_PINGS 128 /* more than PROBE_MS / RESEND_MS */
#define BYES 3 /* sent at once: one of them gets through */
#define HELLO_LEN 38
#define READY_LEN (7 + HISCORES_LEN)
#define HELLO_MS 100
#define RESEND_MS 20 /* a Step: the keepalive, and the resend of whatever was lost */
#define RING 128     /* Steps: more than the unacked or the received-ahead ever reach */
#define MAX_RECORDS 64
#define RECORD (2 + INPUT_MAX_KEYS)
#define INPUT_HEAD 18

struct Net {
    NetInput local[RING];  /* this peer's, by Step */
    NetInput remote[RING]; /* the peer's, by Step */
    uint32_t local_next;   /* the Step net_local queues next */
    uint32_t remote_next;  /* the Step the peer's input is needed for next: all before it are in */
    uint32_t peer_next;    /* the same, the peer's: what of ours it still needs */
    uint64_t sent_at;
    int fresh; /* local input queued since the last INPUT */
    Sock s;
    int host;
    struct sockaddr_storage peer;
    socklen_t peer_len;
    int has_peer; /* host: a valid HELLO came; joiner: always (the address given) */
    int connected; /* the handshake is done */
    int delay;     /* host: NET_AUTO_DELAY until the probe picks it */
    uint64_t probe_at, ping_at; /* host: the first HELLO came, the last PING went */
    uint32_t rtt[MAX_PINGS];    /* host: the round trips the PONGs gave */
    int pings, pongs, measured;
    uint32_t median, p95;
    uint8_t sha[32];
    uint8_t hiscores[HISCORES_LEN]; /* host: its own; joiner: READY's */
    uint64_t hello_at; /* joiner: when the last HELLO went */
    uint64_t heard_at; /* when the peer last sent anything; joiner: from the first HELLO */
    int sent_hello;
    int drop; /* RODLAND_NET_DROP: the percentage of outgoing packets lost on purpose */
    char why[NET_ERR_LEN]; /* why the session ended ("": it hasn't) */
    int said_bye;          /* this peer ended it */
    /* the last two hashes each side took, by (step / NET_HASH_EVERY) % 2,
       so the Step one peer is at still has the other's; step 0: none */
    struct {
        uint32_t step, hash, frame;
    } mine[2], theirs[2];
};

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void sock_error(char err[NET_ERR_LEN], const char *what)
{
#ifdef _WIN32
    snprintf(err, NET_ERR_LEN, "%s: Winsock error %d", what, WSAGetLastError());
#else
    snprintf(err, NET_ERR_LEN, "%s: %s", what, strerror(errno));
#endif
}

/* A non-blocking UDP socket of family (AF_INET or AF_INET6) bound to port (0: any). */
static Net *open_net(int family, uint16_t port, const uint8_t sha[32], char err[NET_ERR_LEN])
{
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) {
        snprintf(err, NET_ERR_LEN, "can't start Winsock");
        return NULL;
    }
#endif
    Net *n = calloc(1, sizeof *n);
    if (!n) {
        snprintf(err, NET_ERR_LEN, "out of memory");
#ifdef _WIN32
        WSACleanup();
#endif
        return NULL;
    }
    memcpy(n->sha, sha, sizeof n->sha);
    const char *drop = getenv("RODLAND_NET_DROP");
    n->drop = drop ? atoi(drop) : 0;
    if (n->drop > 0) /* each process its own losses, not the default seed's */
        srand((unsigned)time(NULL) ^ (unsigned)(uintptr_t)n);
    n->s = socket(family, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_storage a = {0};
    socklen_t alen;
    if (family == AF_INET6) {
        struct sockaddr_in6 *a6 = (struct sockaddr_in6 *)&a;
        a6->sin6_family = AF_INET6; /* the address zeroed: any */
        a6->sin6_port = htons(port);
        alen = sizeof *a6;
    } else {
        struct sockaddr_in *a4 = (struct sockaddr_in *)&a;
        a4->sin_family = AF_INET;
        a4->sin_addr.s_addr = htonl(INADDR_ANY);
        a4->sin_port = htons(port);
        alen = sizeof *a4;
    }
#ifdef _WIN32
    u_long on = 1;
    int nonblock = n->s != INVALID_SOCKET && ioctlsocket(n->s, FIONBIO, &on) == 0;
#else
    int nonblock = n->s != INVALID_SOCKET && fcntl(n->s, F_SETFL, fcntl(n->s, F_GETFL) | O_NONBLOCK) == 0;
#endif
    /* Dual-stack: IPv4 peers arrive as ::ffff:a.b.c.d. Said outright, as
       Windows and some Linux setups default to IPv6 only. */
    int v6only = 0;
    if (!nonblock ||
        (family == AF_INET6 &&
         setsockopt(n->s, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&v6only, sizeof v6only)) ||
        bind(n->s, (struct sockaddr *)&a, alen)) {
        char what[32];
        snprintf(what, sizeof what, "can't use UDP port %u", port);
        sock_error(err, what);
        net_close(n);
        return NULL;
    }
    /* Latency-critical: Wi-Fi's voice queue (WMM). Unmarked if it fails.
       ponytail: whether the voice type also shortens AWDL's off-channel trips is undocumented;
       Windows ignores the marking without its QoS API, so it's left unmarked. */
#if defined(__APPLE__)
    int vo = NET_SERVICE_TYPE_VO;
    setsockopt(n->s, SOL_SOCKET, SO_NET_SERVICE_TYPE, &vo, sizeof vo);
#elif !defined(_WIN32)
    int ef = 46 << 2; /* DSCP EF in the TOS byte */
    setsockopt(n->s, IPPROTO_IP, IP_TOS, &ef, sizeof ef);
#ifdef IPV6_TCLASS
    if (family == AF_INET6)
        setsockopt(n->s, IPPROTO_IPV6, IPV6_TCLASS, &ef, sizeof ef);
#endif
#endif
    return n;
}

Net *net_host(uint16_t port, int delay, const uint8_t adf_sha256[32], const uint8_t hiscores[HISCORES_LEN],
              char err[NET_ERR_LEN])
{
    if (delay < NET_AUTO_DELAY || delay > NET_MAX_DELAY) {
        snprintf(err, NET_ERR_LEN, "the delay has to be 0..%d", NET_MAX_DELAY);
        return NULL;
    }
    Net *n = open_net(AF_INET6, port, adf_sha256, err);
    if (!n) /* no IPv6 here */
        n = open_net(AF_INET, port, adf_sha256, err);
    if (n) {
        n->host = 1, n->delay = delay;
        memcpy(n->hiscores, hiscores, sizeof n->hiscores);
    }
    return n;
}

/* Both peers know the Steps before the delay are empty: nobody sends them. */
static void begin_lockstep(Net *n)
{
    n->local_next = n->remote_next = n->peer_next = (uint32_t)n->delay;
    n->connected = 1;
}

/* The first address name resolves to, of either family, in the OS's
   preference order: 1, or 0 if none. */
static int resolve(const char *name, const char *port, struct sockaddr_storage *a, socklen_t *alen)
{
#ifdef _WIN32
    WSADATA wsa; /* getaddrinfo needs Winsock before open_net starts it */
    if (WSAStartup(MAKEWORD(2, 2), &wsa))
        return 0;
#endif
    struct addrinfo hint = {0}, *res;
    hint.ai_family = AF_UNSPEC;
    hint.ai_socktype = SOCK_DGRAM;
    int ok = !getaddrinfo(name, port, &hint, &res);
    if (ok) {
        memcpy(a, res->ai_addr, res->ai_addrlen);
        *alen = (socklen_t)res->ai_addrlen;
        freeaddrinfo(res);
    }
#ifdef _WIN32
    WSACleanup();
#endif
    return ok;
}

int net_split_addr(const char *addr, char host[NET_ADDR_LEN], char port[NET_PORT_LEN])
{
    snprintf(host, NET_ADDR_LEN, "%s", addr);
    port[0] = 0;
    char *colon = strchr(host, ':');
    if (host[0] == '[') { /* [ipv6] or [ipv6]:port */
        char *end = strchr(host, ']');
        if (!end || (end[1] && end[1] != ':'))
            return -1;
        if (end[1])
            snprintf(port, NET_PORT_LEN, "%s", end + 2);
        *end = 0;
        memmove(host, host + 1, strlen(host)); /* the rest and its NUL */
    } else if (colon && colon == strrchr(host, ':')) { /* host:port; more colons: a bare IPv6 address */
        *colon = 0;
        snprintf(port, NET_PORT_LEN, "%s", colon + 1);
    }
    return 0;
}

#define ALNUM "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"

const char *net_check_host(const char *s)
{
    const char *colon = strchr(s, ':');
    if (!s[0])
        return "type the host's address";
    if (colon && colon != strrchr(s, ':')) /* fe80::1%en0 */
        return s[strspn(s, ALNUM ":.%")] ? "not an IPv6 address" : NULL;
    return colon || s[strspn(s, ALNUM ".-")] ? "not a host name or address" : NULL;
}

const char *net_check_port(const char *s)
{
    size_t n = strlen(s);
    long v = strtol(s, NULL, 10);
    return n < 1 || n > 5 || s[strspn(s, "0123456789")] || v < 1 || v > 65535 ? "the port is 1 to 65535" : NULL;
}

/* ponytail: only the first address is tried, no happy eyeballs: a name with
   both families whose preferred one has no path ends in "no answer from the
   host". Pass a literal address to pick the family. */
Net *net_join(const char *addr, const uint8_t adf_sha256[32], char err[NET_ERR_LEN])
{
    char name[NET_ADDR_LEN], port[NET_PORT_LEN];
    int ok = net_split_addr(addr, name, port) == 0;
    if (ok && !port[0])
        snprintf(port, sizeof port, "%d", NET_PORT);
    struct sockaddr_storage peer = {0};
    socklen_t peer_len = 0;
    if (!ok || !resolve(name, port, &peer, &peer_len)) {
        snprintf(err, NET_ERR_LEN, "can't find %s", addr);
        return NULL;
    }
    Net *n = open_net(peer.ss_family, 0, adf_sha256, err);
    if (!n)
        return NULL;
    n->peer = peer, n->peer_len = peer_len, n->has_peer = 1;
    return n;
}

void net_close(Net *n)
{
    if (!n)
        return;
    net_bye(n);
    if (n->s != INVALID_SOCKET)
        closesock(n->s);
    free(n);
#ifdef _WIN32
    WSACleanup();
#endif
}

static void send_to(Net *n, const struct sockaddr_storage *to, socklen_t tolen, const uint8_t *buf, int len)
{
    /* lost like any datagram if it fails: the protocol resends */
    if (n->drop > 0 && rand() % 100 < n->drop)
        return;
    sendto(n->s, (const char *)buf, len, 0, (const struct sockaddr *)to, tolen);
}

static void send_to_peer(Net *n, const uint8_t *buf, int len) { send_to(n, &n->peer, n->peer_len, buf, len); }

void net_bye(Net *n)
{
    static const uint8_t bye[1] = {PKT_BYE};
    if (n->said_bye || !n->has_peer || n->s == INVALID_SOCKET)
        return;
    for (int i = 0; i < BYES; i++)
        send_to_peer(n, bye, sizeof bye);
    n->said_bye = 1;
}

/* Never the IPv6 flow label: it can change from one packet to the next. */
static int same_addr(const struct sockaddr_storage *a, const struct sockaddr_storage *b)
{
    if (a->ss_family != b->ss_family)
        return 0;
    if (a->ss_family == AF_INET6) {
        const struct sockaddr_in6 *x = (const struct sockaddr_in6 *)a, *y = (const struct sockaddr_in6 *)b;
        return !memcmp(&x->sin6_addr, &y->sin6_addr, sizeof x->sin6_addr) && x->sin6_port == y->sin6_port &&
               x->sin6_scope_id == y->sin6_scope_id;
    }
    const struct sockaddr_in *x = (const struct sockaddr_in *)a, *y = (const struct sockaddr_in *)b;
    return x->sin_addr.s_addr == y->sin_addr.s_addr && x->sin_port == y->sin_port;
}

/* REJECT keeps this layout in every version, so any joiner can read why. */
static void reject(Net *n, const struct sockaddr_storage *to, socklen_t tolen, const char *why)
{
    uint8_t r[5 + NET_ERR_LEN] = {PKT_REJECT};
    put32(r + 1, MAGIC);
    size_t len = strlen(why);
    memcpy(r + 5, why, len);
    send_to(n, to, tolen, r, (int)(5 + len)); /* to every bad HELLO: a lost one is asked for again */
}

static void send_ready(Net *n)
{
    uint8_t r[READY_LEN] = {PKT_READY};
    put32(r + 1, MAGIC);
    r[5] = VERSION, r[6] = (uint8_t)n->delay;
    memcpy(r + 7, n->hiscores, sizeof n->hiscores);
    send_to_peer(n, r, sizeof r);
}

static void on_hello(Net *n, const uint8_t *p, int len, const struct sockaddr_storage *from, socklen_t flen,
                     uint64_t ms)
{
    if (!n->host || len < 6) /* too short to say what it is: ignored */
        return;
    char why[NET_ERR_LEN];
    if (get32(p + 1) != MAGIC)
        snprintf(why, sizeof why, "not Rodland netplay");
    else if (p[5] != VERSION)
        snprintf(why, sizeof why, "the host has netplay version %d, this rodland %d", VERSION, p[5]);
    else if (len != HELLO_LEN)
        return;
    else if (memcmp(p + 6, n->sha, 32))
        snprintf(why, sizeof why, "the host has a different ADF");
    else
        why[0] = 0;
    if (why[0]) { /* the host waits on for another joiner */
        reject(n, from, flen, why);
        return;
    }
    if (!n->has_peer) {
        n->peer = *from, n->peer_len = flen, n->has_peer = 1;
        if (n->delay == NET_AUTO_DELAY)
            n->probe_at = ms; /* READY once the probe is done (net_pump) */
        else
            begin_lockstep(n);
    }
    if (n->connected)
        send_ready(n); /* to every HELLO: a lost READY is asked for again */
}

/* The host's PING comes straight back: the round trip is all it measures. */
static void on_ping(Net *n, const uint8_t *p, int len)
{
    if (n->host || len != PING_LEN)
        return;
    uint8_t r[PING_LEN] = {PKT_PONG};
    memcpy(r + 1, p + 1, 4);
    send_to_peer(n, r, sizeof r);
}

static void on_pong(Net *n, const uint8_t *p, int len, uint64_t ms)
{
    uint32_t sent = get32(p + 1);
    if (!n->host || n->connected || len != PING_LEN || n->pongs == MAX_PINGS ||
        (uint32_t)ms - sent > PROBE_MS) /* not a PING of this probe's */
        return;
    n->rtt[n->pongs++] = (uint32_t)ms - sent;
}

/* Host, between the first HELLO and READY: a PING every Step for PROBE_MS,
   then the delay from the round trips.
   ponytail: the delay stays fixed for the session (ADR 0017). If the link
   changes mid-game, the host could announce "delay D from Step S" (Age of
   Empires style). */
static void probe(Net *n, uint64_t ms)
{
    if (ms - n->probe_at >= PROBE_MS) {
        n->delay = net_pick_delay(n->rtt, n->pongs, &n->median, &n->p95);
        n->measured = n->pongs > 0;
        begin_lockstep(n);
        send_ready(n);
    } else if (!n->pings || ms - n->ping_at >= RESEND_MS) {
        uint8_t r[PING_LEN] = {PKT_PING};
        put32(r + 1, (uint32_t)ms);
        send_to_peer(n, r, sizeof r);
        n->ping_at = ms, n->pings++;
    }
}

static void on_ready(Net *n, const uint8_t *p, int len)
{
    if (n->host || n->connected || len != READY_LEN || get32(p + 1) != MAGIC || p[5] != VERSION || p[6] > NET_MAX_DELAY)
        return;
    n->delay = p[6];
    memcpy(n->hiscores, p + 7, sizeof n->hiscores);
    begin_lockstep(n);
}

/* The host's reason, printable ASCII only: it's drawn and shown as is. */
static void on_reject(Net *n, const uint8_t *p, int len)
{
    if (n->host || n->connected || len < 5 || get32(p + 1) != MAGIC)
        return;
    int i = 0;
    for (; i < len - 5 && i < NET_ERR_LEN - 1; i++)
        n->why[i] = p[5 + i] >= 0x20 && p[5 + i] < 0x7F ? (char)p[5 + i] : '?';
    n->why[i] = 0;
    if (!i)
        snprintf(n->why, sizeof n->why, "the host turned this one away");
}

/* Keeps the records the receiver needs next, in order; a duplicate or one
   already in is dropped. first can't be past remote_next: the sender starts
   from what we acked. */
static void on_input(Net *n, const uint8_t *p, int len)
{
    if (!n->connected || len < INPUT_HEAD || len != INPUT_HEAD + p[17] * RECORD)
        return;
    uint32_t next = get32(p + 1), first = get32(p + 5), hash_step = get32(p + 9);
    if (next > n->peer_next && next <= n->local_next)
        n->peer_next = next;
    int slot = (int)(hash_step / NET_HASH_EVERY % 2);
    if (hash_step % NET_HASH_EVERY == 0 && hash_step > n->theirs[slot].step) /* not a reordered older one */
        n->theirs[slot].step = hash_step, n->theirs[slot].hash = get32(p + 13);
    for (int i = 0; i < p[17]; i++) {
        const uint8_t *r = p + INPUT_HEAD + i * RECORD;
        if (first + (uint32_t)i != n->remote_next)
            continue;
        NetInput *in = &n->remote[n->remote_next++ % RING];
        in->joy = r[0];
        in->nkeys = r[1] < INPUT_MAX_KEYS ? r[1] : INPUT_MAX_KEYS;
        memcpy(in->keys, r + 2, INPUT_MAX_KEYS);
    }
}

/* Every input of ours the peer hasn't acked, the oldest 64 if more. */
static void send_input(Net *n)
{
    uint8_t buf[INPUT_HEAD + MAX_RECORDS * RECORD] = {PKT_INPUT};
    uint32_t count = n->local_next - n->peer_next;
    if (count > MAX_RECORDS)
        count = MAX_RECORDS;
    put32(buf + 1, n->remote_next);
    put32(buf + 5, n->peer_next);
    int latest = n->mine[1].step > n->mine[0].step;
    put32(buf + 9, n->mine[latest].step);
    put32(buf + 13, n->mine[latest].hash);
    buf[17] = (uint8_t)count;
    for (uint32_t i = 0; i < count; i++) {
        const NetInput *in = &n->local[(n->peer_next + i) % RING];
        uint8_t *r = buf + INPUT_HEAD + i * RECORD;
        r[0] = in->joy, r[1] = in->nkeys;
        memcpy(r + 2, in->keys, INPUT_MAX_KEYS);
    }
    send_to_peer(n, buf, INPUT_HEAD + (int)count * RECORD);
}

void net_pump(Net *n, uint64_t ms)
{
    uint8_t buf[2048];
    if (n->why[0] || n->said_bye) /* ended: nothing more goes or comes */
        return;
    if (!n->host && !n->sent_hello) /* the host has this long to answer */
        n->heard_at = ms;
    for (;;) {
        struct sockaddr_storage from;
        socklen_t flen = sizeof from;
        int len = (int)recvfrom(n->s, (char *)buf, sizeof buf, 0, (struct sockaddr *)&from, &flen);
        if (len < 0) /* none pending, or an error (Windows reports a closed port here): read on next pump */
            break;
        if (len < 1 || (n->has_peer && !same_addr(&from, &n->peer)))
            continue;
        if (buf[0] == PKT_HELLO)
            on_hello(n, buf, len, &from, flen, ms);
        else if (buf[0] == PKT_PING)
            on_ping(n, buf, len);
        else if (buf[0] == PKT_PONG)
            on_pong(n, buf, len, ms);
        else if (buf[0] == PKT_READY)
            on_ready(n, buf, len);
        else if (buf[0] == PKT_INPUT)
            on_input(n, buf, len);
        else if (buf[0] == PKT_REJECT)
            on_reject(n, buf, len);
        else if (buf[0] == PKT_BYE && n->has_peer)
            snprintf(n->why, sizeof n->why, "peer left");
        if (n->has_peer && same_addr(&from, &n->peer)) /* the host's comes with its first HELLO */
            n->heard_at = ms;
    }
    if (n->has_peer && !n->why[0] && ms - n->heard_at >= NET_LEFT_MS)
        snprintf(n->why, sizeof n->why, "%s", n->connected ? "peer left" : "no answer from the host");
    if (n->why[0])
        return;
    if (n->host && n->has_peer && !n->connected)
        probe(n, ms);
    if (n->connected && (n->fresh || ms - n->sent_at >= RESEND_MS)) {
        send_input(n);
        n->sent_at = ms, n->fresh = 0;
    }
    if (!n->host && !n->connected && (!n->sent_hello || ms - n->hello_at >= HELLO_MS)) {
        uint8_t h[HELLO_LEN] = {PKT_HELLO};
        put32(h + 1, MAGIC);
        h[5] = VERSION;
        memcpy(h + 6, n->sha, 32);
        send_to_peer(n, h, sizeof h);
        n->hello_at = ms, n->sent_hello = 1;
    }
}

int net_connected(const Net *n) { return n->connected; }
const char *net_stopped(const Net *n) { return n->why[0] ? n->why : NULL; }
int net_delay(const Net *n) { return n->delay; }
const uint8_t *net_hiscores(const Net *n) { return n->hiscores; }
int net_ping(const Net *n, uint32_t *median, uint32_t *p95)
{
    *median = n->median, *p95 = n->p95;
    return n->measured;
}
int net_local(Net *n, uint32_t step, const NetInput *in)
{
    if (!n->connected || step + (uint32_t)n->delay != n->local_next)
        return 0;
    n->local[n->local_next++ % RING] = *in;
    n->fresh = 1;
    return 1;
}

int net_inputs(Net *n, uint32_t step, NetInput out[2])
{
    static const NetInput none;
    if (!n->connected || step >= n->local_next || step >= n->remote_next)
        return 0;
    int before = step < (uint32_t)n->delay;
    out[!n->host] = before ? none : n->local[step % RING];
    out[n->host] = before ? none : n->remote[step % RING];
    return 1;
}

static int by_value(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

int net_pick_delay(uint32_t *rtt_ms, int n, uint32_t *median, uint32_t *p95)
{
    *median = *p95 = 0;
    if (n <= 0)
        return NET_DELAY;
    qsort(rtt_ms, (size_t)n, sizeof *rtt_ms, by_value);
    *median = rtt_ms[n / 2];
    *p95 = rtt_ms[(n * 95 + 99) / 100 - 1]; /* nearest rank */
    uint32_t d = (*p95 + 2 * NET_STEP_MS - 1) / (2 * NET_STEP_MS) + 1; /* half, rounded up to a Step */
    return d < 2 ? 2 : d > NET_MAX_DELAY ? NET_MAX_DELAY : (int)d;
}

uint32_t net_fnv1a(const uint8_t *p, size_t len)
{
    uint32_t h = 0x811C9DC5u;
    for (size_t i = 0; i < len; i++)
        h = (h ^ p[i]) * 0x01000193u;
    return h;
}

void net_hash(Net *n, uint32_t step, uint32_t frame, const uint8_t *ram, size_t len)
{
    uint32_t h = net_fnv1a(ram, len);
    int slot = (int)(step / NET_HASH_EVERY % 2);
    n->mine[slot].step = step, n->mine[slot].hash = h, n->mine[slot].frame = frame;
}

int net_desync(const Net *n, uint32_t *frame)
{
    int found = 0;
    for (int i = 0; i < 2; i++)
        if (n->mine[i].step && n->mine[i].step == n->theirs[i].step && n->mine[i].hash != n->theirs[i].hash &&
            (!found || n->mine[i].step < n->mine[!i].step)) /* both: the earlier */
            *frame = n->mine[i].frame, found = 1;
    return found;
}

int net_iface_up(const char *name)
{
#ifdef _WIN32
    (void)name;
    return 0;
#else
    struct ifaddrs *all;
    if (getifaddrs(&all))
        return 0;
    int up = 0;
    for (struct ifaddrs *a = all; a && !up; a = a->ifa_next)
        up = !strcmp(a->ifa_name, name) && (a->ifa_flags & IFF_UP);
    freeifaddrs(all);
    return up;
#endif
}
