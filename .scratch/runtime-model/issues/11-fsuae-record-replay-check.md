Type: task
Status: resolved
Blocked by: 

## Question

Does FS-UAE 3.2.35's `record = <file>` option give identical runs? Boot Rodland with a record file and press F12+D once to enter the debugger. Then replay it twice, piping `f`/`S` commands through stdin, and diff the two RAM dumps. Record: whether the F12+D press replays from the record file by itself, whether the dumps match, and the exact command line that worked. This is HITL: a human presses the keys, and the agent writes the checklist and does the diffing.

## Answer

Run on 2026-10-31 with FS-UAE 3.2.35 (Homebrew, arm64) and `emu/rodland.fs-uae`. Files are in `work/rec/`, which is gitignored.

- **The debugger entry replays by itself.** It is stored as input event 290 at frame 2134. Both replays stopped there with no key pressed and ran the piped commands.
- **The dumps match.** Two replays gave byte-identical chip (`0`–`80000`) and slow (`C00000`–`C80000`) dumps at debugger entry, and again after 50 `VblHandler` hits (vsync counter 2135 → 2184, 87 chip bytes changed in that time). Neither replay logged a "State checksum mismatch", "Rand checksum mismatch" or "Truncating recording".

The commands that worked, run from the repo root:

```sh
# Record once. Boot, click through the cracktro, then press left Cmd+D once.
# The debugger reads `q` from stdin and quits, which writes the file.
printf 'q\n' > work/rec/record.cmds
fs-uae emu/rodland.fs-uae --record="$PWD/work/rec/rodland.rec" < work/rec/record.cmds

# Replay. Use a fresh copy each time: FS-UAE appends to the file on exit.
cp work/rec/rodland.rec work/rec/a.rec
fs-uae emu/rodland.fs-uae --record="$PWD/work/rec/a.rec" \
  --initial_input_grab=0 --automatic_input_grab=0 < work/rec/a.cmds
```

`a.cmds`: `S work/rec/a_chip0.bin 0 80000`, `S work/rec/a_slow0.bin c00000 80000`, `f bd08`, 50 × `g`, then the same two `S` lines to `*_chip1`/`*_slow1`, then `q`.

Things that differ from the research ([04](04-emulator-determinism.md)):

- **The hotkey modifier is left Cmd**, not F12 or F11 (log: "Using default modifier key LSUPER"). F11+D goes to the Amiga as ordinary keystrokes.
- **Live host input during playback ruins the replay.** Mouse motion over the window truncates the recording and switches to live recording. Replay with `initial_input_grab=0` and `automatic_input_grab=0`, and don't touch the mouse or keyboard. The recording itself contains mouse events (the click that skips the cracktro), and that is fine.
- **`fs <lines>` doesn't wait in this core** (it is derived from WinUAE 3300b2): `fs 3d22` stepped one instruction. To step frames, put a breakpoint on `VblHandler` (`f bd08`) and send one `g` per frame.
- The debugger's number arguments are hex.
