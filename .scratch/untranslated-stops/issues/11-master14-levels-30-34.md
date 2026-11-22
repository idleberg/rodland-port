# 11: Parity covers levels 30 to 34 (`master14`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through the third boss stage, then levels 30 to 34 and into the start of level 35. Parity passes the whole run, and live play gets through it with no stop.

- Level 30 has lifts, bobbers, cell pairs and a path-6 enemy at once; level 31 bobbers again.
- Nothing in 01's list is new here, so whatever parity names is the work.
- The user records it with `mise run record master14` and notes the last vsync once level 35 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master14` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 10 (`master13`).

- [x] `master14` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master14` ctest are in, and parity passes the whole run.
- [x] `session1` reaches level 35, and its replay ctest passes.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-22: The user's capture: 31176 frames (last `$79C7`), 15724 settled, 122 loads, 582 tier 2 dumps. The game starts at `S 2 BC68`, a frame earlier than master13, so parity starts `--from 3`. The cheat is on from `$7AA`. Space ended each level from `LevelIndex` 0 to 28 and the first two boss stages. Level 29, the third boss stage and levels 30 to 34 were played through. Fixture log `tests/fixtures/master14.log` and the `parity_master14` ctest added. Nothing new to translate: every stop was CPU time or `TaskHud`.
- `$241` (picture 1, the lives after the join): `TaskHud` (ADR 0012). Fire at `$1F5` joined from the attract title, and picture 1's load and `Unpack` filled `$1F8..$240`. `$241` was settled in `Yield` with no site, so the port's `TaskHud` ran a full round and drew the lives that the original drew only at `$242` (`$AEDE`). A settled frame with no site, right after a busy frame and before a frame settled at a site, now gets the yield before that site. Checked in `test_reflog` (`test_hud_site_after_busy`).
- `$2197` (`BossClear` after the second boss stage): CPU time. The VBL found the original in `Yield` before the first print, still draining `ScreenClear`'s blits. `LoadingScreen`'s wait is now `ColoursWait(colours, dark)` (`trace_colours_late`), and `BossClear` waits after its `ScreenClear` for `$4BDA` with `FadeDark` `$100`. The oracle does the same (`$4B52`). Checked in `test_reflog` (`test_colours_late`).
- `$30D2` (the third boss stage's setup): CPU time. The VBL at `$30D0` caught the original on the `bsr QueueClearBoth` (`$4770`) after `PaletteSet`, so the clear and `FadeIn`'s first step came a frame later. `trace_boss_setup_late`'s palette case covers that `bsr` too, with the queue still empty. Checked in `test_reflog`.
- `$5688` (`LevelIndex` 30, a score): `TaskHud`. `$5684..$5687` are four splits in a row. From `$5686`'s `$AF88` the original went a full round to `$5687`'s `$B076` and drew a score that changed in `$5686`. The lap rule asked the port for that round, but the split had already held `TaskHud` at `$B076`, so the step ran to the cap and the lap came only at `$5688`. A lap now drops any hold (`MainLoop`, and the oracle the same way). Checked by `parity_master14`.
- 2026-11-22: `parity_master14` passes the whole run (15724 settled frames). master1..13, 8-2, demo1, boot and session1 pass unchanged. Still to do: `session1` from a live play to `LevelIndex` 35.
- 2026-11-22 (live play, `last-session.log`, with the pause cheat through `LevelIndex` 28 and the first two boss stages, the last Space at `$20A3`): no stop through `LevelIndex` 29, the third boss stage, 30 to 34 and into 35 (the log ends at `$8087`, `$1D4` frames after the level's last load, no quit). `session1` is the whole log: `session: 8088 frames, replayed twice the same, audio too, ends on level 35`. `mise run test` passes, 32 of 32.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 2 BC68`) / parity's start | `2` / `3` (`--from 3`) |
| Level 0 `InGame` set / cheat on / clear | `$610` / `$7AA` / `$7DF` |
| `LevelIndex` 1 / set / clear | `$7ED` / `$838` / `$873` |
| `LevelIndex` 2 (after picture 2) / set / clear | `$973` / `$B27` / `$C37` |
| `LevelIndex` 3 / set / clear | `$C45` / `$C88` / `$CEC` |
| `LevelIndex` 4 / set / clear | `$CFA` / `$D3D` / `$F0C` |
| `LevelIndex` 5 / set / clear | `$F1A` / `$F5D` / `$F9A` |
| `LevelIndex` 6 / set / clear | `$FA8` / `$1024` / `$108F` |
| `LevelIndex` 7 / set / clear | `$109D` / `$10FD` / `$113B` |
| `LevelIndex` 8 / set / clear | `$1149` / `$118C` / `$11B6` |
| `LevelIndex` 9 / set / clear | `$11CB` / `$123C` / `$1274` |
| Boss stage 0 (`InGame` `$FFFF`) / clear | `$1308` / `$1377` |
| `LevelIndex` 10 / set / clear | `$14F8` / `$16D2` / `$171F` |
| `LevelIndex` 11 / set / clear | `$172D` / `$1770` / `$17B9` |
| `LevelIndex` 12 / set / clear | `$17C7` / `$183F` / `$187E` |
| `LevelIndex` 13 / set / clear | `$188C` / `$18CF` / `$190B` |
| `LevelIndex` 14 (after picture 3) / set / clear | `$1A8C` / `$1C2F` / `$1C6B` |
| `LevelIndex` 15 / set / clear | `$1C79` / `$1D16` / `$1D5A` |
| `LevelIndex` 16 / set / clear | `$1D68` / `$1DAB` / `$1DE6` |
| `LevelIndex` 17 / set / clear | `$1DF4` / `$1E37` / `$1E73` |
| `LevelIndex` 18 / set / clear | `$1E81` / `$1EF3` / `$1F32` |
| `LevelIndex` 19 / set / clear | `$1F40` / `$1FB4` / `$1FEE` |
| Boss stage 1 (`InGame` `$FFFF`) / clear | `$20C5` / `$217A` |
| `LevelIndex` 20 / set / clear | `$22FB` / `$24B8` / `$24F8` |
| `LevelIndex` 21 / set / clear | `$2506` / `$2549` / `$2584` |
| `LevelIndex` 22 / set / clear | `$2592` / `$25D5` / `$2614` |
| `LevelIndex` 23 / set / clear | `$2622` / `$2665` / `$26A3` |
| `LevelIndex` 24 / set / clear | `$26B1` / `$2728` / `$275A` |
| `LevelIndex` 25 / set / clear | `$2768` / `$280F` / `$284E` |
| `LevelIndex` 26 / set / clear | `$285C` / `$289F` / `$28DD` |
| `LevelIndex` 27 / set / clear | `$28EB` / `$292E` / `$296D` |
| `LevelIndex` 28 / set / clear | `$297B` / `$29BE` / `$29FC` |
| `LevelIndex` 29 (played from here) / set / clear | `$2A0A` / `$2A82` / `$2FF1` |
| Boss stage 2 (`TaskBoss18`, `InGame` `$FFFF`) / clear | `$30DD` / `$4E69` |
| `LevelIndex` 30 / set / clear | `$4FEB` / `$5199` / `$5E77` |
| `LevelIndex` 31 / set / clear | `$5E85` / `$5EFA` / `$658A` |
| `LevelIndex` 32 / set / clear | `$6599` / `$6637` / `$6DA0` |
| `LevelIndex` 33 / set / clear | `$6DAE` / `$6DF1` / `$73E6` |
| `LevelIndex` 34 / set / clear | `$73F5` / `$7469` / `$78AA` |
| `LevelIndex` 35 / set | `$78B9` / `$792A` |
| Last frame | `$79C7` (31176 frames) |
| Settled frames / tier 2 dumps / loads | 15724 / 582 / 122 |
