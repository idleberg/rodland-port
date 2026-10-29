Type: research
Status: resolved
Blocked by: 

## Question

Which of FS-UAE, WinUAE and vAmiga can, on macOS or at least scriptably: (a) record and replay input deterministically from a cold boot, (b) save RAM at a given frame or breakpoint from a script or the debugger without manual steps, (c) take a screenshot at the same frame? Cite primary sources: manuals, source code, changelogs.

## Answer

Source: [research/emulator-determinism.md](../research/emulator-determinism.md). Based on reading source and docs only. No emulator was run.

| | (a) record/replay | (b) scripted RAM dump | (c) same-frame screenshot |
|---|---|---|---|
| FS-UAE 3.0.5 (now 3.2.35 installed) | Yes, through the undocumented `record = file` option, which stores a per-frame memory checksum | Almost. `S`/`fs`/`f` can be piped through stdin, but entering the debugger needs F12+D once, because `use_debugger` does nothing (`debuggable()` returns 0) | No, `sc` is a stub |
| WinUAE 6.0.3 (Wine) | Yes, from the GUI only | Manual debugger entry, then `S` | From the GUI only |
| WinUAE master, native macOS (unreleased, build from source) | GUI recorder, plus frame-timed input through its GDB server | Yes: GDB breakpoints and reads, `checkpoint save` | Yes: `monitor screenshot` |
| vAmiga 4.5 | No recorder. Scripted input waits only in whole seconds | Yes: `mem save bin` through RPC/GDB | Only once per run |

All of these replay disk loading exactly, because they time it in emulated time. Recommendation: FS-UAE `record` plus piped debugger dumps, with frames rendered from the dumps rather than screenshots. The fallback is a source build of WinUAE master.

Open, to check by hand: does the F12+D press replay from the record file, and do two replays produce identical `S` dumps?
