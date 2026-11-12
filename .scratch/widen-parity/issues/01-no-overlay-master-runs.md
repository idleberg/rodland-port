# 01: Start every master run without a floppy overlay

Status: resolved

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** FS-UAE keeps a floppy write overlay for this config, named after the ADF, under its save-states directory. Any high score the original game saves goes into it, and later replays read it back, while the port always reads the clean ADF. master1 was recorded with an overlay present (last changed on 2026-11-09).

- A `mise run record <run>` task that deletes the overlay and starts FS-UAE recording to `work/rec/<run>.rec`, so the user never types the FS-UAE command by hand.
- The capture driver deletes the same overlay before it starts FS-UAE.
- Re-capture master1 from the existing recording without an overlay: `mise run capture work/rec/master1.rec master1 2621`. Compare the new log and dumps with the committed fixture and the existing capture. If anything differs, record what and why under `## Answer` before refreshing the fixture. The re-capture needs FS-UAE and the recording, so hand the user the exact command and wait. Hands off the mouse and keyboard while it runs.

**Blocked by:** None (can start immediately).

- [x] `mise run record <run>` deletes the overlay and starts recording.
- [x] The capture driver deletes the overlay before starting FS-UAE, and its tests cover that.
- [x] master1 is re-captured with no overlay, and any difference from the fixture is explained under `## Answer`.
- [x] `mise run test` passes, `parity_master1` included.

## Answer

Re-captured as `work/ref/master1nov/` (`mise run capture work/rec/master1.rec master1nov 2621`), so the overlay capture `work/ref/master1/` stays for comparison. The two differ.

- **Up to frame $105 they're identical**, `chip_0` and `chip_105` byte for byte.
- **The first difference is the high-score load** (`HiScoreLoad`, sector `$6DF`, frame `$106`). Without the overlay it takes `$1B` vblanks, against `$17` with it. The overlay held a different table: at `$241` the captures differ in 28 bytes, all in `HiScoreList` (`$22981`), the high-score entries around `$22AA0`, their text from `$22BAF`, and a few bytes at `$3B9F2`–`$3C331`.
- **The logs shift, then mostly realign.** With 4 extra vblanks in the load, the loads at `$11D`, `$14F` and `$189` and the sync at `$1CA` come 4–10 frames later (`$121`, `$159`, `$193`, `$1D4`). From `$1F4` the loads line up again. From `$268` on, the clean run reaches each sync and load one frame earlier, and it reaches `LoadingScreen` (`S 2AC 4E18`), which the overlay run doesn't log. The recording replays the same input per vsync, so from there the two runs are different play.
- **The oracle matches the clean capture**: `oracle work/ref/master1nov/input.log work/ref/master1nov 6A9` finds 0 bytes different at every tier 2 dump.
- **The port doesn't.** `parity work/ref/master1nov/input.log work/ref/master1nov` stops at frame `$24C` (tier 1, last good tier 2 `$241`): `FreeListChip+$419` is `CA` where the capture has `D0`, and `FreeListChip+$5C2` is `00 00` where it has `38 11`. 32 of 1706 frames compared. So the overlay hid a translation bug: the overlay run's timing never reached it.

Not refreshed yet: `tests/fixtures/master1.log` still holds the overlay capture, so `parity_master1` still passes against `work/ref/master1/`. Passing parity on the clean capture and refreshing the fixture moved to [ticket 06](06-master1-without-overlay.md).

## Comments
