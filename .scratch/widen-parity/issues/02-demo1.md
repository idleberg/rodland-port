# 02: Parity covers the attract demos (`demo1`)

Status: done

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** a master run with no input. The attract mode runs through both demos and returns to the title screen. The port plays the demos from the main image's streams like the original, and parity passes the whole run.

- The user records it with `mise run record demo1`, touching nothing, and notes the last vsync once the title screen is back after the second demo. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (first demo `InGame`, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_demo1` ctest next to `parity_master1` that skips when the capture isn't present.
- Run the port-routines loop until parity passes: demo playback (`DemoStreamStart` `$B34E`, `PlayerReadInput` playback `$B3A0`) and any other branch the run reaches. Each translated routine gets a Musashi differential test. The demo recorder (`$B3BC`) stays out of scope.
- Log one line per translated routine under `## Comments`, as port-routines did.

**Blocked by:** 01 (Start every master run without a floppy overlay).

- [x] `demo1` is recorded and captured without an overlay, and its anchors are recorded here.
- [x] Its fixture log and `parity_demo1` ctest are in, the log refreshed from the re-capture with the nine sync points.
- [x] `parity_demo1` passes the whole run.
- [x] `mise run test` passes, every parity ctest included (ticket 06's re-capture).

## Comments

### Anchors

Measured from `work/ref/demo1` (`mise run capture work/rec/demo1.rec demo1 8231`; the first capture failed its own determinism check and was redone):

| What | Frame |
|---|---|
| Frame 0 | mid-`FadeIn` (`ColorScale`, pc `$BC96`): parity and the oracle start from `$2`, the first settled frame (`--from 2`) |
| Demo 1 (`DemoIndex` 0, level 4): `DemoMode` set / `InGame` set / `DemoMode` clear | `$A57` / `$C0C` / `$EF3` |
| Demo 2 (`DemoIndex` 1, level 11): `DemoMode` set / `InGame` set / `DemoMode` clear | `$177C` / `$192A` / `$1C4A` |
| Title picture back (`S 1C4E BA5A`) | `$1C4E` |
| Last frame | `$1CA3` (7332 frames) |
| Settled frames / tier 2 dumps | 4146 / 122 |

### Sync points

The run needs three more (ADR 0009), nine in all: `$44EA` (`Attract`'s `clr.w SongRequest`: the song request lands inside a load's busy frames), `$CA74` (the high-score table, after its glyphs, before the reveal task) and `$BC46` (`FadeOut`'s `bsr WaitFrame` after each `PaletteRefresh`, as `$BC68` is for `FadeIn`). Hand-placed `S` lines checked them first, and the re-capture (2026-11-13) logged the same `S` lines at the same frames: parity passes all of demo1 (4146/7332 frames), the oracle matches every dump but the freed-stack byte ADR 0011 masks, and the old master1 capture still passes.

### Comments

- `--from <frame>` for `parity` and `oracle` (`input_seek`): demo1's frame 0 caught the main list mid-`FadeIn`.
- The oracle reads Kickstart ROM (`$F80000` on) as 0 and drops writes there: a lift's `ScorePopup` adds to a stale record pointer that lands in ROM.
- `HiScoreShow` ($C824) with `ScreenFill` ($BBCA), `HiScoreTable` ($CA68), the text ($CAE6, $CB50, `PrintNumber` $C73C, `PrintSpace` $C76A), `TaskHiScoreReveal` ($CA92, `ScrollDownFrom` $C0B4, `PlayAreaRestore` $C212) and the three walkers ($CD7E, $CDAC, $CDD6, `Walk` $CE02; the Space-key drop at $CE70 stops): parity stops at `RunDemo` ($453C).
- `RunDemo` ($4536), `PlayGame`'s `DemoLevels` ($45AC), `DemoStreamStart` ($B34E) and `PlayerReadInput` playback ($B3A0): parity stops at `LevelExtras` ($5D4C).
- Lifts (`TaskLift` $9C24, `LiftShot` $9CAC, `TaskLiftPieces` $9BAC), bobbers (`TaskBobber` $9CCE, its mount $9D52) and `ObjectOnLift` ($8C04/$9BC8) for players and enemies. `ScorePopup` drops an add whose record points into ROM.
- `PlayerMove` walking ($ADA4/$AD8E), falling ($ADDA) and down ($AE8E); `PlayerTerrain` on a lift ($AD68).
- The rod: `PlayerRod` ($AA50), `TaskRodTip` ($9B82), the hold loop, `TaskCarried` ($9B14), `PlayerSmash` ($AB54). Enemies: `EnemyHitHeld` ($8CA4), `EnemyHitSwung` ($8C72, `PlayerSwinging` $8DD2), `EnemyKnocked`, states 3 ($85BC), 4 ($8670), 5 ($8738), $A ($8616), `TaskCaughtGlow` ($8F6A), `PlayerHolding` ($8D90).
- `PlayerCellPairs` ($A902, with the original's leftover-d2 x) and `PlayerWarp` ($AA24).
- State 7, the attacks ($87A2): kind 3's throw ($953A), kind 7's reach ($978A, middle $9802), kind $E's reach ($9726); kinds 2, $A and $D shots and kind 8's swoop stop.
- `EnemyLiftChase` ($9468, `LiftBelow` $9492).
- The death ($870A, `TaskSmashPieces` $9BA6) and bonuses (`bonus.c`: `BonusOut` $A3E0, `BonusTaken` $A458, `PlayerNear` $8F2E, the beam $9DF0, the blast $9D72, the points $A5AC), `EnemyHitBeam` ($8D6C, `BeamOn` $8E1A); the other four bonuses stop.
- `TaskLevelEnd` in full ($9AEA), `PlayerLevelOver` ($A9EE), `LevelPlay`'s end ($4950), `MapPackFree` ($5FE0), `FrameFree`'s mirror ($B810), `PlayGame`'s loop and demo ending ($45D8..$4630), `PlayerLife` out of a game ($B33A).
- Yield saves no registers, and two stray writes follow one: `PlayerSmash`'s `sf $1(a4)` ($ABCC) and the beam's `sf (a3)` ($9E88). The port keeps `LeftA3`/`LeftA4` where the original leaves them (`SpriteDraw`, record loads, the player checks, `TaskPlayer`'s waits) and writes through those.
- Musashi differential tests: `test_hiscore_show` (full and cut short) and `test_demo` (both demos, all of the above, from demo1's `$A29`, loads instant; the enemies are ended at frame 1500 so the hurry-up never comes). The Musashi harness reads Kickstart ROM as 0, like the oracle.
- Per-routine Musashi tests for the leaf routines (review follow-up): `test_player_checks` (`PlayerTouching` $8EF0, `PlayerNear` $8F2E, `PlayerHolding` $8D90, with d7 and a4), `test_object_on_lift` ($8C04), `test_print_number` (`PrintNumber` $C73C, `PrintSpace` $C76A), `test_scroll_down_from` ($C0B4) and `ScreenFill` ($BBCA) in `test_screen_clear`. The tasks and the routines `static` to their files stay covered by `test_demo`'s per-frame compare.
- Sync point `$D542` became `$D4FC` (ticket 06); demo1 re-captured with it, fixture refreshed.
