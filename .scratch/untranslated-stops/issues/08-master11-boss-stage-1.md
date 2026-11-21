# 08: Parity covers levels 17 to 19 and the second boss stage (`master11`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through level 16, then levels 17, 18 and 19, the second boss stage and into the start of level 20. Parity passes the whole run, and live play gets through it with no stop.

- Levels 17 and 19 have the first cell pairs (`LevelCellPair`, `$5D84`).
- The boss stage after level 19 is one kind `$17` (`TaskBoss17`, `$76CC`). Beat it.
- The user records it with `mise run record master11` and notes the last vsync once level 20 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master11` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 07 (`master10`).

- [x] `master11` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master11` ctest are in, and parity passes the whole run.
- [x] `LevelCellPair` and `TaskBoss17` are translated.
- [x] `session1` reaches level 20, and its replay ctest passes.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-21: Translated ahead of the recording, from the code. The user is recording `master11`.
- 2026-11-21: Recorded `master11` (last vsync 37151). The user played `LevelIndex` 17 with the cell pairs (the "teleporting doors"). Capture next, in the user's shell.
- `LevelCellPairs` (`$5D6C`, `level.c`): each of the record's longs at `+8`/`+$C` is two (column, row) words, the low one first. Each end goes into `CellPairs` as x, y = (column + 1, row + 1) × 16, and tiles `$15`, `$17`, `$16`, `$18` are drawn at its 2×2 cells (`CellPairEnd`, `$5D90`/`$5DB4`). A negative long clears its 8 bytes, as before. The player's warp (`$A902`) was already in C; master11 checks it if the run warps. Checked in `test_routines` (`test_level_cell_pairs`: `LevelIndex` 17, 19, 22 and 30's records, and level 0's).
- `TaskBoss17` (`$76CC`, `enemy.c`): after `$96` ticks it rises from below (state 1), then spawns a part beside it, or one each side in the middle (`TaskBossPart`, `$792A`), and a spout above (`TaskBossSpout`, `$7A28`) that lets out minions. It holds still for `$32` frames (state `$B`, `ObjectVanish`). Then each frame it checks for a rod hit on a part (`Boss17Hit`/`BossPartCheck`, `$7AA8`/`$7B12`: flash, sound `$C`, no points, `$A` frames' cool-down), and one time in `$80` sinks (state 2, `$90` frames). From below it rises again at another column (`Boss17Move`, `$7852`). After `$14` hits it shakes and sinks for `$12C` frames (state 9), then ends.
- `TaskBossMinion` kind `$17` (`$7EE0` and its four state branches): a random dx at `+$170`; it falls from the spout up to 2 pixels a frame, turning about every 8 frames (`$80AC`), hops from `$C8` with a pixel of dx (`$8154`), walks with anim `$8032` at 4 ticks, frames `$14`/`$15`, and doesn't hop at random. Checked in `test_routines` (`test_boss17`: four seeds, a rod on a part until 20 hits; across the seeds it rises in the middle and sinks early, and every minion state runs). First run from master8's boss-stage dump without bank `$17`; once captured, moved to master11's `$78E6`, so everything is drawn too.
- 2026-11-21: The user's capture: 35991 frames (last `$8C96`), 19924 settled, 85 loads, 682 tier 2 dumps. The game starts at `S 2 BC68`, as master9's and master10's do, so parity starts at frame 0 (there's no dump at 3). Fixture log `tests/fixtures/master11.log` and the `parity_master11` ctest added. The run warps through a cell pair on `LevelIndex` 17 (`$6BC7`) and 19 (`$71C6`).
- `$214C` (`LevelIndex` 6, a level with lifts): CPU time. The VBL at `$214B` caught the original in `ObjectSpawn` after its `IntsOn` (`$53AA`), during the first lift's spawn, so the second lift and the enemies spawned after it and first ran a frame later. The port spawned them all at `$214A`. A trace rule: `trace_setup_spawn_late` (unsettled; pc in `LevelLifts`/`LevelCellPairs`/`LevelBobbers`, `$5D34..$5E19`, or past `ObjectSpawn`'s `IntsOn`, `$53A0..$53AB`; the reference's `TaskCount` no more than the port's). Before each lift's and bobber's spawn, and before `EnemiesSpawn`, the port waits a frame (`SetupSpawnWait`), and the oracle waits at `$5D56`, `$5DF8` and `$5E1A`. Checked in `test_reflog`.
- `$2C88` (`LevelIndex` 8's scroll-in): CPU time. The VBL at `$2C83` caught the original in `AllocMem` (`$4FF4`), under a spawn's `SpawnTask`. `trace_slide_in_late`'s `SpawnTask` case now covers `AllocMemWait` and `AllocMem` (`$4F8C..$4FF5`) too.
- `$78AB` (the boss stage's setup): `trace_boss_setup_late`'s palette case took the VBL at `$78AA` in `ColorScale` (`$BC92`) for `PaletteSet`'s, but it was `FadeIn`'s first step, so the port's `QueueClearBoth` came a frame late. The case now also needs `CopperListA`'s queue empty in the reference's tier 1. After `QueueClearBoth` it holds the full-screen clear, and master8's `$6FD9` (in `PaletteSet`) still waits. Checked in `test_reflog`.
- `$8102` (the boss stage, player 1's death flight off the right edge to x `$109`): after `PlayerDie`, `PlayerTerrain` runs once at column 16, where `$AD36`'s floor bit is bit 16 of `d3`. `TaskPlayer` resumes with the `d3` the VBL task before it left: here the boss, whose `SpriteDraw` sets `d3` to its modulo (`$C352: moveq #$22,d3`, upper half clear), so walled. The port's `LeftD3` only followed `TextGlyph` (`$FFFFFFFF`), so the player walked a pixel on. `SpriteDraw` now sets `LeftD3` too. In master9's boss stage (`$56FC`) no object drew before the player, and `VblHandler` restores the main list's registers at its end (`$BD6A`). So the port's `VblHandler` now saves and restores `LeftD3`, as it does `a5`. master1..11, 8-2, demo1 and boot pass. `SpriteDraw`'s `d3` is checked in `test_routines` (`test_sprite_draw`: its upper half after each draw, clipped or not).
- 2026-11-21: `parity_master11` passes the whole run (19924 settled frames). `mise run test` passes, 29 of 29. Still to do: `session1` from a live play to `LevelIndex` 20.
- 2026-11-21, after the review:
  - The minions' frames and walk are one per-kind table (`MinionLooks`), and kind `$17`'s drop is `MinionDrop` (`$80AC`). Its dx field is named `M_DX`.
  - The boss's spawns are `BossPartsOut`/`BossSpoutOut` (`$78F4`/`$79FE`).
  - The three late-spawn rules share `ref_word_at_most`, and `gfx.c` uses `reflog.h`'s `COPPER_QUEUE`.
  - `mise run test` still passes, 29 of 29.
- 2026-11-21 (live play, `last-session.log`, CSL): no stop through `LevelIndex` 17 to 19, the second boss stage and into `LevelIndex` 20 (the log ends at `$935A`). The level's last load is at `$8F48`, so `session1` is that log cut `$190` frames later, at `$90D8`: `session: 90D9 frames, replayed twice the same, audio too, ends on level 20`. `mise run test` passes, 29 of 29.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 2 BC68`) / first dump (parity's start) | `2` / `0` |
| Level 0 `InGame` set / clear | `$383` / `$821` |
| `LevelIndex` 1 / set / clear | `$830` / `$87B` / `$C60` |
| `LevelIndex` 2 / set / clear | `$D62` / `$F16` / `$1106` |
| `LevelIndex` 3 / set / clear | `$1115` / `$1158` / `$153F` |
| `LevelIndex` 4 / set / clear | `$154E` / `$1591` / `$1ACB` |
| `LevelIndex` 5 / set / clear | `$1ADA` / `$1B1D` / `$20FF` |
| `LevelIndex` 6 / set / clear | `$210E` / `$218A` / `$2590` |
| `LevelIndex` 7 / set / clear | `$259F` / `$25FF` / `$2C70` |
| `LevelIndex` 8 / set / clear | `$2C7F` / `$2CC2` / `$321A` |
| `LevelIndex` 9 / set / clear | `$3229` / `$329A` / `$3693` |
| Boss stage 0 (`InGame` `$FFFF`) / clear | `$3729` / `$45CE` |
| `LevelIndex` 10 / set / clear | `$474F` / `$4928` / `$4DFC` |
| `LevelIndex` 11 / set / clear | `$4E0A` / `$4E4D` / `$51AB` |
| `LevelIndex` 12 / set / clear | `$51B9` / `$5231` / `$56D9` |
| `LevelIndex` 13 / set / clear | `$56E7` / `$572A` / `$5B68` |
| `LevelIndex` 14 (after picture 3) / set / clear | `$5CE0` / `$5E84` / `$62C5` |
| `LevelIndex` 15 / set / clear | `$62D3` / `$6370` / `$6629` |
| `LevelIndex` 16 / set / clear | `$6638` / `$667B` / `$6A59` |
| `LevelIndex` 17 (cell pairs) / set / clear | `$6A68` / `$6AAB` / `$6CAD` |
| `LevelIndex` 18 / set / clear | `$6CBB` / `$6D2D` / `$7108` |
| `LevelIndex` 19 (cell pairs) / set / clear | `$7116` / `$718A` / `$77DF` |
| Boss stage 1 (`InGame` `$FFFF`) / clear | `$78B6` / `$8833` |
| `LevelIndex` 20 / set | `$89B5` / `$8B72` |
| Last frame | `$8C96` (35991 frames) |
| Settled frames / tier 2 dumps / loads | 19924 / 682 / 85 |
