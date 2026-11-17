# 02: Parity covers level 3 (`master6`)

Status: done

Spec: [Close the untranslated stops](../spec.md).

**What to build:** a master run that plays from boot through levels 0..2, then through level 3 and into the start of level 4. Parity passes the whole run, and live play gets through level 3 with no stop.

- The two known stops are both on `LevelIndex` 3: `LevelPlay scrolled in` (`$C050`, frame `$16A6` of `stop-20261116-123909.log`) and `btst past a word` (`$8C6A`, frame `$1B1D` of `stop-20261116-132454.log`). Both logs are in the rodland prefs dir, and `parity --session` reproduces them headless. Look at them first to see what the run has to do to hit them.
- 01's survey puts more stops on level 3: its path-1 and path-3 enemies leave bonuses the port doesn't have yet (`TaskBonus1` `$9E9C`, with sound effect 7, and `TaskBonus3` `$A31E`), so smash one of each to death before every flower is picked. If it's easy, also catch an enemy and pick the last flower while holding it (`EnemyAppear held`, `$A7B8`), and put a ladder where one already stands (`TaskLadder taken`, `$A794`).
- The user records it with `mise run record master6` and notes the last vsync once level 4 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0, as demo1 and master5 do.
- Commit the fixture log, refreshed from the capture. Add a `parity_master6` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- The user then plays live through level 3. Cut the session log a little after level 4 starts and make it `session1`, as ticket 08 of playable-level-1 did for level 2.
- Log one line per translated routine under `## Comments`.

**Blocked by:** None (can start immediately).

