# 05: Parity covers the first boss stage (`master8`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through levels 0..6, then levels 7, 8 and 9, the first boss stage (`PlayGame every tenth level`, `$46D2`) and into the start of level 10. Parity passes the whole run, and live play gets through it with no stop.

- Level 9 has two kind-2 enemies, the first that attack (`EnemyAttack kind 2 shot`, `$882E`: only from level 2 on with fewer than 6 enemies left). Let one attack before smashing it.
- After level 9 the boss stage plays: six enemies of kind `$16` (`TaskBoss16`, `$7B3A`), song 8, `BossStageOn` (`ObjectDraw short screen`, `$551E`) and `ObjectVanish`/`ObjectReappear` (`ObjectDraw both lists`, `$5542`/`$558A`). Beat it so `BossClear` (`$4B3E`) shows.
- This was 03's scope before 01 split it.
- The user records it with `mise run record master8` and notes the last vsync once level 10 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master8` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 03 (`master7`).

- [x] `master8` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master8` ctest are in, and parity passes the whole run.
- [x] `PlayGame every tenth level` (`$46D2`), `TaskBoss16` and `BossClear` are translated.
- [x] `session1` reaches past the boss stage, and its replay ctest passes.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-18: Recorded `master8` (last vsync 34941). Capture running in the user's shell.
- 2026-11-18: The user's capture: 33721 frames (last `$83B8`), 18758 settled, 75 loads, 626 tier 2 dumps. The game starts at `S 2 BC68`, so parity starts `--from 3`. Fixture log `tests/fixtures/master8.log` and the `parity_master8` ctest added.
- `$8F8` (level 0): HUD timing. Settled in `MainLoop` right after a settled `TaskHud` site had no target, so `TaskHud` lapped and drew lives that changed in the frame; the original drew them at `$8F9`. Such a frame (in `Yield`/`MainLoop`, the frame before settled) now targets the next frame's site, or the yield before its draw when the next is mid-draw (`$55CE`: the original had drawn EXTRA on its way to `$55CF`'s `$AED6`), else the last site back (`trace_hud_site`). The step stays there under ADR 0012's same-site rule. Checked in `test_reflog`.
- `$173C` (`LevelIndex` 2): HUD timing. A settled step the short way to another site got there on its first pass and ran on into `HudDrawLevel` while the rest of the list settled; the original drew the level number only at `$18D7`. Such a step now holds `TaskHud` there (`HudHold`) once it arrives, unless it follows two splits or is a past-hook frame, and laps only if the HUD still differs (`frame.c`'s `MainLoop`, the oracle the same).
- `$18DC` (level 2's start): CPU time. The VBL at `$18DB` caught the original in `EnemiesSpawn`'s loop (`$5E30`) with two of three enemies out, so the third enemy's first step came a frame later. No breakpoint slot left, so a trace rule: `trace_enemy_spawn_late` (unsettled, pc in `$5E1A..$5E3B`, the reference's `EnemiesLeft` no more than the port has out), and `EnemiesSpawn` waits a frame before a spawn for each (`EnemySpawnWait`, through `EnemySpawnLateHook`); the oracle waits the same at `$5E2E`. Checked in `test_reflog`.
- `$5007` (level 7): HUD timing. A split target reached on the first pass wasn't held, so `TaskHud` finished `HudDrawLives` and drew a score the original drew at `$500A`. A split is where the VBL caught it: `TaskHud` is now held there while the frame hasn't moved (port and oracle).
- `$538A` (level 7 to 8): the runner's track residue (ADR 0010). The freed track buffer at `$70E18` was never allocated over, and the `$5327` load read through a new one at `$550D0`; `TrackRead` dropped the old buffer's mask without taking its residue, so the MFM the original still holds there showed. A read through another buffer now takes the old one's residue first.
- `PlayerTerrain`'s floor bit past column 15 (`$AD36`, level 8 at `$5FCD`, the player off the left edge at x `$FFF7`): `TaskPlayer` is a VBL task, so `d3`'s upper half is what the main list held when the VBL came, mostly `TaskHud` after a text draw: `TextGlyph`'s last `move.l (a0)+,d3`, its colour pattern's last long (`LeftD3`; the lives pattern's is 0, so the walls apply, as the reference shows). Checked in `test_routines` (`test_player_terrain`, both edges, three `d3`s).
- master1..7, demo1 and boot still pass after each step; the oracle is clean on master1, 2, 5, 7 and 8 up to `$5FCC`. Next: `EnemyAttack kind 2 shot at $882E` (level 9, `$6417`).
- `EnemyAttack` kind 2's shot (`$882E`) isn't a shot: it lets out another enemy (`TaskEnemyLetOut`, `$96DA`), one more in `EnemiesLeft`, leaving path 1's bonus (`$9E9C`). It drops (state 3, `$2C` frames) from 10 pixels to the side the kind 2 faces, facing the other way, then runs `TaskEnemy`'s loop (`$8342`, now `EnemyRun`); no epoch watch of its own, no `InGame` wait, no puff. Checked in `test_routines` (`test_enemy_let_out`, both facings, 150 frames of the new one).
- `$644E` (level 9): the track buffer's MFM. The let-out's block was allocated over the freed track buffer, and `EnemyTurn` read its `E_BLOCKED` (+`$13D`) before anything wrote it: MFM `$4A` in the original (no direction blocked, so the level-with turn, storing into `FloorMap`), 0 in the port (left blocked, so the trail turn, writing `Trails`). `DiskRead` now fills the buffer with zeros' MFM (`$AA`), never 0..3 as no MFM byte is; the real bytes depend on where the read started. The oracle and the test harness's `DiskIo` seams fill it the same, and the oracle now takes `TrackRead`'s residue rule too. master1..7, demo1 and boot still pass. Next: `PlayGame every tenth level at $46D2` (`$6F5D`).
- 2026-11-18: Restored the comments and anchors lost in `d826153` (from `e07adcc`); the anchors re-measured against `work/ref/master8` all match.
- `BossStage` (`$46D2`, `flow.c`): `LevelPlay`'s shape with the boss record (`BossRecordSet`, `$5D06`: `$389A` + the tens × `$74`), map pack `$21` + the tens, a second screen (`BossScreenAlloc`/`BossScreenFree`, `$BBA0`/`$BBB0`: a copper list struct at `$CA6(a6)`, `TaskRender`'s second copy's source), song 8, `BossStageOn` (`$351F`), no hurry, no slide-in, no `RenderInGame`; `BossClear` if it was won.
- `$6FDA`: CPU time. The VBL caught the original in `MapDraw` from `$6FD4` to `$6FD8`, and in `PaletteSet` at `$6FD9`, so its `QueueClearBoth` came after `$6FD9`'s VBL. There's no sync point here (a level has `$48BA`), so a trace rule: `trace_boss_setup_late` (unsettled, pc in `MapDraw`/`MapDrawList`/`TileCopy`, or with `palette` in `PaletteSet` and its `ColorScale` helpers but not the fades), waited after `MapDraw` and after `PaletteSet` (`BossSetupWait`); the oracle waits the same at `$4732` and `$4770`. Checked in `test_reflog`.
- `TaskBoss16` (`$7B3A`, `enemy.c`, from `TaskEnemy`): in from the side, then still in one of six slots (`BossSlots`, `$1890`), drawn into the screen (`ObjectVanish`, `$5CB8`); a row up or down into a free slot towards a player (`BossBusy`, `$188C`), letting out minions while fewer than `$B` are out, nine rod hits (200 points each and knocked back, `ObjectReappear`, `$5CD8`; 1000 the last). Its hit flashes the screen (`TaskFlash`, `$BC28`) and plays effect `$C` (`TaskSfxBossHit`, `$E648`).
- `TaskBossMinion` (`$7EBA`): arcs out of the boss, walks, hops between `$50` and `$B0`, falls, and is knocked away by a rod tip (100 points); its kinds `$17`, `$18` and `$1B` stop for the later bosses.
- `ObjectDraw`'s window bottom is `$D0` while `BossStageOn` (`$551E`), and its two-list draws: `$5542` (vanishing) also draws into the screen and moves that entry onto the shown list's queue, zeroing its size word first, which ends that queue; `$558A` (reappearing) copies its entry onto the shown list's queue and the screen's.
- `$7281` and `$745C`: HUD timing. A VBL in `TaskImageSum`'s loop (`$52D0..$52E1`, a word a pass) finds the main list cycling as in `Yield`, but had no target, so the step went to the cap and `TaskHud` drew a score that changed in the frame. `trace_hud_site` now treats such a frame like a settled one: the next frame's site, else the last site back; a settled frame after one the same. Checked in `test_reflog`.
- `BossClear` (`$4B3E`): two lines drawn into both lists, faded in, then into the screen, the fireworks (`TaskFireworks`, `$9838`: six bursts of 16 sparks in bank `$1A`), 10000 points for each player in, `$122` ticks.
- `$7C07`: residue (ADR 0011). `TaskFireworks` is a `$116`-byte main-list task, and `ObjectSpawn` copies its +`$15C`..+`$163` into each burst and they into each spark: past its block, where the original holds an ended task's stack. A copy of residue the port still holds is now residue too (`residue_copy` through `ResidueCopyHook`, from `ObjectAlloc`). Checked in `test_parity`.
- Checked in `test_routines`: `test_boss16` (both sides of the screen, from master8's `$7081`: moves, minions, nine hits, to its end) and `test_boss_clear` (from `$7BA2`). `parity_master8` passes the whole run (18758 settled frames); master1..7, demo1 and boot still pass.
- `test_frame`'s one-split case had failed since `e07adcc` (the `$5007` hold): the split step now leaves `TaskHud` held at the split, so the short way to `$AEDE` takes 2 passes, not 3 (10 with a round, not 11). The expectation is updated; `mise run test` passes, 25 of 25. Still to do: `session1` from a live play through the boss stage.
- 2026-11-19, after the review: each routine checked on its own too. `test_boss_stage` (`BossStage` from `$6F54` with instant loads: six bosses in, then ended, `BossClear`, the second screen freed), `test_task_flash`, `test_fireworks`, `test_object_vanish` (`$5542`/`$558A`, with and without `BossStageOn`, cut at the bottom, `ObjectsHidden` held), `test_sfx` with effect `$C` (28 frames), `test_sprite_draw` at bottom `$D0`, and `test_boss16` with player 2 above it (moving both up and down). `mise run test`: 25 of 25.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 2 BC68`) / first settled dump (`--from`) | `2` / `3` |
| Level 0 `InGame` set / clear | `$633` / `$D44` |
| `LevelIndex` 1 / set / clear | `$D53` / `$D9E` / `$135E` |
| `LevelIndex` 2 / set / clear | `$173C` / `$18F2` / `$1FAC` |
| `LevelIndex` 3 / set / clear | `$1FBB` / `$1FFE` / `$2694` |
| `LevelIndex` 4 / set / clear | `$2A29` / `$2BAE` / `$32F7` |
| `LevelIndex` 5 / set / clear | `$3306` / `$3349` / `$39FD` |
| `LevelIndex` 6 / set / clear | `$3D92` / `$3EF0` / `$4A0E` |
| `LevelIndex` 7 / set / clear | `$4A1C` / `$4A82` / `$52A7` |
| `LevelIndex` 8 / set / clear | `$5641` / `$5793` / `$6292` |
| `LevelIndex` 9 / set / clear | `$62A0` / `$6316` / `$6F4F` |
| Boss stage (`InGame` `$FFFF`) / clear | `$6FE6` / `$7B9E` |
| `LevelIndex` 10 / set / clear (game over) | `$7D20` / `$7EFA` / `$832D` |
| Last frame | `$83B8` (33721 frames) |
| Settled frames / tier 2 dumps / loads | 18758 / 626 / 75 |

### `master8-2`

A second run from boot (the user's, 2026-11-19, last vsync 32742), past the boss stage into most of level 11. Before level 7 (`LevelIndex` 6) the loading figure walks off: the tick count's low 13 bits were 0 at `$4000`, in the loads (`TaskLoading`'s `$4E98`, already translated). Its freed block at `$401B8` in the `$409A` dump still holds the walk anim (`$4EDF`), x `$FFE6` and dx −1, and parity compares it. Fixture `tests/fixtures/master8-2.log`, ctest `parity_master8-2` (`--from 3`), which passes the whole run.

- `$56B8` (level 10's start): CPU time. The VBL at `$569D` caught the original at the end of `SpawnTask` (`$5272`), `TaskCount` up by 4: two enemies, `TaskLevelEnd` and `TaskHurry`, not yet the scroll-in, which came a frame later. `trace_slide_in_late` now also waits for a VBL in `SpawnTask` (`$520A..$527D`) while the reference has no more tasks than the port before its spawn (`TaskCount`, `$1402(a6)`, in tier 1); the oracle the same. `trace_tier1` gives -1 for a trace without `vars.bin`. Checked in `test_reflog`.
- `$6A2E` (the boss stage): HUD timing, as master8's `$7281`. The VBL at `$6A2C` caught `BossStage`'s wait for its end (`$479E`); `cycling` now takes that loop (`$4790..$479F`), `LevelPlay`'s (`$4940..$494F`) and `AnyPlayerActive` (`$463A..$4649`) as it takes `TaskImageSum`'s. master1..8, demo1 and boot still pass. Checked in `test_reflog`.

| What | Frame |
|---|---|
| Game start (`S 2 BC68`) / first settled dump (`--from`) | `2` / `3` |
| Level 0 `InGame` set / clear | `$610` / `$C62` |
| `LevelIndex` 1 / set / clear | `$C71` / `$CBC` / `$10A7` |
| `LevelIndex` 2 / set / clear | `$152B` / `$16E0` / `$1D82` |
| `LevelIndex` 3 / set / clear | `$1D91` / `$1DD4` / `$2594` |
| `LevelIndex` 4 / set / clear | `$2928` / `$2AAE` / `$3486` |
| `LevelIndex` 5 / set / clear | `$3495` / `$34D8` / `$3BB8` |
| `LevelIndex` 6 (the walk-off at `$4000`) / set / clear | `$3F4D` / `$40B5` / `$44FC` |
| `LevelIndex` 7 / set / clear | `$450A` / `$4570` / `$4F43` |
| `LevelIndex` 8 / set / clear | `$4F52` / `$4F95` / `$565C` |
| `LevelIndex` 9 / set / clear | `$566B` / `$56DC` / `$5CB0` |
| Boss stage (`InGame` `$FFFF`) / clear | `$60D6` / `$7080` |
| `LevelIndex` 10 / set | `$7202` / `$73DC` |
| Last frame | `$7B07` (31496 frames) |
| Settled frames / tier 2 dumps / loads | 17605 / 590 / 69 |

- 2026-11-19 (live play, `stop-20261119-205628.log`): stopped at `$2C84` in level 5 (`LevelIndex` 4), `untranslated: EnemyAppear held at $A7B8`. An enemy caught (state 4) while it puffs (`EnemyLook`'s puff) is put where its player carries it each frame (`P_CARRY`, x and y), unless that's 0. Checked in `test_routines` (`test_enemy_look`, carried and let go). The log now replays to its end. The play for `session1` starts again.
- 2026-11-19 (live play, `last-session.log`, `$6FB6` frames, no stop): `LevelIndex` turns 10 at `$69D3`, after the boss stage. `session1` is that log cut at `$6B64`, `$190` frames later: `session: 6B64 frames, replayed twice the same, audio too, ends on level 10`. `mise run test` passes, 26 of 26.
