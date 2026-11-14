# 03: Parity covers clearing level 0 (`master2`)

Status: ready-for-agent

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** a one-player master run that clears level 0, goes through the transition, reaches level 1's `InGame` and plays it for about 10 s. Parity passes the whole run, so the level clear and level 1's setup (its record, map pack, map and enemies) match the original.

- The user records it with `mise run record master2` and notes the last vsync. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (`InGame` for level 0 and level 1, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_master2` ctest next to `parity_master1` that skips when the capture isn't present.
- Run the port-routines loop until parity passes. That includes `LevelPlay`'s setup branches that only other levels take, and any other branch the run reaches. Each translated routine gets a Musashi differential test.
- Log one line per translated routine under `## Comments`. This ticket can span several sessions.

**Blocked by:** 01 (Start every master run without a floppy overlay).

- [x] `master2` is recorded and captured without an overlay, and its anchors are recorded here.
- [x] Its fixture log is in (`tests/fixtures/master2.log`, the capture's `input.log`).
- [x] Its `parity_master2` ctest is in.
- [x] `parity_master2` passes the whole run.
- [x] `mise run test` passes, every parity ctest included.

## Comments

### Anchors

Measured from `work/ref/master2` (`mise run capture work/rec/master2.rec master2 5132`):

| What | Frame |
|---|---|
| Frame 0 | settled, `TaskHud` at `$AEDE` (after `HudDrawLives`, a stale sp: `TaskHudResume` now takes every post-draw return); parity starts from 0 |
| Level 0 `InGame` set | `$4FA` (`S 4E2 48BA`; level 1 `S C8B 48BA`) |
| Level 0 clear: `InGame` clear / `LevelIndex` 1 | `$C78` / `$C87` |
| Level 1 `InGame` set | `$CD2` |
| Last frame | `$102B` (4140 frames) |
| Settled frames / tier 2 dumps | 1955 / 69 |

### Session 1 (2026-11-14)

- `TaskHudResume` takes the return after each draw (`$AED6`, `$AEDE`, `$AEEE`, `$AEF6`, `$AEFE`), not only `$AEE6`: master2's frame 0 caught it at `$AEDE`.
- ADR 0012: `TaskHud` synced to the trace's site (`hud_site`, `HudTargetHook`, `YieldHud`), in the port and the oracle. Frame 1 and `$262` were HUD timing, not translation (the oracle failed `$262` too). master1 and demo1 still pass in full; the oracle matches every master1 dump and master2's to `$4DE`.
- Where it stops: `$4E3`, tier 2, 16 bytes, the oracle the same. Blocks the port allocates at `$4E0` (`$190` records at `$3FF88`, `$6DB68`, `$6DCF8`; `$118` task blocks at `$58250`, `$6E018`) hold `EnemyEpoch` at `+8`; the original's still hold `ObjectEpoch` at `$4E3` and `EnemyEpoch` by `$516`. The level setup's spawns run early in the port: CPU time, likely another sync point (ADR 0009) after `$48F4`. Next session starts there.
- `tests/fixtures/master2.log` is the capture's `input.log`. The `parity_master2` ctest goes in once it passes, so `mise run test` stays green.

### Session 2 (2026-11-14)

- `$4E3`: the trace at `$4E2` has the main list in `LadderDraw` (`$60EE`), so the original spawns the level's enemies in frame `$4E2` and they haven't run `ObjectWatch(EnemyEpoch)` by the `$4E3` dump. The sync point moves from `$48F4` to `$48BA` (`LevelSetup`, `bsr LevelCellPairs`, after the ladders, before the spawns). The breakpoint count stays the same. With the logs' `48F4` swapped for `48BA` by hand, master1 and demo1 still pass in full, and the oracle matches master2's dumps through `$546`. Every fixture log needs a re-capture so its `S` lines are FS-UAE's own.
- `$54F`, `$67B`, `$86C`, `$BBE`, `$DE7`, `$E06`: HUD timing. The trace at `$54E` (`$AFFE`), `$67A` (`$AF88`) and others is between a two-player draw's halves, where player 1's `IntsOn` lets the VBL in. These were unsettled frames with no HUD target, so the port's next step got the rounds wrong, and a score that changed in that VBL was drawn a step early or late. `trace_hud_site` now gives that pc as a split site (`hud_split`). `TaskHud` stops there (`HudSplit`) only when it's the step's target, and the oracle injects a `bsr Yield` at the same pc. After one split the next step takes 6 yields at least. After two in a row it may end on its first pass. A settled frame in `Yield` right after a split (`$DE7`) targets the yield after that draw. Other draw pcs map to the yield before the draw. ADR 0012 has the rule and the cases it was fitted to.
- `TaskSfxRod` (`$DCD4`, effect 0, the rod): `test_sfx`.
- `SpriteDraw` top clip (`$C302`): `test_sprite_draw`.
- `TaskSfxSmash` (`$DF08`, effect 1, an enemy smashed but not out): `test_sfx`.
- `PlayerLadderBuild` down (`$AC8A`) and `TaskLadderDown` (`$A6EE`, `TaskLadder` with the down animation): `test_player_ladder_build`.
- `TaskSfxFall` (`$E2E6`, effect 3, a fall): `test_sfx`.
- `FlowerPick`'s last flower (`$99C6`), `TaskFlowersAll` (`$99DC`), its two messages (`$9A54`, `$9A5C`), `ObjectSpawnPrio` (`$5376`) and `ObjectStep` frozen (`$54B6`): `test_task_flowers_all`.
- `EnemyLook` frozen and back (`$8D28`, `$8D5A`): `test_enemy_look`.
- Music commands `$11594`..`$115B8` (voice words `+$98`..`+$A4`): `test_music_song3`.
- `TaskBonusExtra` (`$A4AC`, the EXTRA letter an enemy leaves while the hurry is paused): `test_bonus_extra`.
- `TaskSfxLastSmash` (`$E46A`, effect 5), `TaskSfxBonusOut` (`$E50C`, effect 6), `TaskSfxBonusTaken` (`$E5CE`, effect `$A`): `test_sfx`.
- `EnemyLevelWith` kind `$14` (`$944C`, away from its player): `test_enemy_think`.
- Level 0 clears in parity at `$C78`.
- `PlayGame` between levels (`$46B0`) and `TaskImageSum` (`$52C2`, a tamper check: the image's word sum into its own back link): `test_task_image_sum`. Every tenth level (`$46D2`) stays untranslated.
- Level 1 takes `LevelPlay`'s no-fade path (`$490A`), so the old capture logged no `S` lines after `$C86`. `$48BA` is passed on every level, so the scratch log gets `S C8B 48BA` (the trace has `$60AC`, in `LevelLadders`, at `$C8B`). The re-capture will log it.
- `LevelSlideIn` (`$C04A`) and `TaskSlideIn` (`$C116`, the next level slid in from the right, 256 pixels over 69 frames): `test_task_slide_in`. `$C050` (levels from 2) stays untranslated.
- With the scratch log (`48F4` swapped for `48BA`, plus `S C8B 48BA`), parity passes all of master2: 1955 of 4140 frames compared, every settled one. master1 and demo1 pass in full with their logs swapped the same way. The oracle matches all 69 of master2's dumps and all of master1's. Next: re-capture all three runs for their `$48BA` lines, refresh the fixture logs, add `parity_master2`.
- Re-captured all three runs. master1's and master2's `S` lines are what the scratch logs had (`S 4E2 48BA`, `S C8B 48BA`); demo1's `$48BA` is at `$BF4`, not `$BF5`. The fixture logs are the captures' `input.log`. `mise run test` passes, all three parity ctests included.
