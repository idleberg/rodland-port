Type: grilling
Status: resolved
Blocked by: 02, 03, 04, 11

## Question

Which emulator records the reference runs, and what is the input log format? The format could be the game's own demo format, a per-frame joystick bit log, or the emulator's native recording. Decide how a reference run is captured and replayed, both in the port and as a check against the original.

## Context

- [Demo recorder](03-demo-recorder.md) is resolved: the game's demo format is too narrow for the general log, a per-frame log can reuse its `JoyPort` byte layout, and the shipped attract demos are an input-less parity target.
- [Loader to pack reads](10-loader-to-pack-reads.md): the log must also record, for each `DiskIo` call, how many VBLs it took on the reference. Decide how the emulator captures that, for example `TickCount` or a frame counter at `DiskIo` entry and exit.

## Answer

Decided by grilling, after one check run in FS-UAE 3.2.35: `rodland.rec` was replayed with breakpoints at `$BD08` and `$BD44` and two `m` reads per frame, for 200 frames.

**Reference emulator and recordings**

1. **Emulator:** FS-UAE 3.2.35 with `record = <file>`. WinUAE master, built from source, is a fallback on paper only. vAmiga is dropped.
2. **Master artifact:** a reference run is three things: the `.rec` file, the `emu/rodland.fs-uae` config and the ADF's SHA-256. The port's input log is always derived from it by a capture replay, never written by hand. Parsing the `.rec` directly is rejected: the format is undocumented, and it records host input, not what the Amiga code saw.
3. **Debugger entry:** every recording presses left Cmd+D before the game installs `$BD08`, during the bootblock or cracktro, before the click that skips it. Frame 0 is the first `$BD08` hit, not an FS-UAE vsync count. `work/rec/rodland.rec` entered at vsync 2134, so it is a test recording only and gets re-recorded.
4. **Attract demos** are ordinary reference runs: a `.rec` with no player input, in the same format. Parity aligns on `RunDemo` (`$4536`) entry. They still need overrun bits and load counts, so the port can't run them without a log either.

**What the input log stores**

5. **Joystick:** the `JoyPort1` (`$1F4FA`) and `JoyPort0` (`$1F4FC`) bytes, which use the same layout as the demo streams. The port replaces `ReadJoysticks` (`$B828`) with "write the logged bytes", the same pattern as `DiskIo`, and paused frames ignore them. The keyboard direction bits are already folded into `JoyPort0`.
6. **Keyboard:** raw key codes per frame, as decoded by the level-2 handler (vector `$68`). On replay they are fed to the translated handler before `VblHandler`. A key event belongs to the frame whose `$BD08` entry comes next.
7. **Overrun:** the `INTREQR` VERTB result read at `$BD44`. It is 0 on frames that never reach `$BD44`, meaning outside the game, where the translated `VblHandler` skips the check anyway.

**How the capture replay works**

8. **Capture points:**
   - `$BD08`: count frames, read the interrupted PC, and read the JoyPort bytes (the previous frame's values). `$6C` points straight at `$BD08`, so at entry `A7` points at the SR word, then the PC long.
   - `$BD44`: read the overrun bit.
   - `DiskIo` (`$E934`) entry and return: each load's VBL count is the number of `$BD08` hits in between. `TickCount` isn't used, because it stops while paused.
9. **Capture driver:** an interactive C program in the repo's build (not Python, to keep PLAN.md's no-Python rule; changed in the [port loop and harness spec](../../port-loop-and-harness/spec.md)), run as a `mise` task, writes commands to FS-UAE's stdin as it parses breakpoint hits and `m` output from stdout. It stops at the recording's last frame, taken from the record run's log ("amiga vsync counter = N"), and writes both output files. Pre-written command files don't work for this, because each breakpoint hit uses up one `g`.

**Log files**

10. **Two files:**
    - The **input log** holds only what the port consumes.
    - The **reference trace** holds what only the parity harness uses: the interrupted PC and settled flag per frame, plus the RAM dump paths. The port never reads it.
11. **Input log encoding:** line-oriented hex text. A header records the ADF SHA-256, the FS-UAE version and the `.rec` name. After that come one `F <frame> <joy1> <joy0> <ovr> [<key>…]` line per frame and one `L <frame> <vbls>` line per `DiskIo` call. There is no compression; add RLE if a log ever grows too large.
12. **Git:** input logs are committed as test fixtures, because they hold no game bytes. `.rec` files, traces and RAM dumps stay in gitignored `work/`.
13. **The port only reads logs.** A log writer for live play comes later, behind a flag (ADR 0001).

**Left to the spec**

- Where in the level-2 handler the decoded key code is available.
- How to catch `DiskIo`'s return (most likely a temporary breakpoint on the return address read at entry).

**Findings from the check**

- Debugger output, breakpoint hits and `m` lines all appear on stdout. With two `m` reads per stop, the capture runs at about 50 stops a second, close to real time.
- **For parity granularity:** none of the sampled title/attract frames is settled. Their interrupted PCs are `$AED6`, `$AEE6` and `$AEEE`, inside the main-list task at `$AED0`, which alternates `bsr Yield` with work calls.
