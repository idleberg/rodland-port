# 04: Parity covers game over and the high-score entry (`master3`)

Status: ready-for-agent

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** a one-player master run that loses every life on level 0, enters a high score at game over, and returns to the attract mode with the new score on the table. Parity passes the whole run.

- The user records it with `mise run record master3`, scoring enough to enter the table, and notes the last vsync once the new score is showing. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (`InGame`, game over, the high-score entry, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_master3` ctest next to `parity_master1` that skips when the capture isn't present.
- `HiScoreSave` (`$C872`) writes sector `$6DF`. In the port the write stays a no-op, but its `DiskIo` call is paired with its logged load and checked like any other.
- Run the port-routines loop until parity passes, with a Musashi differential test for each translated routine. Log one line per translated routine under `## Comments`.

**Blocked by:** 01 (Start every master run without a floppy overlay).

- [ ] `master3` is recorded and captured without an overlay, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master3` ctest are in.
- [ ] `parity_master3` passes the whole run, the high-score save's `DiskIo` call included.
- [ ] `mise run test` passes, every parity ctest included.

## Comments
