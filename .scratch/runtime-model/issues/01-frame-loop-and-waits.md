Type: task
Status: resolved
Blocked by: 

## Question

Where are the frame loop and the level-3 interrupt (VBL) handler, and what does each busy-wait spin on: VBL, blitter, raster position, CIA timer, or a disk read? Find every wait site in the main image. Note what runs in the interrupt and what runs in the main loop, and whether game logic runs once per frame or can run several times in one frame. Also find what code sits at `$C0` and what installs it. Record the results in re/notes.md and name the routines.

## Answer

Full notes: [re/notes.md, "Frame loop, tasks and waits"](../../../re/notes.md). Names are in `re/symbols.txt` (Ghidra round trip verified).

- **The game runs on a cooperative task scheduler, not a frame loop.** Tasks are `$116`-byte blocks with their own stacks, held in priority-sorted circular lists. `Yield` (`$5122`) switches stacks. `WaitTicks` (`$515A`) / `WaitFrame` (`$5158`) yield until `TickCount` (`$20890`) reaches a target. Almost every "wait loop" in the game is one of these yields.
- **Two places run tasks.** `VblHandler` (`$BD08`, at `$6C`) runs one pass of `TaskListVbl` every frame: render, copper swap, a checksum task, object tasks. `MainLoop` (`$440C`) runs `TaskListMain` continuously in the leftover time: `TaskGameFlow` and three others.
- **Per frame, in the VBL:** key commands → (unless paused) `ReadJoysticks` + `TickCount++` → (unless paused) VBL task pass → overrun check that sets or toggles `FrameSkip` (`$20920`). Input is sampled exactly once per frame. Pause stops the tick and the VBL task pass, music included (one branch at `$BD36` skips both; corrected in port-loop ticket 05).
- **Once per frame?** VBL-list tasks yes, by construction. Main-list tasks can run several times between VBLs where they bare-`Yield`; anything paced by `WaitTicks` runs at most once per tick. Which list holds player and enemy logic isn't traced yet; object spawns point to the VBL list.
- **Hardware busy-waits:** blitter BBUSY (`BlitStart` and the loader), and disk only (`INTREQR` DSKBLK, `CIAA_PRA` drive lines, CIA-A timer A ≈ 1 ms delays). No raster (`VPOSR`/`VHPOSR`) waits anywhere. Level 2 (keyboard) is the only other vector set; there is no audio or level-6 interrupt.
- **`$C0`:** neither the main image nor the bootblock writes it. The bootblock stub copies the image to `$100` and jumps to `$C0`, so the cracktro must plant it. Still open; the Phase 1 reference dump will show it.
- **Side finds:** `$100` enters a Rob Northen Copylock (ciphertext `$3B06`–`$43B9`, plain code resumes at `MainInit` `$43BA`). The Copylock key at `$60` is copied to `SavedVec60` (`$20922`), and `TaskChecksum` (`$F45A`) sums code into `$149E(a6)`. Both are RAM state a parity comparison will see.
