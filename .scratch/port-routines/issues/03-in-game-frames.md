# Parity gets into the game

Status: done
Blocked by: 02

Spec: [Port routines until parity covers master1](../spec.md). Concerns [ticket 11 of port-loop-and-harness](../../port-loop-and-harness/issues/11-main-loop-wait-settled.md).

## What to build

Run the loop past `$46E`: players (`PlayersInit`, `TaskPlayer`), `TaskHud` and its `HudDraw*` routines, objects and level logic, until parity compares at least the first 100 in-game settled frames clean.

Settle the open question from ticket 11 first. `TaskHud` yields at a different site on every pass and never waits, so `MainLoop` in `src/frame.c` may never see two passes yield at the same sites, and may return `STEP_CAPPED`. Which HUD draw ran last is also set by CPU time in the original, and it shows in tier 1 (`$18BC`..`$18C4(a6)`, the `$350E(a6)` text buffer). If parity reports differences there:

- check the step end rule against the settled frames' interrupted PCs in `trace.txt` (which HUD step the original stopped at),
- and decide between changing the rule and masking those bytes. Record the decision in an ADR (see `docs/agents/domain.md`).

## Acceptance

- [x] Parity compares at least the first 100 settled frames from `$46E` on without a difference. 119 (`$46E`..`$529`; the 100th is `$50B`).
- [x] The `TaskHud` step question is answered under `## Answer`, with an ADR if the rule or the mask changed.
- [x] Every translated routine has a Musashi differential test, and `mise run test` passes.
- [x] `## Comments` lists each routine in order, with the parity stop after it.

## Answer

Neither the step rule nor the mask changes. With `TaskHud` alive, every in-game step runs all 64 passes and returns `STEP_CAPPED` (the "didn't settle in 64 passes" lines), so which HUD draw ran last is the port's, not the original's (not measured frame by frame). Everything a draw leaves behind is in `$18BC`..`$18C7(a6)` and the `$350E` buffer, which ADR 0008 already masks. Parity reported no difference there through `$529`, so the interrupted PCs in `trace.txt` didn't need checking against the rule and no new ADR was needed. The cap costs time, not correctness: the HUD draws are idempotent, and every other main task waits.

## Comments

