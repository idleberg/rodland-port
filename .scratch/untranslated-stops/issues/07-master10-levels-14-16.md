# 07: Parity covers levels 14 to 16 (`master10`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through level 13, then levels 14, 15 and 16 and into the start of level 17. Parity passes the whole run, and live play gets through it with no stop.

- Kind 8 starts on level 14: let one swoop (`EnemyAttack kind 8 swoop`, `$887A`).
- Kind `$A` (one on level 15, five on level 16): let one shoot (`EnemyAttack kind $A shot`, `$894E`).
- Level 16 has the first path-6 enemy (`$9F94`): smash it to death before every flower is picked.
- The user records it with `mise run record master10` and notes the last vsync once level 17 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master10` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 06 (`master9`).

- [x] `master10` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master10` ctest are in, and parity passes the whole run.
- [x] Kind 8's swoop, kind `$A`'s shot and `$9F94`'s bonus are translated.
- [x] `session1` reaches level 17, and its replay ctest passes.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-21: Recorded `master10` (last vsync 31247). It ends partway through `LevelIndex` 16, not at the start of 17, because I gave the user the wrong end level. On 16 the user only picked up a new special.
- 2026-11-21: The user kept this recording and captured it: 30271 frames (last `$763E`), 16669 settled, 71 loads, 574 tier 2 dumps. The game starts at `S 2 BC68`, as master9's does, so parity starts at frame 0 (there's no dump at 3). Only `LevelIndex` 16's clear is missing; `master11` (ticket 08) plays through 16 anyway. Fixture log `tests/fixtures/master10.log` and the `parity_master10` ctest added.
- `$380E` (`LevelIndex` 8): residue read as data. A kind 4 enemy at `$42828` starts with `E_BLOCKED` (`+$13D`) never written: `+$F5` of a level 7 enemy's ended stack, `$38` in the original (from a saved `$00059738`), 0 in the port. At `$37F2` it was level with player 1, and the port's `EnemyTry(0)` found left blocked, so `EnemyChooseDir` set `$FF`. Parity now copies the reference's bytes into the port for each residue byte the port still holds and no other rule masks, at each frame that matches (ADR 0015; `residue_mask` sets bit 1). master1..9, 8-2 and demo1 still pass. Checked in `test_parity` (`test_held_residue_takes_the_reference_bytes`).
- `TaskBonus6` (`$9F94`, `bonus.c`, path 6's bonus; master10's `$748D`, `LevelIndex` 16): taken, it follows its player's x (`BoltAim`, `$A02A`), and every 3 ticks puts a bolt (`TaskBonusBolt`, `$A054`) into each free one of its four `Beams` pairs. A bolt goes 8 pixels a frame away from where the bonus was, frames `$1313..$1315` at random, for 10 frames or until it's off screen. That's `$28` rounds with a frame after each, ending early once the level is over or a tick is skipped (`$5158`'s flags), then it waits for all four pairs to clear. In master10 it's taken and its bolts fly; the run ends before its rounds do.
- `EnemyAttack` kind `$A`'s shot (`$894E`, `enemy.c`): at `$10`, 8 and 0 left on its timer, `TaskShotUp` (`$95CC`) goes from 16 pixels above it straight up a pixel a frame, plus one more while bit 4 of y is set, and a player it touches dies; it ends past the top. master10 never reaches it (no kind `$A` shot in the run), so only the Musashi test checks it.
- Checked in `test_routines`: `test_bonus_paths` with path 6 (taken, not taken, ticks skipped) and `test_enemy_shot_up` (player above or beside, both facings). `parity_master10` passes the whole run (16669 settled frames).
- 2026-11-21: `mise run test` passes, 28 of 28, on the working tree over `3f6f52c`. Still to do: `session1` from a live play to `LevelIndex` 17.
- 2026-11-21 (live play, `stop-20261121-184907.log`, CSL): it stops at `$757A` on `LevelIndex` 17, `untranslated: LevelCellPair at $5D84`, the first cell pair, which is ticket 08's. `LevelIndex` turns 17 during the level's loads (`L 7577`), so `session1` is that log cut at `$7578`, the last frame before the stop: `session: 7579 frames, replayed twice the same, audio too, ends on level 17`.
- 2026-11-21: `mise run test` passes, 28 of 28, with the new `session1`.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 2 BC68`) / first dump (parity's start) | `2` / `0` |
| Level 0 `InGame` set / clear | `$4F4` / `$948` |
| `LevelIndex` 1 / set / clear | `$957` / `$9A2` / `$DCD` |
| `LevelIndex` 2 / set / clear | `$ECE` / `$1083` / `$1410` |
| `LevelIndex` 3 / set / clear | `$141F` / `$1462` / `$1B29` |
| `LevelIndex` 4 / set / clear | `$1B38` / `$1B7B` / `$20CC` |
| `LevelIndex` 5 / set / clear | `$20DA` / `$211D` / `$299E` |
| `LevelIndex` 6 / set / clear | `$29AD` / `$2A2A` / `$2E06` |
| `LevelIndex` 7 / set / clear | `$2E14` / `$2E73` / `$36CD` |
| `LevelIndex` 8 / set / clear | `$36DC` / `$371F` / `$3B96` |
| `LevelIndex` 9 / set / clear | `$3BA4` / `$3C15` / `$3EDA` |
| Boss stage (`InGame` `$FFFF`) / clear | `$3F6F` / `$4CB5` |
| `LevelIndex` 10 / set / clear | `$4E37` / `$5011` / `$54B8` |
| `LevelIndex` 11 / set / clear | `$54C7` / `$550A` / `$5BDE` |
| `LevelIndex` 12 / set / clear | `$5BED` / `$5C65` / `$61A6` |
| `LevelIndex` 13 / set / clear | `$61B4` / `$61F7` / `$6752` |
| `LevelIndex` 14 (after picture 3) / set / clear | `$6892` / `$6A35` / `$6F39` |
| `LevelIndex` 15 / set / clear | `$6F48` / `$6FE5` / `$7309` |
| `LevelIndex` 16 / set | `$7318` / `$735B` |
| Last frame | `$763E` (30271 frames) |
| Settled frames / tier 2 dumps / loads | 16669 / 574 / 71 |
