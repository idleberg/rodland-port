# 09: Parity covers levels 20 to 24 (`master12`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through the second boss stage, then levels 20 to 24 and into the start of level 25. Parity passes the whole run, and live play gets through it with no stop.

- Kinds `$B` and `$E` start on level 20; level 22 has cell pairs again.
- Nothing in 01's list is new here past the two kinds, so whatever parity names is the work.
- The user records it with `mise run record master12` and notes the last vsync once level 25 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master12` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 08 (`master11`).

- [x] `master12` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master12` ctest are in, and parity passes the whole run.
- [x] `session1` reaches level 25, and its replay ctest passes.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-21: Checked before recording: kinds `$B` and `$E` already have their walk, attack (`TaskReachE`) and look branches in `enemy.c`, every bonus path is in `BonusTask`, and `LevelCellPairs` came with 08. Nothing to translate ahead. The user is recording `master12`.
- 2026-11-21: Recorded `master12` (last vsync 17445) with the pause cheat (P, Help ×5, P; Space ends a level) through the earlier levels, then levels 20 to 24 played. Capture next, in the user's shell.
- 2026-11-21: The user's capture: 16519 frames (last `$4086`), 7402 settled, 93 loads, 292 tier 2 dumps. The game starts at `S 4 BC68` after `S 1 BBE4`, as master5's does, so parity starts `--from 2`. The cheat is on from `$47A`; Space ended each level from `LevelIndex` 0 to 19 and both boss stages (`$16` in 111 frames, `$17` in 181). Fixture log `tests/fixtures/master12.log` and the `parity_master12` ctest added. Nothing new to translate: every stop was CPU time or a `TaskHud` rule.
- `$200` (picture 1's pages, fire held): CPU time. The VBL at `$1FA` caught the original in `PrintString`'s `FireEdge` (`$4AF0`), after the page's `CopperWrite` and cursor moves and before its first glyph, so its 4-tick glyph cadence ran a frame later than the port's and it saw the fire release at `$1FF`. `trace_print_late` now also takes a pc in `FireEdge` (`$4AE2..$4B05`) with the reference's `PrintCol`/`PrintRow` the glyph's. The oracle's `$C61A` wait calls it, so it follows. Checked in `test_reflog`.
- `$C5E` (`LoadingScreen` before boss stage 0): CPU time, `trace_loading_late`. With levels skipped nothing prints between two loading screens, so `PrintColours` was still `$CEC2` and the rule never waited; the port cleared `FadeDark` a frame early. The rule now waits for `FadeDark` 0 too (`$100` after the `FadeOut` before it, cleared just before `PrintColours` is set). Checked in `test_reflog`.
- `$2062` (`LevelIndex` 20): `TaskHud` (ADR 0012). A split (`$2060`, `AFFE`), then `TaskImageSum`'s loop (`$2061`), then `Yield` (`$2062`): `trace_hud_site` only took "past the draw" for a settled frame right after a split, so it gave no site and the port lapped into the score that changed in the frame. It now takes it after a cycling frame too (`AEDE`). Checked in `test_reflog`.
- `$28FB` (`LevelIndex` 22): `TaskHud`. In `Yield` just after a split (`$28FA`), with `$28FB` settled at `AEF6`: the reference had drawn the scores already at `$28FA` (the score changed in VBL `$28FA` and `$28FB` doesn't draw it). `trace_hud_site` now takes the next frame's site when it's further on in the round than the least one. Checked in `test_reflog`.
- `$294C` (`LevelIndex` 22): `TaskHud`. In `Yield` between `AEEE` and `$294D`'s `AEE6`: the site is a bound, but `trace_hud_bound` left out a settled next frame (master8's `$55CE`, the main list idle). The reference's HUD bitmap changes in `$294D` (the score), so TaskHud was short of it: `trace_hud_bound` now counts a settled next frame whose HUD shows a draw this frame's doesn't, and the port stays at `AEEE` while its HUD matches. Checked in `test_reflog`.
- 2026-11-21: `parity_master12` passes the whole run (7402 settled frames). `mise run test` passes, 30 of 30, master1..11, 8-2, demo1, boot and session1 included. Still to do: `session1` from a live play to `LevelIndex` 25.
- 2026-11-21, after the review: a `test_reflog` case for `trace_print_late`'s `FireEdge` range, and ADR 0012 amended with the three `TaskHud` rules ($2062, $28FA, $294C).
- 2026-11-21 (live play, `last-session.log`, CSL, with the pause cheat): no stop through `LevelIndex` 0 to 24 and into 25 (the log ends at `$35C3`). Its last load is at `$346C` and Esc quits at `$356C`, so `session1` is that log cut at `$356B`, before the quit: `session: 356C frames, replayed twice the same, audio too, ends on level 25`. `mise run test` passes, 30 of 30.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 4 BC68`) / parity's start | `4` / `2` (`--from 2`) |
| Level 0 `InGame` set / cheat on / clear | `$3D4` / `$47A` / `$4AD` |
| `LevelIndex` 1 / set / clear | `$4BB` / `$506` / `$541` |
| `LevelIndex` 2 (after picture 2) / set / clear | `$5B6` / `$76B` / `$7A5` |
| `LevelIndex` 3 / set / clear | `$7B3` / `$7F6` / `$833` |
| `LevelIndex` 4 / set / clear | `$841` / `$884` / `$8BF` |
| `LevelIndex` 5 / set / clear | `$8CD` / `$910` / `$946` |
| `LevelIndex` 6 / set / clear | `$954` / `$9CF` / `$A0A` |
| `LevelIndex` 7 / set / clear | `$A18` / `$A78` / `$AFA` |
| `LevelIndex` 8 / set / clear | `$B08` / `$B4B` / `$B89` |
| `LevelIndex` 9 / set / clear | `$B97` / `$C08` / `$C41` |
| Boss stage 0 (`InGame` `$FFFF`) / clear | `$CD6` / `$D45` |
| `LevelIndex` 10 / set / clear | `$EC7` / `$10A1` / `$10D6` |
| `LevelIndex` 11 / set / clear | `$10E4` / `$1127` / `$1166` |
| `LevelIndex` 12 / set / clear | `$1174` / `$11EC` / `$1221` |
| `LevelIndex` 13 / set / clear | `$122F` / `$1272` / `$12AD` |
| `LevelIndex` 14 (after picture 3) / set / clear | `$13A4` / `$1549` / `$1584` |
| `LevelIndex` 15 / set / clear | `$1592` / `$162F` / `$1667` |
| `LevelIndex` 16 / set / clear | `$1675` / `$16B8` / `$175A` |
| `LevelIndex` 17 / set / clear | `$1768` / `$17AB` / `$185D` |
| `LevelIndex` 18 / set / clear | `$186B` / `$18DD` / `$191A` |
| `LevelIndex` 19 / set / clear | `$1928` / `$199C` / `$19D3` |
| Boss stage 1 (`InGame` `$FFFF`) / clear | `$1AAA` / `$1B5F` |
| `LevelIndex` 20 (played from here) / set / clear | `$1CE0` / `$1E9C` / `$2313` |
| `LevelIndex` 21 / set / clear | `$2322` / `$2365` / `$277C` |
| `LevelIndex` 22 (cell pairs) / set / clear | `$278A` / `$27CD` / `$3033` |
| `LevelIndex` 23 / set / clear | `$3041` / `$3084` / `$36AB` |
| `LevelIndex` 24 / set / clear | `$36BA` / `$3731` / `$3F55` |
| `LevelIndex` 25 / set | `$3F63` / `$400A` |
| Last frame | `$4086` (16519 frames) |
| Settled frames / tier 2 dumps / loads | 7402 / 292 / 93 |