- `FlowersAnimate` ($BF24, from `TaskRender` in game) and `TileDraw`'s queue flag (`d7`, `$BFD0` is `BlitQueuePut`): parity now stops at frame $46E, `untranslated: PlayerLife at $B2D4`.
- The oracle (original under the frame model) needed a check first. It only compares chip dumps, so its tier 1 was diffed against master1's at every settled frame from `$46E` to `$50B` (scratch script, parity's static masks). The only differences were `KeyMatrix`/`LastKeyCode` at `$4E6` and `$50B`: master1's dump at frame N is taken at VblHandler N's entry, after the keyboard interrupt, but the port and the oracle applied N's keys after comparing N. Master1 has no keys before `$4E0`, so nothing showed until now. Fixed in both: `CoreStep` applies the next frame's keys after its main loop, and `VblFrame` applies them again, which changes nothing. Test: `test_key_in_before_frame_compare` in `test_frame.c`.
- `PlayerLife` from `$B2D4`, `DemoStreamStart` (non-demo), and the player object `TaskPlayerObject` ($A7E8, `src/player.c`): `PlayerAppear` ($AA24), `PlayerControl` ($A8D4), `PlayerTerrain` ($ACB0), `PlayerMove` ($ADD0) with `PlayerClimbUp` ($AE9E) and `PlayerStand` ($AE54), `PlayerStep` ($A878), `PlayerLifts` ($9BC8), `PlayerFlowers` ($993E) with `FlowerPick` ($9952), `ScorePopup` ($A64E) and `TaskScorePopup` ($A67C), `PlayerLadderBuild` ($AC20) and `TaskLadder` ($A6F4). `TileDraw`'s blank tile ($BFB8). `PlaySfx` ($DC38) with effects 2 ($E24A) and 4 ($E32C), `SfxWaitFrame`, `SfxEnd`. Object helpers `ObjectSpawnChild` ($53D2), `ObjectSteps` ($549E), `ObjectStepUntil` ($54B0), `ObjectAnimStop` ($5606), `CellsNear` ($8C3E): parity now stops at frame $46E, `untranslated: TaskEnemy at $82F8`.
- `TaskEnemy` past `InGame` (`src/enemy.c`): `PlayerPick` ($B3D8), `PlayerOther` ($B3EE), the timers ($8B9C, whose `divu.w` overflows on most randoms and leaves `d0` alone, and $8BB4), `EnemyAppear` ($A798), `EnemyThink` ($8398) state 0 `EnemyWalk` ($83EE) with `EnemyLook`, `EnemyHit`, `EnemyLifts`, `EnemyFall` ($8BD2), `EnemyWaitDone` ($8FAE), `EnemyCharge` ($9192), `EnemyTurn` ($9236) with the cell trails at `$15DE(a6)`, `EnemyChooseDir` ($9292) and `EnemyTry` ($9324): parity now stops at frame $46E, `untranslated: SpriteDraw extra word at $C334`.
- `SpriteDraw`'s extra word: parity now stops at frame $4B5 (tier 2): one pixel in each display buffer, the same 2 bytes the oracle gets wrong. The blitter model kept the shifter's previous A/B words from one blit to the next. FS-UAE's blitter starts each blit with them cleared, so a shifted sprite after a restore blit took a background bit into its mask. Fixed in `blit.c`, with `test_shift_starts_clear` in `test_blit.c`. The oracle is now clean at every chip dump through `$520`. Parity now stops at frame $4D4: an ended sound effect task's stack in its freed block.
- Ticket 05, done here with its first option ([ADR 0011](../../../docs/adr/0011-mask-ended-tasks-stacks.md)): `TaskExitHook`, and ended tasks' stacks go into the residue mask in the runner and the Musashi harness. The `TaskCodeSum` and `TaskLoading` tests no longer copy stack bytes. Parity now stops at frame $52A, `untranslated: PlayerStep flash over at $A8C2`, coverage 226/1706 frames compared (119 from `$46E`).
- Tests: `test_game_flow` (`tests/test_routines.c`) now runs player 1's `TaskPlayer` too (joined on fire) and carries on 100 frames past `InGame` on both CPUs: flowers animating, the enemies appearing and walking, the player blinking in, building a ladder, climbing it and picking a flower put in its way (score popup, both sound effects). Checked by breaking 10 spots on purpose (enemy trail, `divu` overflow, extra-word modulo, both effects' registers, the popup's points, the blink phase, the restore queue, the flower frame, the appear pixel); each one fails it. Branches that don't run before `$52A` stop as untranslated: walking sideways, the rod, falling, lifts, dying, other enemy states.
- `Park` now prints the stop reason before "stopped task resumed".
- Review cleanup, no change in behaviour:
  - The player record's fields are named once in `ram.h` (`P_*`, from hud.c and player.c) and used in flow.c, frame.c and enemy.c.
  - Also in `ram.h`: `OBJ_RECORD`, `OBJ_ON_LIFT`, `Lifts` and `ObjectsHidden`.
  - `ObjX`/`ObjY`/`ObjFlags` are shared in core.h, along with the three `CellsNear` entries (`LadderNear` $8C26, `FloorNear` $8C2E, `FloorLadderNear` $8C36).
  - `MapBit` stops with its `btst`'s address.
  - The checks that only ever find nothing are `void` (`EnemyHits`, `EnemyWaitTick`, `EnemyChargeTick`).
  - `EnemyGoLeft`/`Right` are now one function, `EnemyGoAlong`. Its "floor ends that way" refusal never runs before `$52A`, so neither parity nor the flow test checked it; a mutant swapping the neighbour survived both. `test_enemy_go_along` now runs `$93D4`/`$9398` against it for both directions, the screen edges and every mix of floor under and beside it, and catches that mutant along with five others.
