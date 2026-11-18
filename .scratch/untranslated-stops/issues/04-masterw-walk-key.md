# 04: Parity covers Space during a walk-on (`masterW`)

Status: done

Spec: [Close the untranslated stops](../spec.md).

**What to build:** a short master run that presses Space (key code `$40`) while a figure walks on, so the walking task reads it on its animation frame 2 (`Walk key`, `$CE70`). Parity passes the run, and whatever the original does with the key is translated.

- Find out first which screens run the walking task (loading screen, story pictures), so the user knows when to press Space. Note it here.
- Record (`mise run record masterW`), capture, measure anchors, commit the fixture and add `parity_masterW`, as for any master run. Press Space more than once if one press might miss frame 2.
- Run the port loop until parity passes, with a Musashi test for the translated branch.

**Blocked by:** None (can start immediately).

- [x] Where Space is read during a walk-on is noted here.
- [ ] ~~`masterW` is recorded and captured, and its fixture log and `parity_masterW` ctest are in.~~ Dropped: unreachable in practice, see Comments.
- [x] `Walk key` (`$CE70`) is translated ~~, and `parity_masterW` passes~~. Checked in `test_hiscore_show` instead.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-18: Where it's read. The walkers run only on the attract high-score table (`HiScoreShow`, `$C824`), never on a story picture or loading screen. The check isn't on an animation frame: `$146` is the bank byte of `OBJ_FRAME`, so it's walker 2 (`$CD7E`, bank 2, spawned `$82` ticks in, starting at x `$10C` y `$A0`). It's read once, on the frame walker 2 reaches x `$80` on its top pass (y `$1C`), about 8 s after the table appears.
- What it does: walker 2 spawns `TaskWalkDrop` (`$CD38`, bank 2 frame 1), which falls from the walker, speed `+$4000` a frame, to y `$D1`, then shows frame `$C` until the epoch moves. The walker steps once, expires itself (`$50E6`) and goes. Translated in `Walk`; checked in `test_hiscore_show` (third pass, `LastKeyCode` seeded to `$40` on both sides).
- Why a plain press can't reach it: `VblKeyCommands` (`$BDBE`) clears `LastKeyCode` at the top of every VBL, before `RunTaskListVbl`, and its only early return (demo quit) needs `DemoMode`, which is clear on the table. But `VblHandler` drops the mask (`move #$2000,SR` at `$BD24`) and leaves PORTS on, so on the original the keyboard interrupt can land mid-handler, between `VblKeyCommands` and walker 2's check, on that one frame. That's the only way in: a fraction of one frame per attract cycle.
- The port can't replay that either: capture files every key under the next `VblHandler` entry, and `KeysIn` runs before `VblKeyCommands`, so the key is always cleared first. A `masterW` would need the input log to place a key inside the VBL task list (say, before a given task), which is a frame-model change and wants an ADR. Waiting on the user: record anyway and see if FS-UAE ever lands Space there, add that log feature, or mark `$CE70` unreachable in practice like the sites in ticket 01.
- 2026-11-18: Decided: `$CE70` is **unreachable** in practice (ticket 01 updated). No `masterW`, no frame-model change. The branch stays translated and checked by Musashi; it can never fire in the port, since its input model clears the key first. `mise run test`: 23/23 pass.
