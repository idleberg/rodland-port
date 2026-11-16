# 10: Parity passes master5 through the EXTRA bonus

Status: done

Spec: [Playable level 1](../spec.md).

**What's wrong:** `parity --from 2 tests/fixtures/master5.log work/ref/master5` stops at `$1274`, 16 frames into the EXTRA bonus (`$CF34`). The translation is checked (`test_extra_bonus`), and the oracle drifts the same way (from the dump at `$1291`), so this is the original's CPU time. After the bonus's `ScreenClear` (`S 1270 BBE4`) the original is still in `PaletteRefresh`/`PaletteSet` (`ColorScaleBy`, `$BC8A`) at `$1273`, so letter E's first draw lands a frame later than in the port. The letters' `WaitTicks` keep that frame's lag through the screen, and no sync point lies between the clear and the letters.

A sync point at `$CF78` (after the bonus's `PaletteSet`, before the letters) is the obvious fix, but ADR 0009's set has no room:

- Every one of the nine is needed. Dropping each in turn (its lines stripped from every fixture log, the port skipping it) breaks at least one of master1..5 and demo1. `$CA74`, the rarest, is needed by master3 and demo1.
- Ten don't replay. Capturing master1 with `$CF78` added failed twice ("no debugger prompt … the replay stalled", then "pass 2 didn't replay pass 1's frames"). The same capture with the usual nine reproduced `tests/fixtures/master1.log` byte for byte.

**What to build:** a way to fit this time into nine points, or more points into a replay. Candidates, none tried:

- One point at `PaletteSet` (`$BAAC`, between its two copper-list writes) standing in for `FadeIn`'s `$BC68` and `FadeOut`'s `$BC46`. In a fade the next instruction after `PaletteRefresh` is the `bsr WaitFrame` both points sit on, so the fades sync at about the same moment. But the point also fires at every other `PaletteSet` (17 call sites in the port), one of them on the VBL list (`TaskExtraFlash`, `$CF02`). Every run has to be re-captured.
- Finding out why FS-UAE 3.2.35's replay stops being deterministic with more breakpoints (count, or how often they're hit), and whether capture's own four can share with sync points.

Then add a `parity_master5` ctest (with `--from 2`) and run the port loop on whatever comes after `$1274`: the rest of the bonus, picture 2, level 2's loading screen and setup.

**Blocked by:** None.

- [x] Parity passes master5 from `$2` to its last frame.
- [x] `parity_master5` is in, and `mise run test` passes.

## Comments

- 2026-11-16: The breakpoint count was never the limit. FS-UAE 3.2.35 has 20 slots (`BREAKPOINT_TOTAL`). The failed ten-point captures were host input: in playback FS-UAE's recorder truncates the recording on any host input event and records from there (`WARNING: Truncating recording` in `fs-uae.log.txt`, after a debugger resume). With `$CF78` as a tenth point, master1 reproduced its fixture byte for byte. Capture now stops on FS-UAE's `record input event` line and names the event.
- master5's recording has Cmd+D at vsync 7349 (input event 290, `SPC_ENTERDEBUGGER`). The nine-point capture ended there at `$1908`; capture now carries on past a recorded debugger key, and master5 runs to `$198D` (6542 frames, 3119 settled).
- Sync points added, all in `ExtraBonus`: `$CF78` (before the letters), `$CFD0` and `$CFF2` (after each image sum, ~6 frames of CPU each), `$D06E` (after the last `PaletteRefresh`, before `BankUnref`). 12 points plus capture's 4 (5 during a load), 17 of 20 slots.
- ADR 0012: when the main list was busy (an unsettled step before, or a wait in this one), `TaskHud` goes a round more if the HUD bitmap differs at the site (`$1274` EXTRA letters, `$16DA` level number). The oracle does the same; it runs master5 `--from 2` to the end clean.
- Translated `EnemyThink` state 8, the charge (`$89C0`), checked in `test_enemy_think`.
- `$198D` is the recording's end, a few seconds into level 2's play, after its loading screen and setup; state 8 was the only stop on the way. `mise run test` passes all 21 (master1..5, demo1, boot, session1, routines).
- Re-captured as `work/ref/master5`; the nine-point capture is kept as `work/ref/master5-ninepoints`.
