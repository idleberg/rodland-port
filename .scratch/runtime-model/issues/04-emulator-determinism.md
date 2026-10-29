Type: research
Status: resolved
Blocked by: 

## Question

Which of FS-UAE, WinUAE and vAmiga can, on macOS or at least scriptably: (a) record and replay input deterministically from a cold boot, (b) save RAM at a given frame or breakpoint from a script or the debugger without manual steps, (c) take a screenshot at the same frame? Cite primary sources: manuals, source code, changelogs.

## Answer

Keep FS-UAE 3.0.5, the version already installed. It has an undocumented `record = <file>` option that forces deterministic mode and records or replays input per frame and scanline from cold boot. Its UAE console debugger reads stdin, so `uae_use_debugger = 1` plus piped `fs`/`f`/`S` commands gives scripted RAM dumps. Frame-exact screenshots are not possible in FS-UAE because the debugger's `sc` is a stub, so parity has to compare RAM and custom registers. WinUAE's new Unix port, built from source, covers all three through its GDB `monitor` commands (input sequence, checkpoint, screenshot), but needs `rndseed` set. vAmiga has no recorder. Its scripts wait in whole emulated seconds and its screenshot quits the emulator. Details and source citations: [research/04-emulator-determinism.md](../research/04-emulator-determinism.md).

## Answer

Source: [research/emulator-determinism.md](../research/emulator-determinism.md). Based on reading source and docs only. No emulator was run.

| | (a) record/replay | (b) scripted RAM dump | (c) same-frame screenshot |
|---|---|---|---|
| FS-UAE 3.0.5 (installed) | Yes, through the undocumented `record = file` option, which stores a per-frame memory checksum | Almost. `S`/`fs`/`f` can be piped through stdin, but entering the debugger needs F12+D once, because `use_debugger` does nothing (`debuggable()` returns 0) | No, `sc` is a stub |
| WinUAE 6.0.3 (Wine) | Yes, from the GUI only | Manual debugger entry, then `S` | From the GUI only |
| WinUAE master, native macOS (unreleased, build from source) | GUI recorder, plus frame-timed input through its GDB server | Yes: GDB breakpoints and reads, `checkpoint save` | Yes: `monitor screenshot` |
| vAmiga 4.5 | No recorder. Scripted input waits only in whole seconds | Yes: `mem save bin` through RPC/GDB | Only once per run |

All of these replay disk loading exactly, because they time it in emulated time. Recommendation: FS-UAE `record` plus piped debugger dumps, with frames rendered from the dumps rather than screenshots. The fallback is a source build of WinUAE master.

Open, to check by hand: does the F12+D press replay from the record file, and do two replays produce identical `S` dumps?
