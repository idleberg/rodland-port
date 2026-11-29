# 02: Netplay survives packet loss

Status: ready-for-agent

Spec: [Netplay](../spec.md).

**What to build:** proof, and the record handling behind it, that dropped, duplicated or reordered packets never desync the game or freeze it for long.

- The receiver keeps only records it hasn't seen. Duplicates and stale records are dropped, and `ack` only advances over steps received in order.
- A `RODLAND_NET_DROP=<percent>` environment variable drops that share of outgoing packets. It stays in as a debugging aid.
- Loopback tests that need no ADF exercise the protocol directly: packet encode and decode, ack advance, duplicate and stale records, the 64-record cap, and the 128-step ring wrap. That way they run in CI despite ADR 0002.

**Blocked by:** 01 (Two instances play one game over loopback).

- [ ] With `RODLAND_NET_DROP=20` on both peers, a 2-player game through a level load shows no visible freezes.
- [ ] After that game, `net-host.log` and `net-join.log` are still byte-identical.
- [ ] The protocol tests run in `mise run test` and in CI without an ADF.
