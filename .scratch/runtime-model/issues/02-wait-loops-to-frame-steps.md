Type: grilling
Status: resolved
Blocked by: 01

## Question

How does the port turn the original's wait loops into per-frame steps on a fixed 50 Hz tick? Options include splitting each routine at its wait points into a state machine, an explicit step function per game state, or something else. The choice has to keep the RAM state comparable with the original at frame boundaries (ADR 0003, 0005), and it defines what "frame N" means in an input log.

## Answer

Decided by grilling. Record: [ADR 0006](../../../docs/adr/0006-scheduler-as-native-coroutines.md). New terms in GLOSSARY.md: Frame, Tick, Task, Settled frame.

1. **Mechanism:** the original scheduler is ported 1:1 as native C coroutines (ADR 0006). Task blocks, links, priorities and the allocator stay in flat RAM. There are no state machines and no per-state step functions.
2. **Frame N** = the Nth VBL since `InstallVblHandler` (not `TickCount`, which stops while paused). One step = the key events for N go to the level-2 handler → `VblHandler` (key commands, then unless paused tick + `ReadJoysticks` and the VBL-list pass, then `FrameSkip`) → main list until settled → present. Comparisons happen at step start, which matches a reference dump at `VblHandler` entry (`$BD08`).
3. **Main list:** passes repeat until one full pass yields at the same sites as the previous one, with a safety cap. A polling loop that changes state on every spin (for example one that calls `RandomNext`) would break this rule and gets a documented exception when it's translated. The 39 bare-`Yield` sites have not been checked yet.
4. **Overrun:** `FrameSkip`'s overrun bit (VERTB pending after the VBL pass) is an input. The reference capture records it per frame, the log carries it, replay injects it, and live play uses 0.
5. **Settled frames:** the reference capture records the interrupted PC per frame. If it isn't inside `Yield`, `MainLoop` or `RunTaskList*`, the frame is not settled and is skipped. The next settled frame is compared in full.
6. **Parity mask:** `+$E..+$111` of every live task block (saved `sp` plus stack). Live blocks are found by walking the task lists in the dump.
7. **Musashi tests of task code** run from one `Yield` to the next on both sides, then compare RAM with the mask from 6.
8. **Keyboard:** each frame's key events from the log are fed to the translated level-2 handler before `VblHandler`.
9. **Hardware:** `INTENA` writes are no-ops, but `IntsOffNest` is still kept in RAM. `BBUSY` spins return at once (blits are synchronous). The disk waits are left to Loader to pack reads.

What this means for Reference emulator and log: per frame, the capture must record joystick/fire bits, key events, the overrun bit and the interrupted PC, and dump RAM at `$BD08`.
