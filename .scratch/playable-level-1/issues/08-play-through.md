# 08: Play-through to the start of level 2

Status: ready-for-agent

Spec: [Playable level 1](../spec.md).

**What to build:** the milestone. The developer launches `rodland`, plays from boot through level 0 and level 1 to the start of level 2 with one player, and nothing stops.

- Each stop met on the way: if a master run already reaches the branch, fix it with the port loop. If not, record a small master run that does (the session log only reproduces it, it isn't a parity fixture), and run the loop on that.
- Extend the committed session log so it plays to the start of level 2, and keep the live-log replay ctest passing.
- Log each stop and how it was closed under `## Comments`.

**Blocked by:** 05 (Session logs and freeze on stops), 06 (`master4`).

- [ ] The developer has played from launch to the start of level 2 with no stop.
- [ ] The committed session log reaches the start of level 2, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.
