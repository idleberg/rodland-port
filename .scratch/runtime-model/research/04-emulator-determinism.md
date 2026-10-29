# Emulator determinism: FS-UAE vs WinUAE vs vAmiga

Ticket: [04-emulator-determinism](../issues/04-emulator-determinism.md)

Question: which emulator can, on macOS or at least from a script, (a) record and replay input deterministically from a cold boot, (b) save RAM at a given frame or breakpoint with no manual steps, and (c) take a screenshot at the same frame?

All claims come from the emulators' own source trees. I cloned them on 2026-10-29:

| Emulator | Source read | What's installed here |
|---|---|---|
| FS-UAE | `FrodeSolheim/fs-uae` branch `fs-uae-3.0` (`PACKAGE.FS` says 3.1.5). Also `master` (4.x dev), only for comparison | FS-UAE 3.0.5 (`/Applications/FS-UAE Launcher.app/Contents/FS-UAE.app`, `CFBundleShortVersionString` 3.0.5) |
| WinUAE | `tonioni/WinUAE` master @ `3c9cbbc` (2026-10-28) | none |
| vAmiga | `dirkwhoffmann/vAmiga` master @ `de4a0fb` (2026-10-27). Latest tag is `v5.0b2` | none |

Paths below are relative to each repo root.

## Summary

| | (a) Deterministic input record/replay from cold boot | (b) RAM dump at a frame or breakpoint, scripted | (c) Screenshot at the same frame |
|---|---|---|---|
| **FS-UAE 3.0.5 (macOS, installed)** | **Yes, undocumented.** `record = <file>` forces deterministic mode and records or replays input per frame and scanline | **Yes.** The UAE console debugger reads commands from **stdin**. `uae_use_debugger = 1` stops before the first instruction, and `fs`/`f`/`S` can be piped in | **No.** The debugger's `sc` is a stub in FS-UAE. The only screenshot is a hotkey on the render thread, which is not tied to an emulated frame |
| **WinUAE (Windows; Unix/macOS port in master, build from source)** | **Partly.** The input recorder (`inputrecord.cpp`) can only be started from the GUI. Determinism needs `rndseed=<n>`, because the default seed comes from the clock on every hard boot | **Yes.** Console `S` command, plus a scriptable **GDB server** (`gdb_port`) with `monitor` commands for breakpoints, memory reads and `checkpoint save` | **Yes.** `monitor screenshot <path>` (PNG) while stopped, and console `sc` |
| **vAmiga (macOS native)** | **No recorder.** A RetroShell script can push joystick and keyboard events, and its `wait` counts in emulated cycles, so the run is reproducible, but only in whole seconds | **At a time, yes:** `mem save bin <path> <addr> <count>` after `wait N`. **At a breakpoint, no:** a breakpoint pauses emulation and the script's wakeup never arrives | **Once per run.** `screenshot save` writes the texture and then **quits** the emulator |

Recommendation for this repo: keep **FS-UAE 3.0.5** as the reference emulator. Drive it with a `record` file and a piped debugger script that runs `fs`/`f` and `S` dumps. Screenshots are not frame-exact, so the parity harness should compare RAM, plus custom registers via the debugger's `e` command. Visuals come from rendering the dumped RAM offline. If frame-exact screenshots or a socket-scriptable debugger turn out to be needed, the WinUAE Unix port's GDB monitor covers all three items, but it has to be built from source. Before relying on any of these, check determinism empirically: two runs with the same input must give identical dumps.

## FS-UAE 3.0.5

### (a) Input record and replay

- `src/fs-uae/main.c:1313-1329`: if config key `record` is set, it logs "record file specified: %s, forcing deterministic mode", calls `fs_uae_enable_recording(record_file)` and `amiga_set_deterministic_mode()`. The `deterministic = 1` key (`OPTION_DETERMINISTIC`, `src/fs-uae/options.h:18`) turns on the same mode without recording.
- `src/fs-uae/recording.c:308-337` (`fs_uae_enable_recording`): if the file is missing or empty, the session is recorded ("Recording mode enabled"). If it has content, it is played back ("Playing back recording"), and recording continues after the end ("End of playback" then "Recording mode enabled", `recording.c:85-92`).
- Frames and events are recorded from `event_handler` (`main.c:331-348`, `fs_uae_record_frame(g_fs_uae_frame)`). On playback, `main.c:311-314` re-injects events per scanline: `fs_uae_get_recorded_input_event(g_fs_uae_frame, line, ...)`. The frame counter starts with the emulator, so a run without a savestate begins at cold boot. The file is written when `amiga_main` returns (`main.c:749-753`, `fs_uae_write_recorded_session()`), so the emulator has to exit cleanly.
- What deterministic mode changes (all gated on `uae_deterministic_mode()`, `src/od-fs/target.h:26-31`):
  - the Amiga clock is fixed (`src/od-fs/clock.cpp:21`)
  - magic mouse is disabled (`src/od-fs/input.cpp:94`)
  - host-filesystem nondeterminism is suppressed (`src/od-fs/fsdb_host.cpp`, `src/filesys.cpp`)
