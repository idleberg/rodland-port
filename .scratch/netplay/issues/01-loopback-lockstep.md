# 01: Two instances play one game over loopback

Status: ready-for-agent

Spec: [Netplay](../spec.md).

**What to build:** `rodland --host [port] [--delay N]` and `rodland --join <addr>[:port]`, so two instances on one machine play one 2-player game together. This is the tracer bullet: every later netplay ticket builds on it.

- **CLI:** the default port is 7777 and the default delay is 3. The host is player 1 (`JoyPort1`) and the joiner is player 2 (`JoyPort0`). Each peer ORs all its local devices (both of today's port reads) into its own player's byte. `--log` together with `--host` or `--join` is an error.
- **Transport:** UDP with raw BSD sockets, and Winsock on Windows (link `ws2_32`). There's no new dependency, and the socket is non-blocking. The host learns the peer's address from the first valid hello and ignores every other address.
- **Handshake:** the joiner resends `HELLO` every 100 ms until it gets an answer. `HELLO` carries a magic number, the protocol version and the ADF's SHA-256. The host answers with `READY`, which carries the delay. Neither side boots until the handshake is done, and the window title says "waiting for peer" until then. A mismatch only has to be refused here; ticket 04 adds the `REJECT` message.
- **Lockstep keyed by Step** (one core step call), not by Frame. A load can run several frames inside one step.
  - At step `s`, a peer sends its local input for step `s+D`. Steps `0..D-1` are empty input on both sides.
  - When the peer's input for the next step is missing, stepping stalls. Events and rendering keep running, and the accumulator stays capped as it is today.
  - Game keys: the host's keys come first, then the joiner's, up to the key limit. Either player can pause or press Esc.
- **Input packet (big-endian):** `u8 type, u32 ack, u32 first, u8 n`, followed by `n` records of `u8 joy, u8 nkeys, u8 keys[16]`. The records are every local input after the peer's last ack, capped at 64. One packet goes out every loop iteration, including while stalled. Ring buffers hold 128 steps.
- **Session logs:** they are recorded unchanged, from the merged input, and saved as `net-host.log` / `net-join.log` in the prefs dir.
- **Docs:** add a **Step** entry to `GLOSSARY.md`: one core step call, possibly several frames during a load. Fix Tick's definition, which uses "step" loosely, and list "step" under its _Avoid_. Add ADR 0017, "Netplay is delay-based lockstep, no rollback". The no-savestates limit comes from ADR 0006, so rollback, joining a game in progress and resyncing are all out. The spec's "The limit" paragraph is the body.
- Leave the two `ponytail:` notes from the spec: there is no time sync between peers, and no NAT traversal.

**Blocked by:** None (can start immediately).

- [ ] `rodland --host` and `rodland --join 127.0.0.1` on one machine play a 2-player game through a level load, and both quit cleanly.
- [x] `net-host.log` and `net-join.log` are identical, except for their `REC` line and the last frames of the peer that quit later.
- [x] `rodland --log net-host.log` replays the same game.
- [x] `--log` with `--host` or `--join` exits with an error.
- [x] `GLOSSARY.md` has **Step**, and ADR 0017 exists.
- [x] `mise run test` passes, and the Windows CI build links.

## Comments

Beyond the ticket, each needed by it:

- **Boot's frame is drawn only once it has a copper list.** Boot leaves `Cop1lc` at 0, and the loop's first pass drew boot's frame before any Step ran. Plain play got away with it because its first event poll outlasts a period, so a Step ran first. Netplay has already pumped the window while waiting for the peer, so both peers stopped at frame 0 with a display error.
- **Stop logs are `stop-host-…` / `stop-join-…` in netplay.** Two peers on one machine that stop in the same second (a desync, ticket 03) would otherwise overwrite each other's stop log. This is the same reason the session logs have separate names.
- **`--delay` is 0..30.** Above about 30, the unacked inputs (at most 2 × delay + 2) could pass the 64 records one INPUT packet carries. `--delay` without `--host` is a usage error, since the host sends its delay to the joiner.
- **An INPUT packet goes out on new input, or every 20 ms, rather than every loop iteration.** Without vsync the loop spins at about 1 kHz. The cost is up to about 20 ms of extra latency after a lost packet.
- The packet's ack is sent as `next` (the Step needed next), and Steps before the delay are never sent, since both peers know they're empty.
