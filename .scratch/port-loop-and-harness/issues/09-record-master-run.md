# Record the first master run and capture it

Status: resolved
Blocked by: 08

Spec: [Port loop and verification harness](../spec.md), § Further Notes; user stories 1–2, 16.

## What to do

The agent writes the checklist and does the diffing. The human records.

All commands run from the repo root.

1. **Record.** Start FS-UAE in a terminal. Don't redirect stdin: the debugger reads commands from this terminal. `--record` needs an absolute path.

   ```sh
   mkdir -p work/rec
   fs-uae emu/rodland.fs-uae --record="$PWD/work/rec/master1.rec"
   ```

   - Press **left Cmd+D during the bootblock or cracktro**, before the click that skips the cracktro. (The hotkey modifier is left Cmd. F11/F12 don't work.) The emulator freezes (that is expected) and a `>` prompt appears in the terminal.
   - Switch focus to the terminal window, type `g` and Enter there (not in the FS-UAE window), then click back into the FS-UAE window and play: title screen, start a game, play into level 1, pause once, and lose a life.
   - Press left Cmd+D again to stop, then type `q` and Enter in the terminal. Quitting writes the `.rec`.

2. **Note the last vsync.** On quit, FS-UAE logs `amiga vsync counter = N`:

   ```sh
   grep "amiga vsync counter" ~/Documents/FS-UAE/Cache/Logs/fs-uae.log.txt | tail -1
   ```

   Use that `N` below. Don't start FS-UAE again before this, because each run overwrites the log.

3. **Capture twice and compare.** You don't play anything here. Each capture run replays your recording by itself, twice (pass 1 and pass 2), so an FS-UAE window opens, plays and closes two times per command. Don't touch the mouse or keyboard and don't close the window: live input truncates the replay. A run is done when the command returns to the shell prompt.

   ```sh
   mise run capture work/rec/master1.rec master1 N
   mise run capture work/rec/master1.rec master1b N
   diff -r work/ref/master1 work/ref/master1b && echo identical
   ```

   The driver refuses the recording ("entered too late") if Cmd+D came after the game installed its vblank handler. If so, record again (step 1) and press Cmd+D earlier.

4. **Keep the input log as a fixture.** It holds no game bytes, per ADR 0002:

   ```sh
   mkdir -p tests/fixtures
   cp work/ref/master1/input.log tests/fixtures/master1.log
   ```

   The `.rec` and `work/ref/master1*/` stay local (`work/` is gitignored).
5. Record in this ticket: the lowest supervisor `sp` seen across the tier 2 dumps (for ticket 06), what the tier 2 dumps show of the copy-protection window (ticket 12), and the coverage the capture reports.

## Acceptance

- The two capture runs are byte-identical.
- The log fixture is in the tree, ready to commit.
- The measurements above are recorded under `## Answer`.

## Answer

Recorded and captured on 2026-11-09 (`master1`, `master1b`). `diff -r` says the two runs are identical, and `tests/fixtures/master1.log` is byte-equal to `work/ref/master1/input.log`.

**Coverage.** 1706 frames (`$0`..`$6A9`), 16 settled, longest unsettled gap 471 frames (below the 500 warning). 19 `L` lines, 4 frames with key codes, no overrun bits, 13 tier 2 dumps (`chip_0` .. `chip_674`). So parity can compare only 16/1706 frames on this run.

**Lowest supervisor `sp` (ticket 06): `$22A90`**, which is `SUPER_SP_TOP - $2A` (`$3608(a6)`). Taken as the lowest non-zero byte between `DemoIndex`'s end (`$229BC`) and `$22ABA`. Everything below it stays zero in every tier 1 slice and in every tier 2 dump. The floor is already there at frame 0 and never goes lower; the lowest byte that changes after frame 0 is `$22AA0`. `SUPER_SP_LOW` in `src/parity.c` still holds the placeholder `$229BC`.

**Copy-protection window (ticket 12).**
- `BankPtrs[0]` (`$20926`) is 0 in every frame `$0`..`$50` and becomes the heap pointer `$0003C580` at frame `$51` (81), right after the `L 50` load. It holds that value to the end. No frame boundary in the window shows a non-zero checksum: either `TaskMusic`'s add comes to 0, or it doesn't run at a `$BD08` hit before the load. Tier 2 shows the same thing: `chip_0` has 0, `chip_1D5` has the pointer.
- In `chip_0`, `$60`, `$3A6A` and `SavedVec60` all hold `$AE3B9CE3`.
- `chip_0` vs `out/main.bin` over `$100`..`$1F487`: only `$3A6A`..`$3A6D` (the key) and the 10 ciphertext bytes `$3E6C`..`$3E75` differ, which matches ticket 12.
- `$10B4(a6)` (`$2053C`) alternates `$1F91A`/`$1F510` every frame from frame 0, so at `$BD08` it holds a pointer, not the `$4EE4` sum.
