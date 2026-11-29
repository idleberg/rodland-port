# Netplay: `--host` / `--join` via delay-based lockstep

## Context
The question was whether netplay fits the current port. It fits well, for these reasons:

- **The core is deterministic.** Its state is a pure function of the ADF and the per-step input. `RandomNext` (`src/core.c:110`) keeps its seed in emulated RAM. Live loads take a nominal time and sync points don't wait (`src/reflog.h:75`). No host clock reaches the core: `host_ns` is used only by the parity runner. The session logs already show this, since `--log last-session.log` replays a live game exactly.
- **All input goes through one seam.** That seam is `InputSource.live` (`src/reflog.h:82`): `joy1` (P1), `joy0` (P2) and the key codes. `main.c` fills it before each `CoreStep` (`src/main.c:453`). Rodland is already a 2-player game on one machine, so netplay amounts to "player 2's stick comes over the network".
- **The core doesn't change**, so parity isn't touched. ADR 0001 is satisfied because the feature sits behind a flag.

**Cross-platform (macOS, Windows, Linux):** this should work, but nothing tests it yet.

What makes it likely:
- The core has no floating point. Its math is integer and 16.16 fixed point.
- State lives in emulated RAM, read and written through `rd16`/`wr32` with explicit byte order.
- Input and RAM bytes are `uint8_t`.
- The `long`s in the core hold small counts, so Windows' 32-bit `long` doesn't matter.
- The wire format is explicitly big-endian.
- CI builds and runs the tests with MSVC, clang and GCC.

What's still a risk:
- CI skips the ADF-dependent tests (ADR 0002), so no one has checked that a game plays identically on all three compilers.
- The remaining risks are signed overflow and other UB that one optimizer treats differently from another. The desync check catches this at runtime, and the per-peer session logs are what you'd use to bisect it.

**The limit:** tasks are native C coroutines (ADR 0006), so there are no savestates. That rules out rollback netcode (GGPO-style), joining a game in progress, and resyncing after a desync. Both peers boot together, and the input delay is fixed. Rodland is a co-op platformer, so 2–3 frames of delay (40–60 ms) should be fine on a LAN or a nearby internet link.

**Estimate:** about 350–450 lines, all in the frontend, 1–3 days. A launcher can come later as a thin wrapper that passes the same flags.

## Design
- **CLI:** `rodland --host [port] [--delay N]` and `rodland --join <addr>[:port]`. The default port is 7777 and the default delay is 3. The host is P1 (`joy1`) and the joiner is P2 (`joy0`). Each peer ORs all its local devices (`read_joy(0) | read_joy(1)`) into its own port's byte.
- **Transport:** UDP, using raw BSD sockets and Winsock on `_WIN32` (link `ws2_32`). No new dependency. The socket is non-blocking throughout.
  - The host binds the port and learns the peer's address from the first valid hello. The joiner sends to the address it was given.
  - Packets from any other address are ignored.
- **Handshake:** the joiner resends `HELLO` every 100 ms until it gets an answer, and the window title says "waiting for peer". `HELLO` carries a magic number, the protocol version and the ADF's SHA-256 (the hash is already computed in `main.c:408`). The host answers with `READY`, which carries the delay, or with `REJECT` and a reason. On `REJECT` the game stops with a clear message.
- **Lockstep keyed by step number** (the count of `CoreStep` calls), not by `Frame`. One step can run several frames during a load, and each step uses one `live` input. Step boundaries are deterministic, so both peers step identically.
  - At step `s`, a peer sends its local input for step `s+D`. Steps `0..D-1` use empty input on both sides.
  - If the remote input for `s` hasn't arrived, the inner `while (acc >= period)` loop breaks and stalls. The event pump and rendering keep running, and `MAX_BEHIND` already caps the accumulator.
  - Keys: the host's keys are concatenated with the joiner's keys, in that order, up to `INPUT_MAX_KEYS`. Either player can pause or press Esc.
- **Input packet (big-endian):** `u8 type=INPUT, u32 ack, u32 first, u8 n`, followed by `n` records of `u8 joy, u8 nkeys, u8 keys[16]`.
  - `ack` is the highest step received in order from the peer. The records cover steps `first..first+n-1`: every local input after the peer's last ack, so a lost packet is covered by the next one.
  - A packet is sent each loop iteration, including while stalled, so it doubles as the keepalive. `n` is capped at 64, which keeps a packet under about 1.3 KB.
  - The receiver keeps records it hasn't seen yet and drops duplicates and stale ones.
- **Desync check:** the packet also carries `u32 hash_step, u32 hash`, the FNV-1a of `ram` at the latest step that's a multiple of 50. A mismatch at the same `hash_step` stops the game with "desync at frame X".
- **Peer left:** no packet for 5 s stops the game with "peer left". Ctrl+Q sends a few `BYE` packets first, so the other side stops at once.
- **Session logs:** the existing session recording keeps working unchanged, because `input_frame` records the merged `src.out`. The logs are saved as `net-host.log` and `net-join.log`, so two instances on one machine don't overwrite each other's `last-session.log`. Diffing them is the desync debugging tool.

## Files
- **New:** `src/net.c` and `src/net.h`.
  - `net_host(port, err)` and `net_join(addr, err)` set up the socket.
  - `net_connected()` pumps the handshake.
  - `net_local(step, const NetInput *)` queues this peer's input for a step.
  - `net_pump()` receives everything pending and sends one input packet.
  - `net_remote(step, NetInput *)` returns 1 when the peer's input for that step has arrived, 0 while it's pending and -1 when the peer has left or desynced.
  - Two ring buffers of 128 steps: local inputs not yet acked, and remote inputs received.
- **Edit `src/main.c`:**
  - parse the new flags
  - before `boot()`, pump events and `net_connected()` until the handshake is done or the window is closed
  - in the step loop, replace the `read_joy` line with a send, a remote check and a merge
  - add the desync hash and the stop reasons
  - add the log names
- **Edit `CMakeLists.txt`:** add `net.c` to the `rodland` target and `ws2_32` on Windows.
- **No changes** to `core.h`, `reflog.c` or `frame.c`.

`ponytail:` notes to leave in the code:
- There is no time sync between the peers. A host running fast just stalls now and then. Add a GGPO-style frame-advantage slowdown if that micro-stutter shows.
- There is no NAT traversal. Use port forwarding or Tailscale. UDP hole punching through a rendezvous server can come later, if wanted.

## Verification
1. On one machine, run `rodland --host` and `rodland --join 127.0.0.1`. Play a 2-player game through a level load and quit both.
2. `diff` the prefs-dir files `net-host.log` and `net-join.log`. They must be identical.
3. Replay one with `rodland --log net-host.log`. It must play the same game.
4. Packet loss: build with a debug env var (`RODLAND_NET_DROP=20`) that drops 20% of outgoing packets. Play and confirm there are no visible freezes and that step 2 still holds. The drop hook stays in, since it costs one line.
5. Desync path: temporarily flip one byte of `ram` on one side and check that the "desync at frame X" stop fires within 50 steps.
6. Cross-platform: host on macOS and join from Windows (and from Linux, if available). Play through at least one level load and a boss, with no desync stop, then `diff` the two logs. Before that, as a cheaper first check, replay one session log with `--log` on each OS and compare where it ends up. That needs a `--hash-at-end` stderr line in `main.c` (a few lines), which can stay as a debugging aid.
7. `mise run test` still passes, since the core didn't change.
8. Windows: the CI build links with `ws2_32`.