- [x] `master6` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master6` ctest are in.
- [x] `parity_master6` passes the whole run, with both known stops translated.
- [x] `TaskBonus1` (`$9E9C`, with sound effect 7) and `TaskBonus3` (`$A31E`) are translated.
- [x] Both 2026-11-16 stop logs replay through `parity --session` with no stop.
- [x] `session1` reaches level 4, and its replay ctest passes.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-16: Both stop logs reproduce headless (`$16A6` scrolled in, `$1B1D` `btst`).
- `TaskScrollIn` (`$C06E`, from `LevelPlay`'s `$C050` for `LevelIndex` >= 2): the new level scrolls down in from the top, `$35` steps of 4 rows, 4 of 2, 4 of 1, each through `ScrollDownFrom`, then `PlayAreaRestore`. `LevelSlideIn` now takes the task. Checked in `test_task_scroll_in`. `stop-20261116-123909.log` now replays to its end on level 3 with no stop.
- `TaskSfxBounce` (`$E762`, sound effect 7): the rod's sample, 8 frames, volume `n<<3`, period `$F0+2n`. Checked in `test_sfx`.
- `TaskBonusBall` (`$9E9C`, path 1, was `TaskBonus1`): thrown up away from the player at 1 px a frame, gravity `$6000` to at most 8, bounces (sound 7) when falling at 7 or more onto a floor, ends like a beam. `TaskBonusSpread` (`$A31E`, path 3, was `TaskBonus3`) and `TaskBonusHalf` (`$A396`): sound 8, two halves ($30 by $18) shooting out either way at 1/4 px, 1/16 faster a frame, the parent waiting until both leave the screen. Both checked in `test_bonus_paths` (taken and not, sounds on).
- `btst past a word` at `$8C6A` (still open): the `$1B1D` stop is `EnemyChooseDir` (`$9292`) probing `FloorNear(±$10, $10)` for a kind 3 or `$B` enemy at a cell centre by the screen edge, so `btst d0,d2` reads bit 31/30 (left edge) or 16 (right edge) of `d2`. `CellsNear` writes only `d2.w`, and nothing on the enemy's path sets the high word. `Yield` (`$5122`) only swaps stacks, so the high word is whatever the task that ran before left in `d2`. It can't be read off statically; next step is to watch `d2` at `$8C6A` with the oracle on master6's capture and pick the rule from that.
- 2026-11-16: Recorded `master6` (last vsync 11854; `mise run record` reports "task failed" only because FS-UAE exits non-zero on quit). Captured with `mise run capture work/rec/master6.rec master6 11854`: 10879 frames, 5794 settled, 33 loads, 198 tier 2 dumps. The game starts at frame 0 (`S 2 BC68`, no `--from` needed so far).

### Anchors

| What | Frame |
|---|---|
| Player joins (fire) | `$20E` |
| Level 0 `InGame` set | `$62B` |
| Level 0 hurry-up (`$1884` set) | `$11CD` |
| Level 0 clear: `InGame` clear / `LevelIndex` 1 | `$1376` / `$1384` |
| Level 1 `InGame` set / clear | `$13CF` / `$19AA` |
| `LevelIndex` 2 / level 2 `InGame` set / clear | `$1AAC` / `$1C61` / `$250B` |
| `LevelIndex` 3 / level 3 `InGame` set / clear | `$251A` / `$255D` / `$28A6` |
| `LevelIndex` 4 / level 4 `InGame` set | `$28B5` / `$28F8` |
| Last frame | `$2A7E` (10879 frames) |
| Settled frames / tier 2 dumps | 5794 / 198 |

- First parity run: fails at `$2F6`, `PrintCol` 3, the reference 2, on picture 1's second page. No input then. The oracle (`work/ref/master6` to `$320`) matches every chip dump, and parity against the oracle's own reference passes to `$320`, so it's CPU time, not translation. After the page's `ScreenClear` sync (`S 2EF BBE4`) the original was still in `ColorScaleBy` (`$BCA8`) at `$2F2`, so its first glyph came at `$2F3`, a frame after the port's, and the lag holds through the page. master1 and master4 took a frame less there, which the port matches. Candidate fix: a sync point at `$D516` in `PictureShow` (after the page's `PaletteSet`, before `CopperWrite`), like `$CF78` in the EXTRA bonus. It's hit on every story page, so every run needs re-capturing (13 points plus capture's 4, 5 during a load: 18 of 20 slots).
- Sync point `$D516` (`PictureShow`, after a page's `PaletteSet`, before `CopperWrite`) added to `SyncPoints` and the port. 14 points plus capture's 4 (5 during a load): 19 of 20 slots. Every run re-captured with it: master1 2621, master2 5132, master3 9536, master4 9321, master5 7483, demo1 8231, master6 11854. Each new `input.log` is its old fixture plus 3 to 8 `S … D516` lines and nothing else. The first try at master1 stalled ("no debugger prompt") and master2 took a host input event; both retries were clean. 7350 is the wrong vsync for master5 (6409 frames); 7483 gives the fixture's 6542. Old references are kept as `work/ref/<run>-pre-d516`.
- `btst past a word` (`$8C6A`/`$8C6E` and the player's `$AC44`): an oracle probe on master6 hit it twice (`$1FA4` on level 2, `$2A32` on level 4), both bit 31, `d2` `$FFFFFFFF`. Over the run, the last code to change `d2`'s upper half before `CellsNear` was always one of `$C316` (`SpriteDraw`, `moveq #-1`), `$C00E` (`TileBlit`, -1), `$C3D6` (`BlitQueueRun`, -1), `$5512` (`ObjectDraw`'s window, 0, before `SpriteDraw`), `$BF38` (`FlowersAnimate`, 0), `$DC42` (`PlaySfx`, 0) or `$ACD0` (`PlayerTerrain`, 0). The port keeps `LeftD2Hi`, set at each of those, and `MapBit` reads bits 16..31 from it. The `Untranslated` is gone. Another writer reached first in a later run would show up as a parity difference.
- `$2A12`: HUD timing, and the oracle drifted the same way. After a split (`$2A11`, `$AF88`), the step's `HudPastHook` site (`$AEE6`) was reached on the first pass with the HUD matching, but `TaskHud` ran on while the list settled, and a lap later it redrew a score that changed in `$2A12`. Now it's held there (`HudHold`) while the HUD matches. ADR 0012 amended, oracle the same.
- `parity_master6` passes all 10879 frames (5794 settled compared). Both stop logs replay through `parity --session` with no stop. `mise run test`: 22/22 pass.
- Still to do: the user plays live through level 3, and `session1` is cut a little after level 4 starts.
- 2026-11-17: The user played live from boot. It stopped on level 4 at `$1B699` (`stop-20261117-081001.log`): `sound effect at $E7A0`, effect `$D`, the rod hitting a lift. Translated as `TaskSfxLiftShot` (the blast's sample at `$2360C`, `$EAC` words, volume `$40`, period `$7D`, 12 frames), checked in `test_sfx`. Parity hasn't seen it yet; master7 (ticket 03) reaches it. The log then replays to its end. `LevelIndex` turns 4 at `$1B168`, and `tests/fixtures/session1.log` is that log cut at `$1B3C0`, about 12 s into level 4: `session: 1B3C0 frames, replayed twice the same, ends on level 4` (41 s). `mise run test`: 22/22 pass.
