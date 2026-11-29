# 04: A peer that leaves or doesn't match stops cleanly

Status: ready-for-agent

Spec: [Netplay](../spec.md).

**What to build:** every way a netplay session can end early stops the game with a clear message instead of hanging.

- **Mismatch:** the host answers a `HELLO` whose magic, protocol version or ADF hash differs with `REJECT` and a reason. The joiner stops with that reason, for example "different ADF".
- **Peer left:** no packet for 5 s stops the game with "peer left". That includes waiting at the handshake.
- **Quit:** Ctrl+Q or closing the window sends a few `BYE` packets first, so the other side stops at once with "peer left".

**Blocked by:** 01 (Two instances play one game over loopback).

- [ ] Joining with a different ADF stops the joiner with a reason that names the ADF.
- [ ] Killing one peer mid-game (no `BYE`) stops the other with "peer left" within about 5 s.
- [ ] Ctrl+Q on one peer stops the other at once.
