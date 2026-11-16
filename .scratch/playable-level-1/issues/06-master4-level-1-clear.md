# 06: Parity covers clearing level 1 with the hurry-up (`master4`)

Status: done

Spec: [Playable level 1](../spec.md).

**What to build:** a master run that plays level 1 long enough for the hurry-up to come on, clears it, and reaches the start of level 2. Parity passes the whole run.

- The user records it with `mise run record master4` and notes the last vsync once level 2 has started. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (first `InGame`, the hurry-up, the level-1 clear, level 2's `InGame`, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_master4` ctest that skips when the capture isn't present.
- Run the port-routines loop until parity passes: `TaskHurry` (`$9AA4`), `LevelSlideIn`'s branch for levels from 2 (`$C050`), level 2's setup, and any other branch the run reaches. Each translated routine gets a Musashi differential test.
- Log one line per translated routine under `## Comments`, as port-routines did.

**Blocked by:** None (can start immediately).

- [x] `master4` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master4` ctest are in.
- [x] `parity_master4` passes the whole run.
- [x] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-15: Recorded to `work/rec/master4.rec`. The user noted vsync 9322, but the capture with 9322 failed: the recording ends in vsync 9321 before that frame's VBL, and FS-UAE's stop there isn't a breakpoint ("unexpected debugger stop"). Captured with `mise run capture work/rec/master4.rec master4 9321`.
- 2026-11-15: In level 1 the user smashed every enemy but one. At the hurry-up the last one turned into the hurry look (`EnemyLook`, bank `$F`), and `TaskHurry` ended it `$5DC` ticks later (`EnemyEpoch`), which cleared the level.

### Anchors

Measured from `work/ref/master4` (`mise run capture work/rec/master4.rec master4 9321`):

| What | Frame |
|---|---|
| Level 0 setup's sync (`S 464 48BA`) / `InGame` set | `$464` / `$47C` |
| Level 0: the last flower, the hurry paused (`$1885`) | `$750` |
| Level 0 clear: `InGame` clear / `LevelIndex` 1 | `$B7F` / `$B8E` |
| Level 1 setup's sync (`S B92 48BA`) / `InGame` set | `$B92` / `$BD9` |
| Level 1 hurry-up (`$1884` set) | `$174C` |
| `TaskImageSum` ends (`S 17EC 52E2`) | `$17EC` |
| `TaskHurry` ends the enemies (`EnemyEpoch` 2) | `$1D28` |
| Level 1 clear: `InGame` clear / `LevelIndex` 2 | `$1D78` / `$1E7A` |
| Level 2's loading screen (`S 1E7D 4E18`), its setup (`S 2016 48BA`) | `$1E7D`, `$2016` |
| Level 2 `InGame` set | `$202F` |
| Last frame | `$20C9` (8394 frames) |
| Settled frames / tier 2 dumps | 4411 / 147 |

### Session 1 (2026-11-15)

- `tests/fixtures/master4.log` is the capture's `input.log`. The `parity_master4` ctest goes in once it passes, so `mise run test` stays green.
- `$890`: HUD timing, the oracle the same. After two splits (`$88E` at `$AF88`, `$88F` at `$AFFE`) the reference is in `Yield` at `$890`, and `trace_hud_site` sends `TaskHud` to `$AEDE`, the yield after the split draw. The original had gone a draw further and redrawn a score. ADR 0012 amended: that site is the least `TaskHud` got to (`trace_hud_past`), and while the HUD bitmap still differs there, it goes on a yield at a time, short of a round (`HudPastHook` in `MainLoop`, the oracle the same). master1, master2, master3 and demo1 still pass.
- `TaskSfxBlast` (`$E7D6`, effect 8, a blast): `test_sfx`. `test_sfx`'s frame cap was 20, which had cut effect `$A` short; it runs 25.
- `TaskHurry`'s hurry (`$9AA4`): the hurry look on (`$1884`), `$5DC` ticks, then `EnemyEpoch` moves on: `test_task_hurry`.
- `LevelPictures`' picture (`$4674`, song 7 and picture 2, 3 or 4 after levels 1, 13 and 39): `test_level_pictures`.
- `TaskLoading`'s turn (`$4E98`): at tick `$2000` (frame `$2000`, level 2's loading screen) the figure walked off: `test_task_loading`. Ticket 09's second half.
- `$2014`: a load's busy count, the oracle the same. The last load before level 2 (`L 200A 0 9`) counted busy frames up to the settled `$2014`. But at `$2013` the VBL caught `TaskHud` at a split (`$AFFE`), so the original's post-load work, `LevelCount` included, had ended in `$2012`, and the loading figure ended a frame before the port's. `capture_busy` now also ends the busy frames at one where `trace_hud_site` places `TaskHud`. Under the new rule the logs change only in master4's `L 200A` (9 to 8) and master2's `L C86` (1 to 0). master2 still passes in full with it. With master4's `L 200A 0 8` by hand, parity passes all of master4: 4411 of 8394 frames compared, every settled one. Re-capturing master4 and master2 for their logs.
- Re-captured master4 and master2. Their logs match the hand-edited ones exactly (`L 200A 0 8`, `L C86 0`), and the fixture logs are refreshed. `parity_master4` is in. `mise run test` passes, all five parity ctests included (master4: 4411 of 8394 frames compared, every settled one). The oracle matches all 147 of master4's dumps.
- `LevelSlideIn`'s branch for levels from 2 (`$C050`) isn't reached. Level 2 comes after picture 2 and a loading screen, so `ScreenCleared` is set and `LevelPlay` fades in. `$C050` is only for a level from 2 slid in straight from the level before (level 3 after level 2, say), which is past this milestone. It stays untranslated.
- Code review: `test_level_pictures` covers picture 2 only. Pictures 3 and 4 (after levels 13 and 39) take the same path with another picture number.
