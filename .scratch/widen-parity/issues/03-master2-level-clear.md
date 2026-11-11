# 03: Parity covers clearing level 0 (`master2`)

Status: ready-for-agent

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** a one-player master run that clears level 0, goes through the transition, reaches level 1's `InGame` and plays it for about 10 s. Parity passes the whole run, so the level clear and level 1's setup (its record, map pack, map and enemies) match the original.

- The user records it with `mise run record master2` and notes the last vsync. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (`InGame` for level 0 and level 1, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_master2` ctest next to `parity_master1` that skips when the capture isn't present.
- Run the port-routines loop until parity passes. That includes `LevelPlay`'s setup branches that only other levels take, and any other branch the run reaches. Each translated routine gets a Musashi differential test.
- Log one line per translated routine under `## Comments`. This ticket can span several sessions.

**Blocked by:** 01 (Start every master run without a floppy overlay).

- [ ] `master2` is recorded and captured without an overlay, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master2` ctest are in.
- [ ] `parity_master2` passes the whole run.
- [ ] `mise run test` passes, every parity ctest included.

## Comments
