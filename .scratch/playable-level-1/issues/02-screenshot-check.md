# 02: Screenshot check against FS-UAE

Status: ready-for-agent

Spec: [Playable level 1](../spec.md).

**What to build:** the display model is checked against the original. A ctest renders every tier 2 dump of a master run and requires each FS-UAE screenshot of that run to match one of them exactly.

- Find the FS-UAE 3.2.35 screenshot options that give unscaled, unfiltered output, add them to the config, and check what it actually writes: size, borders, colour expansion. Record the crop. If the screenshots can't be made exact, record why and the fallback before going on.
- The user records a master run with screenshots taken by hotkey on still screens, each held at least 2 s: the title, the high-score table, a picture screen, level 0 paused with P and level 1 paused. Then capture it. Hand the user the exact commands and wait. Screenshots go in `work/ref/<run>/` and are never committed (ADR 0002).
- Fetch one small single-header image decoder, pinned like Musashi. Only the test and the render tool link it.
- A failed match reports the closest dump and its pixel count, and writes both images.

**Blocked by:** 01 (Display model and render tool).

- [x] The screenshot config and the crop are recorded, or the fallback is.
- [x] The run is recorded and captured, and its screenshots are in `work/ref/<run>/`.
- [x] The screenshot ctest passes for every screenshot and skips when the capture isn't present.
- [x] `mise run test` passes.

## Comments

- The run is `shots1`, recorded with `mise run record shots1`; last vsync 6019. Capture: `mise run capture work/rec/shots1.rec shots1 6019`. 7 screenshots (`shot_1.png`..`shot_7.png`; renamed by hand, as the record task stopped before its rename when FS-UAE exited non-zero, since fixed).
- Config and crop: `re/notes.md`, Display. 752 × 572 "full" screenshots, crop (37, 18).
- `screenshots_shots1` passes, 5 of 5 against 86 tier 2 dumps: the title twice (`chip_352`, `chip_258`), the story picture before level 0 (`chip_674`), level 0 paused (`chip_A2A`), level 1 paused (`chip_1290`).
- The high-score table is dropped, by the developer's call: it's never still. `HiScoreShow` (`$C824`) runs three walkers across it for all of its `$226` ticks, so both table shots missed their closest dump (`chip_547`) by a walker's position only, 63 and 210 pixels at the left edge. The font and text drawing are checked by the title and the picture; the table's palette (`$4B06`) isn't.
