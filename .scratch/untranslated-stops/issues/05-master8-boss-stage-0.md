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
- [ ] Its fixture log and `parity_master8` ctest are in, and parity passes the whole run. (in; parity reaches `$6F5D`, the boss stage)
- [ ] `PlayGame every tenth level` (`$46D2`), `TaskBoss16` and `BossClear` are translated.
- [ ] `session1` reaches past the boss stage, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.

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
