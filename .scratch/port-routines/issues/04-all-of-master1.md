# Parity passes all of master1

Status: done
Blocked by: 03

Spec: [Port routines until parity covers master1](../spec.md).

## What to build

Run the loop to the end of master1 (frame `$6A9`). Parity then exits 0 on the whole run. At that point the `parity_master1` test can become a gate: it should require exit 0, not just a coverage line.

## Acceptance

- [x] `build/parity tests/fixtures/master1.log work/ref/master1` exits 0, and its coverage line shows 454/1706 frames compared.
- [x] All 32 tier 2 dumps are compared. All that parity can compare: 30. `chip_0` is the run's start state, and `$4E2`'s dump falls on an unsettled frame (`trace.txt`), which parity never compares. The other 30 are all settled and clean, through `$6A5`.
- [x] `parity_master1` in `CMakeLists.txt` fails on any parity difference (still skipped when `work/ref/master1` is missing).
- [x] Every translated routine has a Musashi differential test, and `mise run test` passes.
- [x] `## Comments` lists each routine in order, with the parity stop after it.

## Comments

- `PlayerStep` once the blinking is over ($A8C2): it sets `P_HIT`, so enemies can touch the player. Parity now stops at frame $52B, `untranslated: TaskLadder gone at $A76A`.
- `TaskLadder` after the next ladder ($A76A, with $50EC): its cells cleared, then in game it crumbles until its animation's end byte expires it. `$351E(a6)` there is `InGame`. Parity now stops at frame $52B, `untranslated: EnemyHits touch at $8F0A`.
- `EnemyTouch` ($8EBC, with `PlayerTouching` $8EF0): the player dies, and the enemy goes to state 6. `EnemyHits` now returns whether a check took the frame, as `EnemyWalk`'s `bne`s use it. Parity now stops at frame $52F, `untranslated: ObjectAnimStep end at $55E4`.
- `ObjectAnimStep`'s end bytes ($55E4): $FE stops, anything else also expires the object ($50E6). Parity now stops at frame $56A (266 compared), `untranslated: EnemyWaitTick out at $8FBC`.
- `EnemyWaitTick` once out ($8FBC): each kind's look for a player ($90DE, $9104, $9136, $9160, kinds 2 and 8), into state 7. Also `EnemyChargeTick`'s speed-up and kind $D's shot ($9192, $91FE), into state 8. Parity now stops at frame $570, `untranslated: EnemyGoLadder at $9384`.
- `EnemyGoLadder` ($934C up, $9372 down): parity now stops at frame $571, `untranslated: EnemyThink state at $83A4`.
- `EnemyClimb`, states 1 and 2 ($84C8, $8542, off the end $94E4), and `EnemyTargetY`'s kinds 3 and $A ($94FA): parity now stops at frame $590 (292), `untranslated: PlayerControl dying at $A946`.
- The death and the rest of `EnemyTurn`: `PlayerDie` ($A946) with `PlayerFlyStep` ($A998), `TaskPlayerObject`'s end ($A83C), `PlayerLife`'s end ($B31C) and `PlayerGame`'s lives loop ($B28E). Then `EnemyLevelWith` ($940A) and `EnemyChooseDir`'s kinds and its turn back ($9292, $933A). When `EnemyLevelWith` turns an enemy, `$928C` stores the direction through a0, which `FloorNear` left at `FloorMap`, so the original overwrites row 0's high byte. The port does the same. Parity now stops at frame $591, `untranslated: EnemyThink state at $83A4` (6).
- `EnemyGloat`, state 6 ($875A): parity now stops at frame $603 (359), `untranslated: btst past a word at $AD02`.
- `PlayerTerrain` in full ($ACB0): sideways at a ladder top, falls, walls. The dead player's object runs it once more off the screen, column 16 or -1. d2's upper half is clear there, so those bits read 0. The floor bit at $AD36 comes from d3, whose upper half is whatever the last task to yield left there: `Yield` saves no registers. The port stops only if the wall checks would change the move, which they don't in master1. Parity now stops at frame $61A (376), `untranslated: music command at $1153C`.
- `MusicCmdLoopEnd` ($1153C): parity exits 0, `coverage: 454/1706 frames compared`.
- `parity_master1` is a gate now: the exit status, with the "can't open" skip.
- Tests (`tests/test_routines.c`):
  - `test_game_flow` carries on past its 100 frames. Player 1 stands still until an enemy touches it. It sees enemy states 0, 1, 2 and 6, one death with the fall off the screen, the ladder crumbling and the next life's start.
  - `test_enemy_think` sweeps `EnemyThink` against $8398 in master1's level at `$524`. It covers each kind, states 0/1/2/6, the timers out or not, player 1 in seven places, and kind $D's shot. Level 0's floors are all full width, so it cuts row 7 to make two floor ends for kinds 3 and $B. Kind 8's flap while falling ($8478) was translated for this sweep.
  - `test_player_terrain` sweeps `PlayerTerrain` against $ACB0 for each direction byte along five rows.
  - `test_music_loop_end` plays a made-up song with nested loops and an unmatched end.
  - Temporary coverage prints confirmed each new branch runs in one of these tests.
- Left as stops because nothing runs them: `EnemyLevelWith` kind $14 (the frozen look; freezes stop first), `PlayerLife` out of a game ($B33A). The other music commands' setters stay untranslated, since master1's songs don't use them.
