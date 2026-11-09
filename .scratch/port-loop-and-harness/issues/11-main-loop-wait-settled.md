# Count the main loop's wait after MapPackFree as settled

Status: done
Blocked by: 

Spec: [Port loop and verification harness](../spec.md), user story 20 (settled frames). Found in ticket [09](09-record-master-run.md).

## What to build

Only 16 of master1's 1706 frames are settled, so parity checks almost nothing. Bucketing the trace's interrupted PCs by nearest preceding code symbol gives 734 × `MapPackFree`, 390 × `Unpack`, 207 × `CiaDelay`, 139 × `DiskIo`, 122 × `CiaTimerPoll`, 12 × `Yield`. The 734 most likely sit in unnamed code just after `MapPackFree`.

1. In Ghidra, find and name the code those PCs fall in (`mise run symbols-export`). Note what it does in `re/notes.md`.
2. Decide whether a frame interrupted there has the same state at every hit, the way a frame interrupted in `Yield`, `MainLoop` or `RunTaskList*` does: a main-list wait or idle point, not the middle of a computation.
3. If it does, add its PC range to the capture's settled rule, with a unit test. If it doesn't, record why under `## Answer` and leave the rule alone.

Loader frames (`Unpack`, `DiskIo`, `Cia*`) stay unsettled by design ([Loader to pack reads](../../runtime-model/issues/10-loader-to-pack-reads.md)).

## Acceptance

- [x] The code is named in `re/symbols.txt` and described in `re/notes.md`.
- [x] The decision and its reason are under `## Answer`.
- [x] If the rule changed: a unit test shows a PC in the new range counts as settled and one just outside doesn't. `mise run test` passes.

## Answer

The 734 PCs aren't in `MapPackFree`. They're in `TaskHud` (`$AED0`), a main-list task that's the next thing after it, plus its six draw routines `$AF04`..`$B19E` (all named in `re/symbols.txt`, described in `re/notes.md`). Every draw masks VERTB through `IntsOffNest`, so the vblank is held back to the end of a draw and fires on the unmask. The interrupted PC is the draw's return address.

**Settled: `TaskHud`'s own loop, `$AED0`..`$AF04` (438 master1 frames).** The loop is nothing but `bsr Yield`, `bsr HudDraw*` and `bra`. A hit there falls between two draw steps, with no draw half-done and `IntsOffNest` back at 0. That's the state the task has entering `Yield`, which already counts. "Same state" here means the same kind of rest point, not the same bytes. Which of the six draws ran last varies from hit to hit, just as a `Yield` hit varies by which task is switching. The rule now takes `TaskHud` as one more routine name (optional, unlike the other three), with a unit test in `test_reflog.c`.

**Not settled: `$AF88`, `$AFFE`, `$B076` (290 frames).** These are the returns from the player 1 half of `HudDrawScores`, `HudDrawLives` and `HudDrawExtras`. The player 2 half hasn't run yet, so the step is half done. They sit inside the `HudDraw*` routines, which stay outside the rule.

Recomputed from master1's PCs: 454/1706 settled (was 16), longest gap 421. `trace.txt` keeps its old flags until the run is captured again (ticket 12).

Caveat for parity: `TaskHud` yields at a different site on each pass and never waits. The port's `MainLoop` stops once two passes yield at the same sites, so with `TaskHud` alive it may hit `STEP_CAPPED`, and the HUD phase (`$18BC`/`$18BE`/`$18C4`, `$350E` text buffer in tier 1) depends on CPU time in the original. Parity will show whether that needs its own fix or mask.
