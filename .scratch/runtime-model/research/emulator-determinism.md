# Emulator determinism for reference runs: FS-UAE, WinUAE, vAmiga

Ticket: [04-emulator-determinism](../issues/04-emulator-determinism.md)

Question: which of FS-UAE, WinUAE and vAmiga can, on macOS or at least from a script,
(a) record and replay input deterministically from a cold boot,
(b) save RAM at a given frame or breakpoint without manual steps,
(c) take a screenshot at the same frame?
Target: A500, KS 1.3, trackloader game on a non-DOS ADF. Goal: reference RAM dumps to compare frame by frame with the C port.

Researched 2026-10-29 from the emulators' own source trees (downloaded as tarballs, no git), changelogs and official docs:

| Emulator | Source read | Installed here |
|---|---|---|
| FS-UAE | `FrodeSolheim/fs-uae`, branch `fs-uae-3.0` @ `4b03820` (no `v3.0.5` tag exists; the branch head is already 3.1-dev, so I also checked the strings in the installed binary), tag `v3.1.66`, branch `recording` (4.0-dev) | 3.2.35 (Homebrew), `/opt/homebrew/bin/fs-uae`. Researched against 3.0.5, the copy bundled with FS-UAE Launcher |
| WinUAE | `tonioni/WinUAE` master @ `3c9cbbc` (2026-10-28). Last release tag `6030` = 6.0.3, 2026-03-03 | not installed. Wine Stable, Wine Crossover and CrossOver are in `/Applications` |
| vAmiga | `dirkwhoffmann/vAmiga` master @ `de4a0fb` (2026-10-27). Latest stable release v4.5 (2026-08-07), betas v5.0b1/b2 | not installed |

Host is arm64 (Apple Silicon). Paths below are relative to each repo root. Nothing was run in an emulator. Every claim comes from reading source, and items marked *inferred* still need an empirical check.

## Capability matrix

| | (a) record/replay input from cold boot | (b) RAM dump at frame/breakpoint, no manual step | (c) screenshot at same frame |
|---|---|---|---|
| **FS-UAE 3.0.5/3.2.35** (native macOS, 3.2.35 installed) | **Yes, but undocumented.** `record = <file>` | **Almost.** The console debugger reads stdin, so `fs`/`f`/`S` can be piped in. Getting *into* the debugger the first time needs F12+D (`use_debugger` is a no-op). *Inferred:* that keypress is captured in the record file and replays automatically | **No.** Debugger `sc` calls a stub. The F12+S hotkey is not frame-exact |
| **WinUAE 6.0.3 release** (Windows, or Wine on macOS) | **Yes, GUI only.** Output panel → "Play recording" / "Re-recording enabled" | **Manual entry** (Shift+F12), then `S`. `use_debugger` is a no-op in the Windows build | **GUI only.** Debugger `sc`, or "Continuous screenshots" (one per frame) |
| **WinUAE master, native Unix/macOS port** (build from source, unreleased) | **Yes, GUI only** (Qt Output page). Seed with `rndseed`, or use the recorder, which stores its seed | **Yes.** `use_debugger=true` works (`debuggable()` returns 1). Stdin console needs a TTY. Better: the loopback **GDB server** with breakpoints, `m` reads and `monitor checkpoint save` | **Yes.** `monitor screenshot <path>` over GDB, or debugger `sc` |
| **vAmiga 4.5** (native macOS) | **No recorder.** A RetroShell script or RPC can inject joystick/keyboard/mouse input. `wait` counts emulated cycles, in whole seconds | **Yes.** `mem save bin <path> <addr> <count>` from a script, or over RPC/GDB after `break at` / `eof` | **Once per run.** `screenshot save` dumps raw RGBA to `/tmp` and **quits** |

## FS-UAE 3.0.5

### (a) Input record/replay: yes, undocumented

