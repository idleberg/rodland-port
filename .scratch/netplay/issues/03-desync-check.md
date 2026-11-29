# 03: Desync stops the game

Status: ready-for-agent

Spec: [Netplay](../spec.md).

**What to build:** if the two peers' game states ever diverge, both stop within 50 steps with "desync at frame X", instead of playing on in two different games.

- Every input packet also carries `u32 hash_step, u32 hash`: the FNV-1a hash of emulated RAM at the latest step that's a multiple of 50.
- When the hashes differ at the same `hash_step`, the game stops. The session logs are kept, so a `diff` shows where the two runs parted.

**Blocked by:** 01 (Two instances play one game over loopback).

- [ ] A normal loopback game runs through a level load with no desync stop.
- [x] Flipping one RAM byte on one side (a temporary hack, not committed) stops both peers with "desync at frame X" within 50 steps.
