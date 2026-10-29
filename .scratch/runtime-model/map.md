# Map: runtime model for the port

Label: wayfinder:map

## Destination

Every item in PLAN.md's "Left for `/wayfinder`" list has a decision, recorded in PLAN.md (and as an ADR where it's hard to reverse), so the Phase 4 port loop and the verification harness can go to `/to-spec` with nothing left open. The four items: the audio replayer, turning wait loops into per-frame steps, the reference emulator for input logs, and how loader calls map to pack reads. This map decides and hands off. It builds nothing.

## Notes

- Domain: Amiga 68000 reverse engineering for a C port. Read GLOSSARY.md and docs/adr/ first (parity first, no game bytes in the repo, flat 512 KB RAM, minimal display model, Musashi differential tests).
- Grilling tickets: run the `grilling` and `domain-modeling` skills.
- Task tickets are Ghidra investigation, AFK, limited to what the decision needs. This is not a general Phase 2 sweep. Run `mise run extract`, then `mise run import`. Name what you find in Ghidra, then run `mise run symbols-export` to save the names to `re/symbols.txt`. Notes go in `re/notes.md`.
- Facts already known:
  - No pack contains a ProTracker `M.K.` signature.
  - `main.bin` contains the strings `DEMO`, `RECORD` and `PAUSED`, which suggests a built-in demo recorder.
  - The bootblock jumps to `$C0`, which is not in the main image.
- No git writes. Research findings go in `.scratch/runtime-model/research/`, not on a branch.

## Decisions so far

- [Emulator determinism](issues/04-emulator-determinism.md): FS-UAE's undocumented `record` option replays input deterministically, and the debugger reads `S` dumps from stdin, but entering it takes one F12+D and screenshots aren't frame-exact. A WinUAE master source build is the scriptable fallback. Not yet checked by running an emulator.
- [Frame loop and waits](issues/01-frame-loop-and-waits.md): a cooperative task scheduler; one task-list pass per VBL plus a background list in the main loop; waits are tick-counter yields; the only hardware spins are blitter and disk.
- [Emulator determinism](issues/04-emulator-determinism.md): stay on FS-UAE 3.0.5; undocumented `record=` gives deterministic input record/replay from cold boot, stdin-driven console debugger (`uae_use_debugger`, `fs`/`f`/`S`) gives scripted RAM dumps; no frame-exact screenshots, so parity compares RAM and custom registers (WinUAE Unix-port GDB monitor is the fallback if screenshots are needed).
- [Wait loops to frame steps](issues/02-wait-loops-to-frame-steps.md): the scheduler is ported 1:1 as native coroutines (ADR 0006); frame N = Nth VBL; a step runs the VBL handler, then the main list until settled, then presents; the overrun bit is a logged input; only settled frames are compared, with task stacks masked.

## Not yet specified

- **Parity comparison granularity:** which RAM ranges to compare and how often. The point in the frame is decided: `VblHandler` entry, settled frames only, with task stacks masked (see Wait loops to frame steps). The rest depends on what the reference emulator can dump and how fast it can do so.
- **Shape of the Paula model:** sound effects next to music, channel stealing, and audio interrupts. This depends on the audio decision.
- **Load timing:** whether game logic depends on how long a disk load takes (a fade, an animation during loading, or the RNG advancing while it waits). This depends on how loader calls map to pack reads.
- **Copy-protection state:** the Copylock key (`$60` → `SavedVec60`) and the `TaskChecksum` running sum are game RAM. The port must either reproduce them or exclude them from parity. This depends on what the reference dump shows at `$60` and `$C0` and on the parity granularity.

## Out of scope

- The CSL cracktro.
- Anything after parity (ADR 0001).
- Building what these decisions describe.
- Phase 3 asset formats, apart from the music data format.