- `src/fs-uae/main.c:1313-1329`: if the config key `record` is set, FS-UAE logs "forcing deterministic mode", calls `fs_uae_enable_recording(record_file)` and `amiga_set_deterministic_mode()`. The installed 3.0.5 binary contains the strings `record`, `deterministic`, `record file specified: %s, forcing deterministic mode` and `Playing back recording`, so the feature is compiled in. The installed 3.2.35 binary contains the same strings.
- `src/fs-uae/recording.c` `fs_uae_enable_recording`: if the file doesn't exist it creates it and records. If it exists it plays back ("Playing back recording"). When playback reaches the end, it switches to recording ("End of playback", "Recording mode enabled"). New input during playback truncates the file and continues recording ("Truncating recording"). The file is written on exit (`main.c:752`, `fs_uae_write_recorded_session`).
- Format: a stream of 32-bit big-endian words, per emulated frame: a frame number (`0x80000000|frame`), an RNG checksum (`0x1xxxxxxx`) and a **24-bit memory checksum** (`0x08xxxxxx`), followed by input events stamped with scanline (`0x20000000|state<<16|event`) (`recording.c` `fs_uae_record_frame`, `fs_uae_record_input_event`). Playback injects events at the same frame and scanline (`main.c:312`, inside `input_handler_loop(line)`).
- The memory checksum is a 32-bit additive sum over chip RAM plus slow ("bogo") RAM (`src/memory.cpp:3345` `uae_get_memory_checksum`). During playback a mismatch shows "State checksum mismatch". Rand-checksum and frame-number mismatches invalidate the recording. This gives a free per-frame determinism check, and a weak per-frame RAM fingerprint.
- Deterministic mode fixes the Amiga RTC time to 0 (`src/od-fs/clock.cpp:21`), disables magic mouse (`src/od-fs/input.cpp:94`) and changes some filesystem metadata behaviour (`src/filesys.cpp`). The UAE RNG uses a seed that starts fixed and is reseeded from `vsync_counter + vpos` (`src/random.cpp`, comment: "implemented deterministic behavior for netplay … currently using fixed seed").
- **Cold boot:** the frame counter `g_fs_uae_frame` starts at 0 at power-on, and recording starts with the emulator, so a recording covers boot, the trackloader and gameplay. Floppy DMA is emulated in emulated time, so disk loading replays identically. The same mechanism carries netplay, which is FS-UAE's documented use of deterministic mode. Use `floppy_drive_speed = 100` for hardware-faithful timing. Save-state events and warp are deliberately left out of recordings (`recording.c` `filter_input_event`). When a state is saved, the recording up to that point is written next to the state as `*.fs-uae-recording` (`on_save_state_finished`).
- Status caveats: the 2.3.4 ChangeLog says "Initial code for input recording", and 2.7.8dev says "Fixed a crash when using (experimental and) unsupported re-recording" (`ChangeLog` in v3.1.66). The official option doc for `deterministic` says: "Can be useful to enable … for re-recording purposes" ([fs-uae.net/docs/options/deterministic](https://fs-uae.net/docs/options/deterministic/)). `record` itself is not documented on fs-uae.net. FS-UAE 4.0-dev (branch `recording`, 2021) rewrites this as `recording_file`/`recording_mode` and adds `record_movie` (PNG frames + PCM, commit `318dbff4` "Movie ouput (pngs + pcm)"). That branch was never released.
- There is no human-readable per-frame input log. The record file is the log. Decoding it is about 20 lines of Python, using the word tags above.

### (b) RAM dump: works through stdin, but the first entry into the debugger is manual

- Option `console_debugger = 1` is required. Official doc: "In order to be able to use F12+D to enter the (console) debugger, you need to have set this option first … This only works if you run FS-UAE from a terminal." ([fs-uae.net/docs/options/console-debugger](https://fs-uae.net/docs/options/console-debugger/)). Source: `src/fs-uae/input.c:436`.
- The debugger reads plain `fgets(stdin)` (`src/od-fs/uaemisc.cpp:112` `console_get`) with no TTY check, so a command file can be piped in: `fs-uae game.fs-uae < cmds.txt`.
- Useful commands (`src/debug.cpp` help text, lines 117-195): `S <file> <addr> <n>` "Save a block of Amiga memory". `fs <lines to wait> | <vpos> <hpos>` "Wait n scanlines/position": one PAL frame is 313 lines, so `fs 313` steps one frame. `f <address>` breakpoint, `w` memory watchpoints, `g` continue, `e` custom registers, `r` CPU registers, `q` quit. Each breakpoint hit returns to the prompt, which reads the next stdin line, so a script like `f 12345 / g / S chip.bin 0 80000 / g …` runs without help.
- **Entering the debugger automatically does not work in 3.0.5:** `uae_use_debugger` (passed through to UAE `use_debugger`) only takes effect `if (currprefs.start_debugger && debuggable ())` (`src/main.cpp:1187`), and FS-UAE's `debuggable()` returns 0 (`src/od-fs/stubs.cpp:190`). The same holds in v3.1.66 and the 4.0-dev branch. FS-UAE has no `debugging_trigger` option either.
- *Inferred workaround:* F12+D queues `INPUTEVENT_SPC_ENTERDEBUGGER` on the normal input queue (`input.c:439` → `libfsemu/src/emu/input.c:789`). That queue feeds `fs_uae_process_input_event`, which records every event except state save/restore and warp (`recording.c` `filter_input_event`). So pressing F12+D once while recording should put a "enter debugger at frame N, line L" event in the record file, and every playback would then stop there by itself, ready for the piped commands. Needs one empirical test. Fallback: send F12+D to the window with `osascript`/System Events (timing then doesn't matter, because a paused debugger doesn't change emulated state).
- Lua (`fs_uae_*`, `uae_read_u8` etc. in `src/luascript.cpp`, `src/fs-uae/luascript.c`) would allow per-frame memory reads, but it is `DIS_FEATURE([WITH_LUA] … [LUA scripting (unfinished)])`, off by default (`configure.ac:734`). The installed binary has no Lua symbols.

### (c) Screenshot: not frame-exact

- Debugger `sc` calls `screenshot(1,1)` (`src/debug.cpp:4865`), which FS-UAE stubs out (`src/od-fs/stubs.cpp:80`).
- The only working screenshot is the F12+S / `action_screenshot` hotkey on the render side (ChangeLog 2.1.28: "Can now bind keys to action_screenshot", `screenshots_output_dir`/`_prefix`/`_mask` options in `libfsemu/src/emu/render.c:507`). It captures whatever frame the host is presenting.
- Workaround: dump chip RAM plus custom registers (`e`) at the frame, then render bitplanes offline. For a parity harness this is better anyway, because it compares data rather than scaled pixels.

## WinUAE

### Released 6.0.3 (Windows; on this Mac only through Wine)

- **(a)** Input recorder in `inputrecord.cpp`. It is reached only from the GUI: **Output** panel, buttons "Play recording", "Re-recording enabled", "Save recording", "Automatic replay" (`od-win32/resources/winuae.rc:883-920`, handlers in `od-win32/win32gui.cpp` `IDC_STATEREC_*`). No command-line switch or config key loads a recording. The only related config key is `state_replay_autoplay` (`cfgfile.cpp:3715`).
  - From a cold boot: when recording starts before emulation, the file starts from reset. Started mid-run, it saves and links a `.uss` state first (`inprec_prepare_record`). Playback with no linked state forces `UAE_RESET` (`newcpu.cpp:6733-6736`).
  - The header stores the RNG seed, `vsync_counter` and `hsync_counter`, and the recorder disables the RTC (`cs_rtc = 0`) (`inputrecord.cpp:371` `inprec_open`). Events are stamped with hsync plus cycle offset, and debug records of CIA and CPU state are interleaved to catch desyncs (`INPREC_CIADEBUG`, `INPREC_CPUDEBUG`, `include/inputrecord.h`). Disk insert and remove are recorded events (`INPREC_DISKINSERT/REMOVE`), so the recording explicitly covers disk activity.
  - Outside the recorder, hard-boot randomness is seeded from the clock unless `rndseed=<n>` is set (`main.cpp:110` `uaerandomizeseed`, `cfgfile.cpp:6179`).
  - Old developer guidance: the recording and playback config must be identical ([EAB thread, 2006](https://eab.abime.net/showthread.php?t=24522), Toni Wilen).
- **(b)** Same UAE debugger (`debug.cpp` help: `S <file> <addr> <n>`, `fs`, `f`, `w`, plus `L` load, `W` write). Entry is through Shift+F12 (`od-win32/keyboard_win32.cpp:158`). `use_debugger` is dead, because `debuggable()` returns 0 in `od-win32/win32.cpp:3780`, and was already 0 in 6.0.3. On Windows the console reads `getwc(stdin)` only in "real console" mode (`od-win32/writelog.cpp:494`).
- **(c)** Debugger `sc` takes a real screenshot (`debug.cpp:7456`). The GUI checkbox "Continuous screenshots" (`IDC_SCREENSHOT_AUTO`, `screenshot_multi = -1`) saves one screenshot per emulated frame from the frame hook (`od-win32/avioutput.cpp:1833`). Output format can be switched with the `-screenshotbmp` / `-screenshotiff` switches.
- **Cost on macOS:** WinUAE releases are x86/x64 Windows binaries, so this Mac would run them under Wine (installed) plus Rosetta 2. WinUAE has a `-winekeyboard` switch (`od-win32/win32.cpp:6797`), which suggests it gets used under Wine. A500 cycle-exact load is light, but you take on Wine maintenance, Windows path quirks, a Win32 console whose stdin may not behave like a pipe, and every key feature here (recorder, continuous screenshots) is GUI-only. Not tested here. A Windows VM costs more again and gains nothing for this use.

### Master: native Unix/macOS port plus GDB server (unreleased)

- `README_unix.md` (first commit 2026-06-04, Stefan Reinauer): "an early macOS/Linux port of the WinUAE source tree", built with CMake as target `winuae_unix`, SDL3 plus an optional Qt UI, ARM64 JIT on macOS. Its Qt Output page "can play, start/stop, and save core input re-recordings". Recording is still GUI-only (`od-unix/qt/launcher_bridge.cpp:462-475`). Packaging and full UI parity are listed as incomplete.
- `use_debugger` works here: `od-unix/graphics.cpp:503` `int debuggable(void) { return 1; }`. The stdin console requires `isatty(STDIN_FILENO)` (`od-unix/logging.cpp:98`), so piping needs a pty wrapper (`script`, `expect`).
- **GDB server** (PRs #532/#535, merged 2026-10-13/14, in no release): `debugging_features=gdbserver`, `gdb_port=<n>` (default 2345), loopback only. It is unavailable with `cpu_threaded=true` (`gdb_server.cpp:136-145`, `cfgfile.cpp:259-262, 3894, 9096`). It is compiled in for Unix (`od-unix/sysconfig.h:46`) and Windows (`od-win32/sysconfig.h:39`). Standard RSP gives breakpoints, `m` memory reads and stepping. `monitor` commands (`gdb_monitor.cpp:214` capability list) include:
  - `screenshot <path>`: flushes the line queue, then `screenshot_save` (`gdb_monitor.cpp:174`). This gives (c) at an exact stop point.
  - `checkpoint save|restore <path>`: a state file (`gdb_monitor.cpp:525`).
  - `input sequence <hex words…>`: up to 256 steps of keyboard/joystick/mouse events with **frame** delays, up to 3600 frames total (`include/gdb_input.h`, `gdb_monitor.cpp:754`). This is scripted input, not a recorder. It is refused while the inprec recorder is active.
  - `condition`, `watch`, `dma-watch`, `history`, `tasks`, `segments`, `process-break`.
- So WinUAE master is the only candidate that covers (a) (scripted, frame-delayed input), (b) and (c) through one socket API. The price: build from source on macOS (CMake, SDL3, optional Qt), an "early" port, and a GDB monitor that is two weeks old.

## vAmiga

- **(a)** No input recorder or replay file anywhere in `Core/` (no inputrec/playback code; `ChangeRecorder.h` is unrelated). Input can be scripted in RetroShell (`Core/Misc/RetroShell/CommanderConsole.cpp`): `keyboard press <keycode>`, `joystick[n] press/unpress/pull left|right|up|down/release x|y`, `mouse[n] press left|middle|right`, `df[n] insert`. Timing comes from `wait <seconds>` (`Console.cpp:1190`), which schedules an Agnus event `SEC(n)` = n×28,000,000 master cycles (`RetroShell.cpp:36`, `Infrastructure/Macros.h:181`). That makes it emulated time and deterministic, but `parseNum` takes integers, so the resolution is 1 s (50 frames).
  - Determinism: RAM init `RANDOMIZED` uses `srand(0)` (`Components/Memory/Memory.cpp:640`). The default is a floating-bus pattern (`Defaults.cpp:144`). The RTC reads host `time()` (`Components/RTC/RTC.cpp:142`), so disable the RTC for A500 runs.
- **(b)** `mem save bin <path> <address> <count>` (`CommanderConsole.cpp`, around line 393). Debugger console: `eof` "Complete the current frame" (`DebuggerConsole.cpp:193`, sets `eofTrap`, `AgnusDebugger.cpp:58`), `break at`, `watch at`, `catch`. A script only resumes on its `wait` wakeup, so stopping at a breakpoint and then dumping needs an external driver. Remote servers do that: RSH (TCP 8081), **JSON-RPC** `{"method":"retroshell","params":"<command>"}` (TCP 8082, `RpcServer.cpp:132`), GDB (TCP 8083), all off by default (`Defaults.cpp:222-234`), enabled through `server rpc …` options. A Python loop of `pause` → input → `eof` → `mem save bin` would be frame-exact.
- **(c)** `screenshot save <name>` "Saves a screenshot and exits the emulator" (`CommanderConsole.cpp:243`). It writes the raw visible texture to `/tmp/<name>.raw` and posts `Msg::ABORT` (`Misc/RegressionTester/RegressionTester.cpp:65-83`). One screenshot per run, raw RGBA, used by the vAmigaTS regression suite (example: [vAmigaTS `CPU/CpuCol/cpucol/cpucol.retrosh`](https://github.com/dirkwhoffmann/vAmigaTS/blob/master/CPU/CpuCol/cpucol/cpucol.retrosh): `regression setup A500_ECS_1MB /tmp/kick13.rom` / `regression run x.adf` / `wait 9 seconds` / `screenshot save …`). `regression setup` needs a writable `/tmp`, powers off, loads the ROM, fixes the palette and turns on warp (`RegressionTester.cpp` `prepare`). Video recording exists but goes through ffmpeg.
- Automation: the GUI app turns each `-arg` on its command line into a RetroShell line (`GUI/MyController.swift:254`). `.retrosh` files can be opened. The headless runner `VAHeadless [-fsdvm] [<script>]` (`Core/Headless.cpp:28`, CMake target `Core/CMakeLists.txt:32`) is **not** in the release zip (v4.5 assets: `vAmiga.app.zip` only), so it has to be built.
- The developer says the RetroShell syntax is not yet stable or documented: "press TAB twice" ([VirtualC64 discussion #665](https://github.com/dirkwhoffmann/virtualc64/discussions/665)).

## Other notes

- **Per-frame input log:** FS-UAE's record file (frame/line/event, plus a memory checksum per frame). WinUAE `.inp` (hsync/cycle-stamped, plus CIA/CPU debug records) and the debugger `dj` "joystick/mouse input debugging". vAmiga has none.
- **`S` save-memory command:** FS-UAE and WinUAE (identical UAE debugger syntax). vAmiga's equivalent is `mem save bin`.
- **Scripting:** FS-UAE Lua is compiled out. WinUAE has the GDB RSP plus `monitor` (master). vAmiga has RetroShell scripts plus RPC/GDB.
- **Recording across disk loading:** FS-UAE and WinUAE recordings are stamped in emulated time (frame/scanline, or hsync/cycle) and drive DMA is emulated, so trackloading replays exactly. WinUAE also records disk insert/eject. vAmiga scripts use emulated-time `wait`, which behaves the same way.

## Recommendation

Use **FS-UAE 3.2.35**, which is already installed (Homebrew), as the reference emulator. Nothing in this setup needs a new tool:

1. Record a session once with `record = rodland.rec` (deterministic mode comes with it). Its per-frame memory checksum is a free determinism check on every replay.
2. For dumps, run from a terminal with `console_debugger = 1` and pipe a command file of `fs 313` / `f <addr>` / `S chipNNNN.bin 0 80000` / `S slowNNNN.bin c00000 80000` / `e` / `g`. Get into the debugger by pressing F12+D once while recording (*inferred* to replay; verify), or by sending the key with `osascript`.
3. Skip emulator screenshots and render frames from the dumped chip RAM and registers.
4. First test: two replays must produce byte-identical dumps.

If step 2's debugger entry won't replay, or a socket API turns out to be needed, the fallback is **WinUAE master's native macOS build** with the GDB server (breakpoints, memory reads, `monitor screenshot`, frame-delayed `input sequence`). It is the only option with all three capabilities, but it means a source build of an early port. Don't use Wine-hosted WinUAE: its useful features are GUI-only. vAmiga is usable but has no recorder, and it quits on its one screenshot.

## Note on the sibling file

`research/04-emulator-determinism.md` in this directory (another agent's write-up) says `uae_use_debugger = 1` stops FS-UAE before the first instruction. The source contradicts this: `src/main.cpp:1187` gates on `debuggable()`, which `src/od-fs/stubs.cpp:190` hard-codes to 0 (also in v3.1.66 and 4.0-dev). The two files agree on everything else checked here: `record`, the `sc` stub, WinUAE `rndseed`, GDB monitor `screenshot`, and vAmiga's quitting `screenshot save`.