- RNG: in the FS-UAE build, `uaerand()` (`src/random.cpp:88-110`) seeds a Mersenne Twister from `vsync_counter + vpos` XOR a static `randseed`. That seed is 0 unless `uaesrand()` is called, which only the core's own `inputrecord.cpp` does. The comment at `random.cpp:80-82`: "moved here from main.cpp, in order to implemented deterministic behavior for netplay … currently using fixed seed". So the floppy jitter and `mfmpos` (`src/disk.cpp:1500-1528, 3495`) are reproducible from run to run.
- Status: the option is **undocumented**. It is not in `docs/`, and the ChangeLog only says "Initial code for input recording" (2.3.4) and "Fixed a crash when using (experimental and) unsupported re-recording" (2.7.8dev). It is in the installed binary: `strings` on the 3.0.5 `fs-uae` shows `record`, `deterministic` and "record file specified: %s, forcing deterministic mode".
- The file format is a raw stream of byte-swapped `uint32` values (`recording.c:95-125, 339-358`). A comment says "FIXME: write endianness to record file". To make the port's input log from it, decode that stream, or write our own log alongside it.

### (b) RAM dump at a frame or breakpoint

- The FS-UAE build reads console-debugger input from **stdin**: `console_get` calls `fgets(in, maxlen, stdin)` (`src/od-fs/uaemisc.cpp:112-119`). On EOF the debugger loop returns and emulation resumes (`src/debug.cpp:5261-5263`). So a here-doc or FIFO can drive it.
- Starting in the debugger: `use_debugger` is a UAE core option (`src/cfgfile.cpp:2606`), and `main.cpp:1187` calls `activate_debugger()` at startup when it is set. FS-UAE passes `uae_*` keys to the core (`src/fs-uae/uae_config.c`, which logs "WARNING: custom uae_* options used!"), so the setting is `uae_use_debugger = 1` together with the existing `console_debugger = 1`.
- Commands (help text at `src/debug.cpp:117+`, also in the installed binary's strings):
  - `f <addr>` sets a breakpoint
  - `f` alone is the boot-block finder
  - `fs <lines> | <vpos> <hpos>` waits N scanlines or until a beam position (`cycle_breakpoint`, `debug.cpp:3933-3958`; arguments are decimal via `readint`, `debug.cpp:695`)
  - `S <file> <addr> <n>` saves memory (`savemem`, `debug.cpp:4079-4120`, hex arguments)
  - `e` dumps custom registers
  - `w` sets memory watchpoints
- To dump at frame N from boot, wait N × `maxvpos` lines. That is about 313 per frame for PAL non-interlaced; confirm the exact value against `v`/`r` output. To dump at a code location, use `f <addr>` then `g`. Each stop can be followed by `S work/f<N>.bin 0 80000`.

### (c) Screenshot

- The debugger's `sc` calls `screenshot(1, 1)` (`debug.cpp:4865-4867`), but FS-UAE's `screenshot()` is a stub (`src/od-fs/stubs.cpp:80-82`).
- The only working screenshot is libfsemu's: `FS_EMU_ACTION_SCREENSHOT` sets `g_fs_emu_screenshot` (`libfsemu/src/emu/actions.c:120-122`), and the render thread saves the next presented frame (`libfsemu/src/emu/render.c:485-510`). Nothing ties it to an emulated frame or a debugger stop.
- Lua cannot do it either. The core Lua API (`src/luascript.cpp:195-204`) only offers `uae_read_*`/`uae_write_*`/config, with hooks such as `on_uae_vsync` (`src/custom.cpp:7689`). Under FS-UAE, `luaL_openlibs` is skipped (`luascript.cpp:153-157`), so there is no `io` library. Also, the installed 3.0.5 macOS binary has no Lua symbols at all (`strings | grep -ci lua` returns 0).

## WinUAE

### Platform

Master contains an "early macOS/Linux port of the WinUAE source tree" (`README_unix.md`, "WinUAE Unix Port"). It uses CMake target `winuae_unix`, SDL3 and an optional Qt UI, and gives Homebrew build steps for macOS. I did not check whether a tagged release includes it, so assume you build it from source.

### (a) Input record and replay

- `inputrecord.cpp` ("Input record/playback", Toni Wilen 2010-2023):
  - header `'UAE\0'`, version 3, RNG seed, `vsync_counter`, `hsync_counter` (`inputrecord.cpp:465-477`)
  - playback restores the seed with `uaesetrandseed`, and can link a statefile (`inputrecord.cpp:395-466`)
  - a recording started mid-run first saves a `.uss` state (`inprec_prepare_record`, `inputrecord.cpp:501-527`)
- It can only be started from the GUI: `inprecfile` is set in `od-win32/win32gui.cpp:3321, 22242-22274`, and `newcpu.cpp:6733, 6823` act on it. It has no `cfgfile` key. On Unix: "When opened during emulation, the integrated Qt Output page can play, start/stop, and save core input re-recordings" (`README_unix.md`).
- **Determinism caveat:** on every hard boot without a restored state, `uaerandomizeseed()` takes the seed from `getlocaltime()` unless `currprefs.seed` is set (`main.cpp:110-117`). It then adds "a random delay before CPU starts" (`newcpu.cpp:6876-6882`). Set `rndseed=<nonzero>` (`cfgfile.cpp:6179`) to get reproducible cold boots.

### (b) RAM dump, scripted

- The console debugger has `S <file> <addr> <n>` and `L` (`debug.cpp`, help text and `case 'S': saveloadmem(&inptr, true)` at ~7441), `fs <lines> | <vpos> <hpos>`, and `f <addr>`. `use_debugger` / `-D` start the emulator in the debugger (`cfgfile.cpp:3801, 7881`; `main.cpp:1306`).
- **GDB remote server** (`gdb_server.cpp`, `gdb_monitor.cpp`; `README_unix.md` "GDB debugging"), enabled with `debugging_features=gdbserver` and `gdb_port=2345`. It "applies to Windows builds" too.
  - It supports physical RAM reads, PC breakpoints and data watchpoints.
  - `monitor` commands include `execution-status` (frame counter, beam position) and `checkpoint save <path>`, which writes a WinUAE state file at the next frame start.
  - `monitor input sequence` takes up to 256 `DELAY KIND PORT CODE VALUE` steps "with relative delays counted in emulated frames". Input sequences are rejected while the built-in input recorder is active.
  - So a GDB/Python client can boot, stop, inject frame-timed input, break, read memory and screenshot without any GUI.

### (c) Screenshot

`monitor screenshot <native-host-path>` "writes a PNG (requires libpng on Unix)" while the CPU is stopped (`gdb_monitor.cpp:174-183`). The console `sc` calls `screenshot(-1, 1, 1)` (`debug.cpp` ~7457).

## vAmiga

### (a) Input

- There is no input recorder in `Core/`: no recorder, replay or movie code.
- RetroShell scripts can drive input:
  - `joystick1|2 press|unpress <button>` and `pull left/right/…` (`Core/Misc/RetroShell/CommanderConsole.cpp:558-620`)
  - `keyboard press <keycode>` (`CommanderConsole.cpp:540`)
  - `wait <seconds>` (`Console.cpp:1188-1202`) calls `shell.scheduleWakeup(SEC(seconds))`, which is an Agnus event slot (`RetroShell.cpp:36-42`). `SEC(x) = x * 28,000,000` master cycles (`Infrastructure/Macros.h:181`), so the wait is in **emulated** time.
- Because `parseNum` returns an integer, `wait` resolves to whole seconds, i.e. 50 frames.
- Emulation is otherwise reproducible: the `RANDOMIZED` RAM init pattern uses `srand(0)` (`Components/Memory/Memory.cpp:640-643`). The RTC reads host time (`RTC.cpp:142`), but an A500 has no RTC by default.

### (b) RAM dump

- `mem save bin <path> <address> <count>` (`CommanderConsole.cpp:400-413`).
- A script runs headless through `VAHeadless [-v] <script>` (`Core/Headless.cpp`, built by `Core/CMakeLists.txt:32`), or in the macOS app:
  - drop a `.retrosh` file on it (`GUI/Layers/DropZone.swift:243`)
  - pass `-<command>` arguments, which run as RetroShell lines (`GUI/MyController.swift:250-259`)
- Breakpoints (`break at`, `DebuggerConsole.cpp:208+`) pause emulation, and a script's `wait` only wakes on emulated cycles. A script therefore cannot run "dump on breakpoint" without manual steps.
- Headless mode loads DiagROM by default and has a 500 s wall-clock timeout (`Headless.cpp:135-153`).

### (c) Screenshot

`screenshot save <path>` "Saves a screenshot and exits the emulator" (`CommanderConsole.cpp:243-252`). `RegressionTester::dumpTexture` writes the cutout and then `msgQueue.put(Msg::ABORT, retValue)` (`RegressionTester.cpp` ~68-82). That gives one frame per run, and the command is hidden in release builds (`releaseBuild ? rs::hidden : 0`).

## Open points

- I have not checked any of this empirically. Before committing to FS-UAE, run the installed 3.0.5 twice with the same `record` file and `uae_use_debugger`, and diff the `S` dumps.
- Check that the FS-UAE debugger keeps reading a pipe while the SDL window is up. `fgets` on stdin should block only while the debugger is active.
