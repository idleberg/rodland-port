# 02: Parity covers the attract demos (`demo1`)

Status: ready-for-agent

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** a master run with no input. The attract mode runs through both demos and returns to the title screen. The port plays the demos from the main image's streams like the original, and parity passes the whole run.

- The user records it with `mise run record demo1`, touching nothing, and notes the last vsync once the title screen is back after the second demo. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (first demo `InGame`, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_demo1` ctest next to `parity_master1` that skips when the capture isn't present.
- Run the port-routines loop until parity passes: demo playback (`DemoStreamStart` `$B34E`, `PlayerReadInput` playback `$B3A0`) and any other branch the run reaches. Each translated routine gets a Musashi differential test. The demo recorder (`$B3BC`) stays out of scope.
- Log one line per translated routine under `## Comments`, as port-routines did.

**Blocked by:** 01 (Start every master run without a floppy overlay).

- [ ] `demo1` is recorded and captured without an overlay, and its anchors are recorded here.
- [ ] Its fixture log and `parity_demo1` ctest are in.
- [ ] `parity_demo1` passes the whole run.
- [ ] `mise run test` passes, every parity ctest included.

## Comments
