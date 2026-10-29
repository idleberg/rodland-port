Type: research
Status: resolved
Blocked by: 

## Question

Which of FS-UAE, WinUAE and vAmiga can, on macOS or at least scriptably: (a) record and replay input deterministically from a cold boot, (b) save RAM at a given frame or breakpoint from a script or the debugger without manual steps, (c) take a screenshot at the same frame? Cite primary sources: manuals, source code, changelogs.

## Answer

Keep FS-UAE 3.0.5, the version already installed. It has an undocumented `record = <file>` option that forces deterministic mode and records or replays input per frame and scanline from cold boot. Its UAE console debugger reads stdin, so `uae_use_debugger = 1` plus piped `fs`/`f`/`S` commands gives scripted RAM dumps. Frame-exact screenshots are not possible in FS-UAE because the debugger's `sc` is a stub, so parity has to compare RAM and custom registers. WinUAE's new Unix port, built from source, covers all three through its GDB `monitor` commands (input sequence, checkpoint, screenshot), but needs `rndseed` set. vAmiga has no recorder. Its scripts wait in whole emulated seconds and its screenshot quits the emulator. Details and source citations: [research/04-emulator-determinism.md](../research/04-emulator-determinism.md).
