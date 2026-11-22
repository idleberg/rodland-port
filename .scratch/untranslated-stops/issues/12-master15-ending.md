# 12: Parity covers the last levels, the last boss and the ending (`master15`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through level 34, then levels 35 to 39, story picture 4, the last boss stage, and on through the ending into the high-score entry. Parity passes the whole run, and live play gets through it with no stop.

- Picture 4 shows after level 39, before the boss stage.
- The last boss is one kind `$19` (`TaskBoss19`, `$6106`). Beating it sets `GameWon` (`$633C`), which ends the game: picture 5 (`PlayGame picture 5`, `$4626`), `GameOverScreen` and the high-score entry. Enter a name and let the table show.
- 01 couldn't tell from the code whether "Please Try Again" shows after a win; this run shows it.
- The user records it with `mise run record master15` and notes the last vsync once the high-score table shows. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master15` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 11 (`master14`).

- [x] `master15` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master15` ctest are in, and parity passes the whole run.
- [x] `TaskBoss19` and `PlayGame picture 5` (`$4626`) are translated.
- [x] The user plays live from boot to the ending with no stop.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-22: The user's capture (last vsync 38011): 36620 frames (last `$8F0B`), 18490 settled, 143 loads, 676 tier 2 dumps. The game starts at `S 2 BC68`, and frame 0 is settled with a dump, so parity runs from 0 (no `--from`). Space ended each level from `LevelIndex` 0 to 34 and the first three boss stages. Levels 35 to 39, picture 4, the last boss stage and the ending were played through, with a name entered at the high-score entry. Fixture log `tests/fixtures/master15.log` and the `parity_master15` ctest added. Before any translation, parity matched every frame up to `$5D44`, where it stopped on `TaskEnemy type at $6106`.
- "Please Try Again" shows after a win. `GameWon` is set at `$827C`, but `LevelIndex` stays `$27`: the level loop breaks on no player in before it counts up to `$28`, so `GameOverScreen` (`$4D00`) prints it.
- `TaskBoss19` (`$6106..$70A8`), `enemy.c`: four forms, each beaten form letting out the next and the change's four parts (`$63E2`, `$6446`, frames from `$6406` by `BossPose`, `$189C(a6)`); a second-form spark (`$675E`), the third form's halo (`$6A3E`) and hands (`$6A96`, `$6B82`) with their fan of shots (`$6B18`), the last form's mouth (`$6DD2`) with fireballs (`$6FA8`, `$7004`) and eyes (`$6E44`) with rain (`$6EF6`, `$6F18`); `Boss19Beaten` (`$633C`) sets `GameWon` and lets out the fall (`$634C`). `$6C04` and `$6EC4` are dead copies of `$6790` and stay untranslated. Checked in `test_routines` (`test_boss19`).
- `TaskBossMinion` kind `$1B` (`$7EE0`, `$80F4`), `enemy.c`: the last boss's shots fly along the dx, dy their hand gave them, then hop, walk and are knocked away like the other kinds (`MinionLooks`' fourth row). Checked by `test_boss19`.
- `PlayGame picture 5` (`$4626`), `flow.c`: `PictureScreen(5)` when `GameWon`, in `PlayGameEnd` (`$4600`, split out of `PlayGame`). Checked in `test_routines` (`test_play_game_end`).
- `PlaySfx` now returns the `d0` it leaves (`$7F`, or `$64` with no channel): `$6748` spawns the spark at that priority with `bsr $53EC` straight after `BossHitFlash`.
- `$6B6C` (the first change): the part's loop at `$6446` goes back to `$644A`, so `ObjectAnimStop` runs once and `OBJ_ANIM_LEFT` counts down from 0 each frame.
- `$8EAC` (`AttractTitle`'s `ScreenClear` after the high-score table): the real blitter. The sync at `$BBE4` came in `$8EAB`, and the VBL at `$8EAC` found the blit `$1C60` bytes short of the end, still `$FF`. Both the port and the oracle had finished it. Parity and the oracle now mask a `ScreenBlit`'s unreached tail at the dump after its sync (ADR 0016, `blit_tail_mask`). Checked in `test_parity` (`test_screen_blit_tail_is_masked`).
- `$8EF5`: the original reached `$BC46` after the log's last frame, so no line is left for it. A sync with none left now waits out the log (ADR 0016, `input_sync_vbls`). Checked in `test_reflog`.
- The differential harness (`tests/diff.c`) now takes the original's residue at each matching compare, as parity does (ADR 0015). The mouth's `OBJ_DY` low word is an ended task's stack residue, which `Boss19Fire` copies into each fireball.
- 2026-11-22: `parity_master15` passes the whole run (18490 settled frames), and the oracle passes from `$8DCD` to the end. master1..14, 8-2, demo1, boot and session1 pass unchanged.
- 2026-11-22 (live play, `last-session.log`): no stop from boot through `LevelIndex` 39, the last boss stage, picture 5 (its load at `$821A`, sector `$400`) and into the ending; the log ends at `$8595` with no stop log written. `session1` is the whole log: `session: 8596 frames, replayed twice the same, audio too, ends on level 39`.
- 2026-11-22: `mise run test` passes, 33 of 33, with the new `session1`.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 2 BC68`) / parity's start | `2` / `0` |
| Level 0 `InGame` set / clear | `$589` / `$970` |
| `LevelIndex` 1..9 (Space) | `$97F`..`$121D` |
| Boss stage 0 (`InGame` `$FFFF`) / clear | `$12B2` / `$1321` |
| `LevelIndex` 10..19 (Space, picture 3 before 14) | `$14A2`..`$2035` |
| Boss stage 1 / clear | `$210D` / `$2280` |
| `LevelIndex` 20..29 (Space) | `$2401`..`$2D40` |
| Boss stage 2 / clear | `$2E2A` / `$3027` |
| `LevelIndex` 30..34 (Space) | `$31A9`..`$3713` |
| `LevelIndex` 35 (played from here) / set / clear | `$3721` / `$3792` / `$3D21` |
| `LevelIndex` 36 / set / clear | `$3D30` / `$3DA2` / `$4268` |
| `LevelIndex` 37 / set / clear | `$4277` / `$42E2` / `$4641` |
| `LevelIndex` 38 / set / clear | `$4650` / `$46C1` / `$54A9` |
| `LevelIndex` 39 / set / clear | `$54B8` / `$54FB` / `$5A1A` |
| Picture 4 (load, sector `$3F1`) / its last page | `$5A28` / `$5C42` |
| Last boss stage's loads / `InGame` `$FFFF` | `$5C56`..`$5D37` / `$5D56` |
| First form beaten / second form in | `$6B58` / `$6B59` |
| `GameWon` set (`$633C`) / `InGame` clear | `$827C` / `$8524` |
| `PlayGameEnd`'s `ScreenClear` / picture 5 (load, sector `$400`) | `$86AF` / `$86B1` |
| `GameOverScreen` / high-score entry | `$89AC` / `$8A77`..`$8A7F` |
| Title loads after the table / `AttractTitle`'s `ScreenClear` | `$8DD8` / `$8EAB` |
| Last frame | `$8F0B` (36620 frames) |
| Settled frames / tier 2 dumps / loads | 18490 / 676 / 143 |
