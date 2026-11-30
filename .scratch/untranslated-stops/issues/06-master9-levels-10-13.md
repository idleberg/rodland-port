# 06: Parity covers levels 10 to 13 and picture 3 (`master9`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through the first boss stage, then levels 10 to 13, story picture 3 and into the start of level 14. Parity passes the whole run, and live play gets through it with no stop.

- Kinds 6 and 7 start on level 10; lifts on levels 10 and 12.
- Level 11 has the first path-5 enemies (`$A20E`): smash one to death before every flower is picked.
- Picture 3 shows after level 13.
- The user records it with `mise run record master9` and notes the last vsync once level 14 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master9` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 05 (`master8`).

- [x] `master9` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master9` ctest are in, and parity passes the whole run.
- [x] `$A20E`'s bonus is translated.
- [x] `session1` reaches level 14, and its replay ctest passes.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-19: Recorded `master9` (last vsync 32095). The user notes that in level 12 (`LevelIndex` 11) killing an enemy revealed a new special. Capture next, in the user's shell.
- 2026-11-19: The user's capture: 31058 frames (last `$7951`), 17223 settled, 73 loads, 580 tier 2 dumps. The game starts at `S 2 BC68`, as master6's does; parity starts at frame 0 (no dump at 3, and the title's dumps hold a task at `$B2C0`, no resume point). Fixture log `tests/fixtures/master9.log` and the `parity_master9` ctest added.
- `$13BA` (the EXTRA bonus after level 2): CPU time. Fire at `$13B9` cut `ExtraBonus`'s waits short; with `PrintDelay` 0 the name and `$DB14` print with no yield, and the VBL at `$13BA` caught `BigGlyph` at column `$12`, row `$16`, before the +10000, the epoch bump and the life. The port ran it all in `$13B9`, so `TaskExtraFlash` saw the epoch a frame early (`TaskCount` `$0A`, not `$0B`, at `$13BB`). A trace rule: `trace_print_late` (unsettled, pc in `BigGlyph`, the reference's `PrintCol`/`PrintRow` the glyph's), and `PrintChar` waits before the glyph (`PrintLateWait`); the oracle the same at `$C61A`. master1..8, 8-2, demo1 and boot still pass. Checked in `test_reflog`.
- `$4AD9` (the boss stage): an overrun. At `$4AD7` and `$4AD8` the VBL handler found the next VBL already pending at `$BD44`; the original takes it at the `rte`, so the main list gets no time in the frame (every run's reference keeps its pc after an overrun: 1048 of 1049, master8-2's `$65E5` aside). The port ran a step anyway, and `TaskHud` lapped into a score two frames early. An overrun frame now runs no passes (`Overran`, `CoreStep`), keeping the step's result; the oracle the same. Checked in `test_frame` (`test_overrun_sets_frame_skip`).
- `$50CE` and `$5469` (the boss stage): HUD timing. A cycling frame (settled in `Yield`/`MainLoop`, or in `TaskImageSum`'s loop) before a frame caught mid-draw has the next draw only as a bound from above; the original got there late in the busy frame, and drew the score after it changed. With the port's HUD matching the reference's at the step's start, `TaskHud` now stays at its site for the step (`trace_hud_bound`, `HudBoundHook`, `HudStay`), a split too; the oracle the same. Not when the next frame settled at a site: the main list was idle and `TaskHud` got there first (master8's `$55CE`). Checked in `test_reflog` (`test_hud_bound`). master1..8, 8-2, demo1 and boot still pass. Next: `bonus at $A20E` (`$6452`, `LevelIndex` 11).
- `TaskBonus5` (`$A20E`, `bonus.c`, path 5's bonus): taken, a `$18` by `$18` fountain: each frame for `$FA` frames a spark (`TaskBonusSpark`, `$A2BA`) into each free one of its four `Beams` pairs, dx −8..7 and dy −10..5 pixels with the random's high word as the fraction (`swap d0`), falling `$6000` a frame for 10 frames; it waits until all four are clear.
- `$72FB` (level 14's start, after picture 3): the runner compared a frame the port passed inside a step (`LoadingScreen`'s `$4E18` wait, then the level's loads) against the RAM after the step. It now compares before each waited frame's VBL too (`WaitingFrameHook`, `compare_pending`). Then CPU time: `ScreenClear`'s blits drained on the real blitter until after `$72FB`, settled before the "Loading" print; the port's blits are instant. No breakpoint slot left, so a trace rule: `trace_loading_late` (the reference's `PrintColours` not yet `$CEC2`, which `LoadingScreen` sets next, but within `$40` frames), waited after `LoadingScreen`'s `ScreenClear` (`LoadingWait`); the oracle the same at `$4DFC`. master1..8, 8-2, demo1 and boot still pass. Checked in `test_reflog`. Next: `EnemyAttack kind 8 swoop at $887A` (`$7537`, `LevelIndex` 14).
- `EnemyAttack` kind 8's swoop (`$887A`, `enemy.c`, level 14 on): below `$52` left, pulled towards its player by `E_SWOOP` (`+$16C`, `$1000` up or down, from its look at `$904C`), turned back at `$10` left; `OBJ_DY` at most a pixel a frame either way, half a pixel a frame along the way it faces, anim `$89B9`. `parity_master9` passes the whole run (17223 settled frames).
- Checked in `test_routines`: `test_bonus_paths` with path 5 (`$A20E`, taken or not, a spark's pair cleared by a hit) and `test_enemy_swoop` (up and down, both facings, `$64` frames to the walk).
- 2026-11-19: `mise run test` passes, 27 of 27, at `01b6d0c`. Still to do: `session1` from a live play to level 14.
- 2026-11-19 (live play, `last-session.log`, `$6AE5` frames, no stop): the first play ran on the Goonies trainer crack (the play binary takes the remembered ADF, not `$RODLAND_ADF`), so it was played again on CSL. `LevelIndex` turns 14 by `$6666`; `session1` is that log cut at `$67F6`, `$190` frames later: `session: 67F6 frames, replayed twice the same, audio too, ends on level 14`.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 2 BC68`) / first dump (parity's start) | `2` / `0` |
| Level 0 `InGame` set / clear | `$3A1` / `$B48` |
| `LevelIndex` 1 / set / clear | `$B57` / `$BA2` / `$11B3` |
| `LevelIndex` 2 / set / clear | `$142A` / `$15E1` / `$1C7A` |
| `LevelIndex` 3 / set / clear | `$1C89` / `$1CCC` / `$23C7` |
| `LevelIndex` 4 / set / clear | `$25D9` / `$2773` / `$2C4F` |
| `LevelIndex` 5 / set / clear | `$2C5D` / `$2CA0` / `$30B8` |
| `LevelIndex` 6 / set / clear | `$30C6` / `$3142` / `$3541` |
| `LevelIndex` 7 / set / clear | `$3550` / `$35AF` / `$40DC` |
| `LevelIndex` 8 / set / clear | `$40EA` / `$412D` / `$465B` |
| `LevelIndex` 9 / set / clear | `$466A` / `$46DB` / `$49AF` |
| Boss stage (`InGame` `$FFFF`) / clear | `$4A45` / `$58D7` |
| `LevelIndex` 10 / set / clear | `$5A59` / `$5C33` / `$6234` |
| `LevelIndex` 11 / set / clear | `$6242` / `$6285` / `$65FA` |
| `LevelIndex` 12 / set / clear | `$6608` / `$6680` / `$6BF6` |
| `LevelIndex` 13 / set / clear | `$6C05` / `$6C48` / `$7138` |
| `LevelIndex` 14 (after picture 3) / set | `$72F9` / `$749D` |
| Last frame | `$7951` (31058 frames) |
| Settled frames / tier 2 dumps / loads | 17223 / 580 / 73 |
