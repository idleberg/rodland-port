# 08: Play-through to the start of level 2

Status: ready-for-agent

Spec: [Playable level 1](../spec.md).

**What to build:** the milestone. The developer launches `rodland`, plays from boot through level 0 and level 1 to the start of level 2 with one player, and nothing stops.

- Each stop met on the way: if a master run already reaches the branch, fix it with the port loop. If not, record a small master run that does (the session log only reproduces it, it isn't a parity fixture), and run the loop on that.
- Extend the committed session log so it plays to the start of level 2, and keep the live-log replay ctest passing.
- Log each stop and how it was closed under `## Comments`.

**Blocked by:** 05 (Session logs and freeze on stops), 06 (`master4`).

- [ ] The developer has played from launch to the start of level 2 with no stop.
- [ ] The committed session log reaches the start of level 2, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-16: Replayed the saved logs from 2026-11-15 against the current core. `last-session.log` and `stop-20261115-230145.log` no longer stop (closed by `master4`). `stop-20261115-230109.log` still stops at `$DE6`: `ExtraCheck bonus game at $49E2`. All of EXTRA collected, which plays song 9 and goes to the extra stage at `$CF34` (banks 22..25/27, map packs 33..36, picture 44). No master run reaches it, so the user records `master5`. Level 0 has too few enemies for all five letters, but they carry over between levels (cleared only by `PlayerGame`), and the fifth ends the enemies. So `master5` collects some in level 0 and the rest in level 1, plays the bonus stage after level 1, then picture 2 and the loading screen into level 2.
- 2026-11-16: Recorded `master5`, captured with `mise run capture work/rec/master5.rec master5 7483` (6415 frames, 3104 settled, 108 tier 2 dumps). Parity needs `--from 2` like demo1 (`S 1 BBE4` before `FadeIn`). It then fails at `$277`: `PrintCol` 3, the reference 2. Fire at `$270` cut picture 1's "HELP" page short. On the original, the next page's first glyph came 4 frames after its `ScreenClear` sync (`S 270 BBE4`, still in `ColorScale` at `$273`). In master1 (`$266`) and master4 (`$26D`), where the page ran out, it took 3, and the port takes 3. The oracle drifts too (`sync at $BBE4 out of step` at `$286`), so this is CPU time the machine model doesn't have, not a missing translation. `--from` can't skip it: every dump after `$28B` is in game, and the player tasks' resume points (`$B2C0`, `$B318`) aren't supported.
- 2026-11-16: Re-recorded `master5` without touching the story pages (vsync 7350). The first capture attempt failed. The second gave 6409 frames, 3040 settled, 110 tier 2 dumps, and a third into a scratch dir was byte-identical, so the capture is deterministic. Parity runs it with `--from 2`.
- `$251`: HUD across a load. The player joined at `$205`, the original's `TaskHud` sat at `$AF88`, and disk plus `Unpack` starved it until `$251`, when it was at `$AEEE`, short of `HudDrawLives`. The port's step across the load ends only on two identical passes, and the pass where `TaskHud` first reached `$AEEE` still held the load, so it went a round more and drew the new lives. ADR 0012 says the original takes the first time there. Now `TaskHud` is held at the site (`HudHold`, `YieldHud` keeps yielding) while the rest of the list settles. The oracle sends `TaskHud` back to its `bsr Yield` the same way.
- `$D4F`: two splits in a row (`$D4D` `$AFFE`, `$D4E` `$AF88`). The original went a round past `$AEE6` and redrew a score that changed in `$D4E`. `$1142`: one split (`$1141` `$AF88`). The original took the short way to `$AEFE`, where the port's at-least-6 rule went a round further and redrew a score. Both now take ADR 0012's `HudLapHook` rule: after a settled step or a split, the short way to another site, and a round more only while the HUD bitmap differs from the reference. The oracle the same.
- With those, parity on `master5` reaches `$1264`: `untranslated: ExtraCheck bonus game at $49E2` (2320 frames compared). master1..4, demo1, boot and session1 still pass.
- ADR 0012 amended with both rules. `test_frame` checks them: `test_step_across_a_load_takes_the_first_hud_match` now ends in 2 passes, not 4, and `test_step_after_a_split_laps_by_the_hud` is new.
- `ExtraCheck`'s bonus (`$CF34`): song 9, five EXTRA letter objects spiralling in and out round (`$82`, `$52`) on the sine table at `$5AB8` (`$5A9C`, `$D10A`, `$D19E`), the HUD's EXTRA losing a letter each (`$D0B6`), picture 44 (`$D20A`, `$D23A`), the white flash (`TaskExtraFlash`, `$CF02`), the circling badge (`$D1BC`), the image sums against `MapFirstLevel` (`$CFD6`, `$D27A`), "Here! Take this life energy and good luck.", the player's name and "Bonus = 10000 pts", 10000 points and a life: `test_extra_bonus` (no input, fire from the first text, EXTRA a letter short).
- `$1274`: CPU time in the bonus. After `ScreenClear` (`S 1270 BBE4`) the original was still in `PaletteRefresh`/`PaletteSet` (`ColorScaleBy`, `$BC8A`) at `$1273`, so letter E's first draw was queued a frame after the port's. The oracle queues it in the port's frame too and drifts at `$1291`, so it isn't the translation. No sync point lies between that clear and the letters, and the letters' `WaitTicks` keep the frame's lag through the screen.
- The `$1274` gap goes to [ticket 10](10-master5-bonus-sync.md): no sync point can be swapped out (each is needed by some run), and a tenth broke master1's replay. `tests/fixtures/master5.log` is in, without a ctest until ticket 10 closes it. The bonus screen is translated and checked against the original on Musashi, so the play-through can go on: live play has no parity.
