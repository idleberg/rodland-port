# 10: Parity covers levels 25 to 29 and the third boss stage (`master13`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through level 24, then levels 25 to 29, the third boss stage and into the start of level 30. Parity passes the whole run, and live play gets through it with no stop.

- Kinds `$C` and `$D` start on level 25: let a kind `$D` shoot (`EnemyAttack kind $D shot`, `$88CE`).
- Level 27 has the first bobbers.
- The boss stage after level 29 is one kind `$18` (`TaskBoss18`, `$70AC`). Beat it.
- The user records it with `mise run record master13` and notes the last vsync once level 30 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master13` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 09 (`master12`).

- [x] `master13` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master13` ctest are in, and parity passes the whole run.
- [x] Kind `$D`'s shot and `TaskBoss18` are translated.
- [x] `session1` reaches level 30, and its replay ctest passes.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-21: Translated ahead of the recording, from the code. `mise run test` passes, 30 of 30. The user records `master13` next.
- `TaskBoomerang` (`$9622`, `enemy.c`, kind `$D`'s shot from `EnemyAttack` at `$88CE`): out at 4 pixels a frame the way the enemy faces, slowed and turned back by `$FFFFEC4F` (16.16) a frame; up at 1, pulled down by `$A3D`, the pull turned at `$32` frames left. A player it touches dies. `Shot` holds its x, y and dx's top word for the kind's look, cleared at the end. `$64` frames. Checked in `test_routines` (`test_enemy_boomerang`: master12's `$4011`, each side, player 1 ahead dies, far behind doesn't).
- `TaskBoss18` (`$70AC`, `enemy.c`): after `$96` ticks, down from `$FFC8` in the middle at half a pixel a frame to `$70` (state `$E`). Then it swings side to side (`Boss18Swing`, `$73C6`: pulled back by `$800` past `$40` from a side, dx within a pixel a frame), rises to `$18` (1) and falls back (2) from `$50`, or now and then from `$20`. After `$12C` frames rising it can hover (`$B`, `$740A`: rising slower than a pixel between `$30` and `$60`) for `$64` frames, slowing by a sixteenth a frame, then drops to the floor at `$99` (7) and stays `$64` frames. A rod tip within `$30` is a hit (`Boss18Hit`/`$7686`: flash, sound `$C`, `$A` frames' cool-down); after `$1E` it rises (9) and falls off the bottom to `$1F4`. Drawn `QuakeY` (`$189A`) higher; `BossAt` follows. Its end: the last enemy ends the shots and minions (`ShotEpoch`), waits `$64` ticks and sets `LevelOver`; `EnemiesLeft` goes down twice, as in the original. `BossHalfRate` (`$188D`) is set for its life (the VBL's `FrameSkip` toggle, already in `frame.c`).
- Its children: two arms (`$745E`, `$24`/`-$25` across, `$75` up, frame `$F` once falling), the eye parts (`$754A`/`$75D0`, `$11`/`$20` up: hit, beaten and idle anims; the upper one also while the mouth is open) and the mouth (`$74A6`): unless hovering or beaten, it opens every `$1E..$5D` frames (first after `$1F4`), `BossBusy` and shown for `$13` frames, a minion out at `$F` (facing left) and 5 (right), `$20` lower.
- `TaskQuake` (`$B990`/`$B99E`, `enemy.c`): on landing and at the end. Once `FrameSkip` is clear, a frame each from the table at `$B9C8`: `QuakeY`, and the list being drawn's display window and HUD split waits (`$B9EC`) that many lines lower.
- `TaskBossMinion` kind `$18` (`$7EE0` and its state branches): `M_DY` 0; walk anim `$8037` at 3 ticks, frames `$13` falling and hopping, `$14` knocked; it drops straight down from the mouth (`Minion18Drop`, `$8128`, no `ObjectAnimStop`), hops from `$C8` with a pixel along. Checked with the boss in `test_routines` (`test_boss18`: master11's `$78E6` without bank `$18`, four seeds, a rod on it from frame `$600` until 30 hits; across the seeds every state runs, minions come out, and at least two quakes per run). Move it to master13's boss stage once captured.
- 2026-11-21: Recorded `master13` (last vsync 26547). Capture next, in the user's shell.
- 2026-11-22: The user's capture: 25608 frames (last `$6407`), 12298 settled, 112 loads, 468 tier 2 dumps. The game starts at `S 3 BC68`; frame 4 is the first settled dump, so parity starts `--from 4`. The cheat is on from `$522`. Space ended each level from `LevelIndex` 0 to 24 and both boss stages (`$16` in 111 frames, `$17` in 181). Levels 25 to 29 and the third boss stage were played through, with no Space. Fixture log `tests/fixtures/master13.log` and the `parity_master13` ctest added. `test_boss18` moved to master13's `$4395`, so the boss is drawn with its bank. Nothing new to translate: every stop was CPU time, `TaskHud`, or the keyboard.
- `$219` (picture 1, fire let go during loading): CPU time. `PictureLoad`'s `FireEdge` comes after the `Unpack` of the bank at sector `$384`. That took the original `$195..$1D0`, and fire was let go at `$1B8`. The port unpacked instantly and tested fire at `$194`, still held. The port's `Unpack` now waits while the trace has the VBL in `Unpack` (`trace_unpack_late`, `$F170..$F2D9`). This covers every `Unpack`, the big ones after loads included. Checked in `test_reflog`.
- `$5C5` (Space): keyboard. `VblHandler` lowers the mask at `$BD24` before `$BDBE` reads `LastKeyCode`, so a key interrupt that is pending at the VBL comes in and is handled by that same VBL. Capture logs the key with the next frame. The reference's tier 1 shows it: at `$5C5` `LastKeyCode` is 0 and Space has already been handled. When the next frame's logged keys don't match the reference's `LastKeyCode` at that frame (`trace_keys_early`), `VblHandler` takes them before its key commands (`KeysEarly`), and `KeysIn` skips them when that frame comes. Checked in `test_reflog`.
- `$C82` (`LevelIndex` 9's setup): CPU time. The VBL at `$C81` caught the original at the end of `SpawnTask` (`$5272`), past its `IntsOn`, with `TaskLevelEnd` already linked. So `TaskLevelEnd`'s `ObjectWatch` ran in that VBL, and `$48E0` is logged at `$C81`. `SyncPointSpawn(0x48E0, TaskLevelEnd)` now spawns before the point's last VBL when the trace has the VBL at `$5270..$5275` (`trace_spawn_linked`). Checked in `test_reflog`.
- `$12A5` and `$223A` (the level number after a bank load): `TaskHud` (ADR 0012). The frame before the load (`$126F`, in `Yield`; `$2204..$2205`, in `TaskImageSum`'s loop) has no site, so `trace_hud_site` placed `TaskHud` at the last one. The original had gone round past `HudDrawLevel` before `LevelIndex` changed, and drew the new number only a frame after the load. A cycling frame with no site, whose idle run ends in a busy stretch with no site (a load, `Unpack`, `BankLoad`) and then a settled site, now gets the yield before that site. The pass that starts the busy stretch gives `TaskHud` that one yield. Checked in `test_reflog`.
- `$1966`: the keyboard handshake. `KeyboardInt` points `VEC_L2_PORTS_CIAA` (`$68`) at `$B95A` until a CIA timer interrupt about 125µs later. Space let go just before the VBL left `$B95A` in that frame's dump. Only the CPU reads the vector, so parity masks `$68..$6B`. Checked in `test_parity`.
- `$1BB9` (the second boss stage's setup, `TaskLoading`): CPU time. The motor-off's `busy` (2) counts until the next settled frame. That includes `$1BB8`, where the original was already in `WaitFrame` (the VBL found `TaskImageSum`'s loop). So the port bumped `LevelCount` a frame late, and `TaskLoading` lived a frame longer. A load's `busy` VBLs now end at the first one the trace has the main list cycling at (`trace_cycling`). Checked in `test_reflog`.
- The oracle follows only the `TaskHud` rule, which it reads through `trace_hud_site`. The `Unpack`, early-key, spawn and `busy` rules are the port's, so the oracle still differs at `$219` and `$C82`.
- 2026-11-22: `parity_master13` passes the whole run (12298 settled frames). master1..12, 8-2, demo1, boot and session1 pass unchanged. `mise run test` passes, 31 of 31. Still to do: `session1` from a live play to `LevelIndex` 30.
- 2026-11-22 (live play, `last-session.log`, CSL, with the pause cheat through `LevelIndex` 24 and both boss stages, the last Space at `$1BD2`): no stop through `LevelIndex` 25 to 29, the third boss stage and into 30 (the log ends at `$528B`, `$175` frames after the level's last load, no quit). `session1` is the whole log: `session: 528C frames, replayed twice the same, audio too, ends on level 30`. `mise run test` passes, 31 of 31.

- 2026-11-22, after the review: `KeysEarly` only reads the next frame's input under a log with its hook set. Live, `input_frame` for that frame had reset the shared keys and written into the session log a frame early. The `$68` mask is in ADR 0009. The `test_reflog` cases check the rules' trace predicates; the port's waits are checked by `parity_master13`. `mise run test` passes, 31 of 31.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 3 BC68`) / parity's start | `3` / `4` (`--from 4`) |
| Level 0 `InGame` set / cheat on / clear | `$463` / `$522` / `$559` |
| `LevelIndex` 1 / set / clear | `$567` / `$5B2` / `$5ED` |
| `LevelIndex` 2 (after picture 2) / set / clear | `$673` / `$829` / `$863` |
| `LevelIndex` 3 / set / clear | `$871` / `$8B4` / `$90E` |
| `LevelIndex` 4 / set / clear | `$91C` / `$95F` / `$99D` |
| `LevelIndex` 5 / set / clear | `$9AB` / `$9EE` / `$A25` |
| `LevelIndex` 6 / set / clear | `$A33` / `$AAE` / `$AFB` |
| `LevelIndex` 7 / set / clear | `$B09` / `$B69` / `$BB2` |
| `LevelIndex` 8 / set / clear | `$BC0` / `$C03` / `$C41` |
| `LevelIndex` 9 / set / clear | `$C4F` / `$CC0` / `$CF9` |
| Boss stage 0 (`InGame` `$FFFF`) / clear | `$D8E` / `$DFD` |
| `LevelIndex` 10 / set / clear | `$F7F` / `$1159` / `$1191` |
| `LevelIndex` 11 / set / clear | `$119F` / `$11E2` / `$1262` |
| `LevelIndex` 12 / set / clear | `$1270` / `$12E8` / `$1320` |
| `LevelIndex` 13 / set / clear | `$132E` / `$1371` / `$13BC` |
| `LevelIndex` 14 (after picture 3) / set / clear | `$157C` / `$1721` / `$1781` |
| `LevelIndex` 15 / set / clear | `$178F` / `$182C` / `$1865` |
| `LevelIndex` 16 / set / clear | `$1873` / `$18B6` / `$18F4` |
| `LevelIndex` 17 / set / clear | `$1902` / `$1945` / `$1984` |
| `LevelIndex` 18 / set / clear | `$1992` / `$1A04` / `$1A41` |
| `LevelIndex` 19 / set / clear | `$1A4F` / `$1AC3` / `$1AFF` |
| Boss stage 1 (`InGame` `$FFFF`) / clear | `$1BD7` / `$1C8C` |
| `LevelIndex` 20 / set / clear | `$1E0E` / `$1FCA` / `$2005` |
| `LevelIndex` 21 / set / clear | `$2013` / `$2056` / `$2097` |
| `LevelIndex` 22 / set / clear | `$20A5` / `$20E8` / `$2140` |
| `LevelIndex` 23 / set / clear | `$214E` / `$2191` / `$21F8` |
| `LevelIndex` 24 / set / clear | `$2206` / `$227D` / `$22EB` |
| `LevelIndex` 25 (played from here) / set / clear | `$22F9` / `$23A0` / `$2949` |
| `LevelIndex` 26 / set / clear | `$2958` / `$299B` / `$2E88` |
| `LevelIndex` 27 / set / clear | `$2E97` / `$2EDA` / `$3332` |
| `LevelIndex` 28 / set / clear | `$3340` / `$3383` / `$39AC` |
| `LevelIndex` 29 / set / clear | `$39BB` / `$3A33` / `$42A3` |
| Boss stage 2 (`TaskBoss18`, `InGame` `$FFFF`) / clear | `$438E` / `$6075` |
| `LevelIndex` 30 / set | `$61F7` / `$63A5` |
| Last frame | `$6407` (25608 frames) |
| Settled frames / tier 2 dumps / loads | 12298 / 468 / 112 |
