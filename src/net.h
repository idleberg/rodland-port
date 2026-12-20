/* Netplay: two peers in delay-based lockstep over UDP (ADR 0017). The host
   is player 1, the joiner player 2. Each Step a peer queues its own input
   for Step + delay and runs the Step once both peers' inputs for it are in,
   so both feed the core the same input and play the same game. No SDL: the
   caller passes the clock in.

   Wire format, big-endian, one datagram each:
     HELLO  u8 1, u32 magic, u8 version, u8 adf_sha256[32]   joiner, every 100 ms
     READY  u8 2, u32 magic, u8 version, u8 delay,           host, to each valid HELLO,
            u8 hiscores[512]                                and once the probe is done
     PING   u8 6, u32 ms                                     host, every 20 ms for 2 s
                                                            after the first valid HELLO
                                                            (the probe: no --delay)
     PONG   u8 7, u32 ms                                     joiner, the PING's ms, at once
     INPUT  u8 3, u32 next, u32 first, u32 hash_step, u32 hash, u8 n,
            n x (u8 joy, u8 nkeys, u8 keys[16])
     REJECT u8 4, u32 magic, char reason[]                  host, to each bad HELLO;
                                                            this layout in every version
     BYE    u8 5                                            a few, by a peer that quits
   A peer that hears nothing from the other for NET_LEFT_MS has lost it.
   next: the Step the sender needs from us next (all before it are in).
   first..first+n-1: every input of the sender's the receiver hasn't acked.
   hash: the FNV-1a of the sender's RAM after hash_step, its latest multiple
   of NET_HASH_EVERY (0: none yet). The same Step hashing differently on the
   two peers is a desync: they play two different games from there.
   The receiver keeps only the record for its next Step, so a duplicate, a
   stale record or one past a gap is dropped and next only grows in order.

   RODLAND_NET_DROP=<percent> drops that share of outgoing packets, to try
   the game under packet loss.

   ponytail: no time sync between the peers; one whose clock runs fast just
   stalls now and then. Add a GGPO-style frame-advantage slowdown if that
   micro-stutter shows.
   ponytail: no NAT traversal: over IPv4, forward the port or use a VPN such
   as Tailscale. UDP hole punching through a rendezvous server can come
   later. */
#ifndef NET_H
#define NET_H

#include "hiscores.h" /* HISCORES_LEN */
#include "reflog.h"   /* INPUT_MAX_KEYS */

#include <stddef.h>
#include <stdint.h>

#define NET_PORT 7777
#define NET_ADDR_LEN 256 /* an address net_join takes, with its NUL; longer ones are cut */
#define NET_PORT_LEN 8   /* a port's text, with its NUL; longer ones are cut */
#define NET_AUTO_DELAY (-1) /* net_host: measure the ping and pick the delay */
#define NET_DELAY 3         /* Steps: the auto delay if no ping came back */
#define NET_MAX_DELAY 30    /* Steps; keeps the unacked inputs under a packet's 64 */
#define NET_STEP_MS 20
#define NET_ERR_LEN 160
#define NET_HASH_EVERY 50 /* Steps; more than the peers can be apart (NET_MAX_DELAY) */
#define NET_LEFT_MS 5000  /* a peer this long silent has left */

/* One peer's input for one Step: its player's port byte and its game keys. */
typedef struct {
    uint8_t joy;
    uint8_t nkeys;
    uint8_t keys[INPUT_MAX_KEYS];
} NetInput;

typedef struct Net Net;

/* NULL with the reason in err. The host binds port, dual-stack (IPv4 only
   on a machine without IPv6); the joiner sends to addr: "host",
   "host:port", "[ipv6]", "[ipv6]:port" or a bare IPv6 address such as
   "::1" or "fe80::1%en0" (more than one colon: all of it is the address).
   delay: 0..NET_MAX_DELAY Steps, or NET_AUTO_DELAY to pick it from the
   round trips before READY. */
Net *net_host(uint16_t port, int delay, const uint8_t adf_sha256[32], const uint8_t hiscores[HISCORES_LEN],
              char err[NET_ERR_LEN]);
Net *net_join(const char *addr, const uint8_t adf_sha256[32], char err[NET_ERR_LEN]);
/* addr as net_join reads it: the host, without brackets, and the port's
   text, "" if addr names none (net_join then takes NET_PORT). 0, or -1 for
   a "[" without its "]", or anything but ":port" after it. */
int net_split_addr(const char *addr, char host[NET_ADDR_LEN], char port[NET_PORT_LEN]);
/* NULL if s is a host net_join takes with the port apart: a name, an IPv4
   address, or an IPv6 one (more than one colon); else why not. Nothing is
   looked up. */
const char *net_check_host(const char *s);
/* NULL if s is a port, 1 to 65535 in digits; else why not. */
const char *net_check_port(const char *s);
/* Ends the session from this side: a few BYEs, so the peer stops at once
   with "peer left"; net_pump does nothing after. Once only. */
void net_bye(Net *n);
/* net_bye, then frees n. */
void net_close(Net *n);

/* Receives everything pending and sends what's due: HELLOs while joining,
   an INPUT when there's new input or 20 ms have passed. ms: a monotonic clock. */
void net_pump(Net *n, uint64_t ms);
/* 1 once the handshake is done, else 0. */
int net_connected(const Net *n);
/* Why the session ended, or NULL while it hasn't: the host's REJECT reason,
   "no answer from the host" (joining), or "peer left" (NET_LEFT_MS
   silent). A host waits for its joiner as long as it takes. Once ended,
   net_pump does nothing. */
const char *net_stopped(const Net *n);
int net_delay(const Net *n);
/* The high-score table both peers boot with: the host's, given to net_host
   and sent with READY. The joiner's is valid once connected. */
const uint8_t *net_hiscores(const Net *n);
/* Queues in as this peer's input for step + delay, once per step: 1 if it
   was queued now, 0 if that step's was already. */
int net_local(Net *n, uint32_t step, const NetInput *in);
/* 1 with both players' inputs for step (out[0] the host's, out[1] the
   joiner's), or 0 while the peer's hasn't arrived. Steps before the delay
   are empty on both sides. */
int net_inputs(Net *n, uint32_t step, NetInput out[2]);
/* The delay for n round trips (ms, sorted in place): half the 95th
   percentile in Steps, rounded up, plus 1, kept to 2..NET_MAX_DELAY;
   NET_DELAY if n is 0. Also gives the median and the 95th percentile. */
int net_pick_delay(uint32_t *rtt_ms, int n, uint32_t *median, uint32_t *p95);
/* The host's measured median and 95th-percentile ping: 1, or 0 if it
   didn't measure (a fixed delay, or the joiner). */
int net_ping(const Net *n, uint32_t *median, uint32_t *p95);
/* The 32-bit FNV-1a of len bytes: the hash net_hash takes of RAM. */
uint32_t net_fnv1a(const uint8_t *p, size_t len);
/* Hashes ram as this peer's state after step, a multiple of NET_HASH_EVERY,
   reached at frame; it goes to the peer with the inputs. */
void net_hash(Net *n, uint32_t step, uint32_t frame, const uint8_t *ram, size_t len);
/* 1 with the frame (this peer's) of a Step the two peers hashed differently,
   else 0. */
int net_desync(const Net *n, uint32_t *frame);
/* 1 if this machine's interface name (e.g. "awdl0") is up, else 0; always 0
   on Windows. */
int net_iface_up(const char *name);

#endif
