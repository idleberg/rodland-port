# 05: Two players (`master17`)

Status: done

Spec: [Two-player play](../spec.md).

**What to build:** a two-player master run from boot with no floppy overlay. Both players join from the menu and play several levels. Each kills the other at least once with a smashed enemy, the only way (03): on a normal level, smash a fresh enemy once while the other player stands 29 to 55 px behind you on the same floor. Add a "kills between players" anchor for each. One player goes to game over while the other plays on; the run records whether the first can rejoin. Then both go to game over and enter names at once. Parity passes the whole run, and a live two-player game gets from boot to the high-score table with no stop.

- The user records it with `mise run record master17` and notes the last vsync once the high-score table shows. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, each kill between players, each game over, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master17` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012, 0016), checked against every other run.
- Put what the run shows about rejoining and the two name entries into `re/notes.md`, and any new terms into `GLOSSARY.md`.
- Keep a live two-player session as a fixture, `session1` extended or a new `session2`, with a replay ctest.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 03 (How one player kills the other), 04 (Player 2 alone).

- [x] `master17` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master17` ctest are in, and parity passes the whole run.
- [x] Whether a player out can rejoin, and how the two name entries run, are in `re/notes.md`.
- [x] The user plays a live two-player game from boot to the high-score table with no stop, and its session replays under its ctest.
- [x] `mise run test` passes, every parity ctest included.

## Comments

2026-11-22: `emu/master17.fs-uae-args` puts the 8BitDo on port 1 for player 1 and nothing on port 0 (joystick mode, no autoswitch), so player 2 plays on the Amiga's port-0 keys (cursor keys, a qualifier as fire) and the run checks that path too.

2026-11-22: the cracktro wouldn't skip in the first try. Decrunched (the decruncher from before `01b6d0c`), it leaves only on `btst #6,$BFE001` at `$6B704`: port 0's fire / left mouse button, which with no device on port 0 nothing presses (pad on port 1, Shift and the mouse all tried). The args file now maps host F2 to `action_joy_0_fire_button`.

2026-11-22: recorded `master17`, last vsync 18466. The user saw that player 2, out of lives, could not rejoin while player 1 played on. The capture should show why (`TaskPlayerWait` re-reads fire each tick once `PlayerGame` returns, so `JoinBlocked` is the suspect).
  From the code: `PlayGame` sets `JoinBlocked` (`$3524`) after the first level's `LevelPictures` and nothing clears it until `GameFlowMain`'s next attract. So a player can join (or rejoin, with 3 fresh lives) only during the game's first level; after that, a player who's out stays out. To check against the capture.
- 2026-11-23: captured: 17433 frames (last `$4418`), 9408 settled, 38 loads, 321 tier 2 dumps. `joy0` is set on 7369 frames, `joy1` on 6297, and 574 frames carry keys. The game starts at `S 2 BC68`; parity starts at 0 (no `--from`). Fixture log `tests/fixtures/master17.log` and the `parity_master17` ctest added. Parity passed the whole run on its first go, with no change to the port: no routine was translated and no gap closed.
- The capture confirms the rejoin rule: `JoinBlocked` is `$FF` from `$A50` (`LevelIndex` 0 → 1) to `$4344` (attract). Player 2 went out at `$3B7C` and pressed fire 17 times (`$3BD1`..`$3E2B`) while player 1 played on; `P2`'s byte 0 stayed 0.
- The pause cheat (`$1888(a6)`) was on from `$9FB` to `$39A1` (P, Help ×5, P on frames `$9AF`..`$9FB`), so lives didn't run out then: player 1 lived through dying on its last life at `$14B5`. Both kills between players and every game over fall where the anchors say regardless.

### Anchors

Levels are `LevelIndex` (0-based).

| What | Frame |
|---|---|
| Game start (`S 2 BC68`) / parity's start | `2` / `0` |
| Player 2 in (fire on the menu) / `PlayGame` (`AbortOnFire`) / player 1 in | `$140` / `$1D0` / `$1E3` |
| `LevelIndex` 0 `InGame` set / `LevelOver` / clear | `$463` / `$A23` / `$A41` |
| `LevelIndex` 1 / set / `LevelOver` / clear (`JoinBlocked` set at `$A50`) | `$A50` / `$A9B` / `$10E1` / `$10FF` |
| **Kill between players: player 1's smash kills player 2** (`P2` `P_DYING`; 2 frames after player 1's smash, player 2 54 px behind on its row) | `$D75` |
| `LevelIndex` 2 / set / `LevelOver` / clear | `$116A` / `$1320` / `$1B62` / `$1B80` |
| **Kill between players: player 2's smash kills player 1** (`P1` `P_DYING`; 2 frames after player 2's smash, 34 px behind) | `$14B5` |
| `LevelIndex` 3 / set / `LevelOver` / clear | `$1B8F` / `$1BD2` / `$21F6` / `$2214` |
| `LevelIndex` 4 / set / `LevelOver` / clear | `$2223` / `$2266` / `$2A50` / `$2A6E` |
| `LevelIndex` 5 / set / `LevelOver` / clear | `$2A80` / `$2AC3` / `$3411` / `$342F` |
| EXTRA bonus (player 1's five letters) / player 1's life | `$343D`..`$37C4` / `$37B6` |
| `LevelIndex` 6 / set | `$37C4` / `$392A` |
| Player 2's last death / **player 2 out** (player 1 plays on) | `$3B48` / `$3B7C` |
| Player 1's last deaths / **player 1 out** / `InGame` clear / `AbortOnFire` clear | `$3D5E`, `$3EEE` / `$3F5B` / `$3F79` / `$3F7B` |
| Ranks set (P1 8, P2 6: table ranks 9 and 7) / both name entries spawned (`EntryRunning` 2) | `$4052` / `$4054` |
| Table revealed (`TableShown`) / player 2's entry done / player 1's entry done | `$413C` / `$41EB` / `$4317` |
| `DiskIo` sector `$6DF`, count 1 (`HiScoreSave`) | `$4316` |
| `JoinBlocked` clear (attract) | `$4344` |
| Last frame | `$4418` (17433 frames) |
| Settled frames / tier 2 dumps / loads | 9408 / 321 / 38 |

Other deaths (enemies): `$786` P1, `$EAF` P1, `$206C` P2, `$24A1` P1, `$251F` P2, `$27CA` P1, `$315D` P1.

2026-11-23: the user played a live two-player game in `rodland` from boot to the high-score table with no stop (player 1 on the gamepad, player 2 on the arrow keys). Kept as `tests/fixtures/session2.log` (13066 frames, `joy0` on 3168, `joy1` on 3289), with a `session2` ctest: it replays twice the same, audio too. `mise run test`: 36 of 36.
