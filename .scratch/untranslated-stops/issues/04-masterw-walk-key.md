# 04: Parity covers Space during a walk-on (`masterW`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md).

**What to build:** a short master run that presses Space (key code `$40`) while a figure walks on, so the walking task reads it on its animation frame 2 (`Walk key`, `$CE70`). Parity passes the run, and whatever the original does with the key is translated.

- Find out first which screens run the walking task (loading screen, story pictures), so the user knows when to press Space. Note it here.
- Record (`mise run record masterW`), capture, measure anchors, commit the fixture and add `parity_masterW`, as for any master run. Press Space more than once if one press might miss frame 2.
- Run the port loop until parity passes, with a Musashi test for the translated branch.

**Blocked by:** None (can start immediately).

- [ ] Where Space is read during a walk-on is noted here.
- [ ] `masterW` is recorded and captured, and its fixture log and `parity_masterW` ctest are in.
- [ ] `Walk key` (`$CE70`) is translated, and `parity_masterW` passes.
- [ ] `mise run test` passes, every parity ctest included.
