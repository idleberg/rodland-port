# 06: Parity covers clearing level 1 with the hurry-up (`master4`)

Status: ready-for-agent

Spec: [Playable level 1](../spec.md).

**What to build:** a master run that plays level 1 long enough for the hurry-up to come on, clears it, and reaches the start of level 2. Parity passes the whole run.

- The user records it with `mise run record master4` and notes the last vsync once level 2 has started. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (first `InGame`, the hurry-up, the level-1 clear, level 2's `InGame`, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_master4` ctest that skips when the capture isn't present.
- Run the port-routines loop until parity passes: `TaskHurry` (`$9AA4`), `LevelSlideIn`'s branch for levels from 2 (`$C050`), level 2's setup, and any other branch the run reaches. Each translated routine gets a Musashi differential test.
- Log one line per translated routine under `## Comments`, as port-routines did.

**Blocked by:** None (can start immediately).

- [ ] `master4` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master4` ctest are in.
- [ ] `parity_master4` passes the whole run.
- [ ] `mise run test` passes, every parity ctest included.
