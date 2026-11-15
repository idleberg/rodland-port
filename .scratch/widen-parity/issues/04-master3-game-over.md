# 04: Parity covers game over and the high-score entry (`master3`)

Status: ready-for-agent

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** a one-player master run that clears levels until the score passes 10,000 (the lowest entry in the ADF's table, sector `$6DF`), loses every remaining life, enters a high score at game over, and returns to the attract mode with the new score on the table. Parity passes the whole run, including the setup branches of each level it reaches (e.g. `LevelSlideIn` from level 2, `$C050`).

- The user records it with `mise run record master3`: one game, played until the score passes 10,000, then every remaining life lost, initials entered, and left alone until the attract mode shows the table. The user notes the last vsync once the new score is showing. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (`InGame` for each level, game over, the high-score entry, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_master3` ctest next to `parity_master1` that skips when the capture isn't present.
- `HiScoreSave` (`$C872`) writes sector `$6DF`. In the port the write stays a no-op, but its `DiskIo` call is paired with its logged load and checked like any other.
- Run the port-routines loop until parity passes, with a Musashi differential test for each translated routine. Log one line per translated routine under `## Comments`.

**Blocked by:** 01 (Start every master run without a floppy overlay).

- [x] `master3` is recorded and captured without an overlay, and its anchors are recorded here.
- [x] Its fixture log and `parity_master3` ctest are in.
- [x] `parity_master3` passes the whole run, the high-score save's `DiskIo` call included.
- [x] `mise run test` passes, every parity ctest included.

### Anchors

Measured from `work/ref/master3` (`mise run capture work/rec/master3.rec master3 9536`, re-captured with `$BBE4` and `$52E2`):

| What | Frame |
|---|---|
| Level 0 `InGame` set / clear | `$63D` / `$DD1` |
| `LevelIndex` 1 | `$DE0` |
| Level 1 `InGame` set | `$E2B` |
| Game over: `InGame` clear | `$13FF` |
| `GameOverScreen`'s fill (`S 140F BBE4`) | `$140F` |
| `GameOver`'s table (`S 14D7 BBE4`, `S 14DF CA74`), name entry until | `$14D7`..`$1A21` |
| `TaskImageSum` ends (`S 19AA 52E2`) | `$19AA` |
| `HiScoreSave` (`L 1AE2 2D 0 6DF 1`) | `$1AE2` |
| Back in the attract mode (first load, `L 1B0F`) | `$1B0F` |
| Last frame | `$2184` (8581 frames) |
| Settled frames / tier 2 dumps | 4559 / 152 |

## Comments

- 2026-11-15: The ADF's table (sector `$6DF`) runs 100,000 down to 10,000. Level 0 alone can't reach 10,000, so the run plays past level 0 instead of losing every life there.
- 2026-11-15: Recorded to `work/rec/master3.rec`; last vsync 9536. Capture: `mise run capture work/rec/master3.rec master3 9536`.

### Session 1 (2026-11-15)

- `$27B`: the original reached `$D4FC` at the very end of `$279`. The VBL caught it in `ScreenClear`'s first `BlitQueueWait` (`$BCFA`), so the page's clear blit was queued in `$27A`, while the port queues it in the same frame as the sync. Decided: swap `$D4FC` for `$BBDE` (`ScreenClear`, after that wait, before the blit), and re-capture all four runs. Until then a scratch log with `S 279 D4FC` moved to `$27A` stands in.
- `$7C1`: HUD rounds. ADR 0012 amended: a settled step to another site goes the short way, and a round more only if the reference's HUD bitmap still differs (`HudLapHook`, `trace_hud_differs`, the oracle the same). master1, master2 and demo1 still pass. The oracle matches all of master1's and master2's dumps, and master3's through `$13EC`.
- With both, parity passes master3 through level 0 and level 1, up to `$140E`: `GameOverScreen` (`$4D06`), untranslated.
- `$140E`: `GameOverScreen` (`$4D00`) and `CopylockKeyCheck` (`$4F10`): `test_game_over_screen`.
- `$1410`: `GameOverScreen`'s `ScreenFill` queued a frame late in the original, `PaletteSet` still running at the VBL. `ScreenClear` and `ScreenFill` meet at `$BBE4`, after their first `BlitQueueWait`, so the swap is `$D4FC` for `$BBE4`, not `$BBDE`; `$4684` turned out redundant with it and goes too.
- `$14D7`: `GameOver` (`$C93A`), `HiScoreEnter` (`$C9D0`, `$CA06`), `HiScoreSort` (`$CA20`), `HiScoreRank` (`$C9B0`), the name entry tasks (`$CBB0`, `$CBB6`, on the VBL list) and their helpers (`$CBEE`, `$CC46`, `$CCBC`, `$CCD2`, `$CCFA`, `$CD18`), `HiScoreSave` (`$C872`, `$C8CE`; the retry after a failed write stays untranslated): `test_game_over`. `HiScoreInit`'s reset branch now saves too.
- Music commands `$11576`..`$1158E` (voice flags `+1`..`+5`) and `VoiceUpdate`'s vibrato (`$10F80`): `test_music_song6`.
- `$19AD`: `TaskImageSum` ends at `$19AA` in the original, its pass count CPU time. Decided: a logged point `$52E2` the main list doesn't wait at (`SYNC_BACKGROUND`, ADR 0009 amended), in place of the redundant `$4684`. Capture's `busy` ignores it; the oracle holds the task at its loop's yield until the frame and records task-exit residue now (ADR 0011).
- With scratch logs standing in for the re-capture (`$D4FC` and `$4684` lines dropped; `$BBE4` lines from the reference's blit queues; `S 19AA 52E2`; `L 1DEE`'s busy 0, since `$BBE4` now comes first), parity passes master1, master2, demo1 and all of master3, and the oracle matches every dump of all four. Next: re-capture all four runs.
- Re-captured all four. The new logs differ from the old only in their `S` lines and in `busy`, which is now 0 wherever a `$BBE4` comes first (the `$25C` load in each, `L 1DEE` in master3). They match the scratch logs' `S` lines exactly. Fixture logs refreshed. Every ctest passes, all four parity ctests included (master3: 4559 of 8581 frames compared, every settled one). The oracle matches every dump: master1 20, master2 69, demo1 121 (from frame 2), master3 152.
- The run passed 10,000 in level 1 and lost its last life there, so it never reaches level 2. `LevelSlideIn`'s branch (`$C050`) stays unexercised and is left for a later run.
