# FS-UAE capture driver

Status: resolved
Blocked by: 03

Spec: [Port loop and verification harness](../spec.md), § Capture driver, user stories 1–25. Tickets [05](../../runtime-model/issues/05-reference-emulator-and-log.md), [11](../../runtime-model/issues/11-fsuae-record-replay-check.md).

## What to build

A C executable in the repo's build, run through a `mise` task, that takes a `.rec`, a run name and a last frame.

- **Launch:** copy the `.rec` fresh for each pass; start FS-UAE 3.2.35 with `emu/rodland.fs-uae`, `--record=<copy>`, `--initial_input_grab=0` and `--automatic_input_grab=0`; drive the debugger interactively over stdin/stdout. Debugger numbers are hex.
- **Breakpoints:** `$BD08` (frame count, the interrupted PC from the stack, the JoyPort bytes), `$BD44` (overrun), and `DiskIo` entry and return (find out how to catch the return; a temporary breakpoint on the return address is the likely way). Step frames with `f bd08` plus one `g` each.
- **Key codes:** find in Ghidra where the level-2 handler has the decoded key code, name it, and note it in `re/notes.md`.
- **Pass 1:** write the input log, `trace.txt` (using ticket 03's settled rule) and tier 1. **Pass 2:** take tier 2 dumps at the first settled frame at or after each 50-frame mark and after each `DiskIo` return, plus `chip_0.bin`. Pack `vars.bin` after capture. Also dump slow RAM at the first and last frames, as `slow_first.bin` and `slow_last.bin` in the run's directory. Keep both: `parity` compares them and fails if they differ (ticket 06).
- **Refusal:** refuse a recording that entered the debugger after `$BD08` was installed.

## Acceptance

- Run against `work/rec/rodland.rec` (an agent can do this unattended, as in ticket 12): the driver refuses it as entered too late. With a debug flag that accepts a late start, it produces a log and trace for a short stretch, and two runs give identical output.
- The full check on a proper master recording is ticket 09.

## Comments

Built as `build/rodland-capture` (`tools/capture.c`, with the bookkeeping in `src/capture.c` and its unit test in `tests/test_capture.c`). Run it as `mise run capture [--late] <rec> <run> <last vsync>`. It writes `work/ref/<run>/input.log` plus the trace. Pass 2 also checks that it saw pass 1's frames, PCs and loads. The findings are in `re/notes.md` (§ Keyboard, § Capture driver): keys are read at `KeyDecoded` (`$B908`, `d0.b`); the overrun bit is read at `$BD4A`, because the debugger can't read `INTREQR`; `DiskIo`'s return is caught with a toggled breakpoint on the return address; and `--record` needs an absolute path.

Verified on 2026-11-01 against `work/rec/rodland.rec` with FS-UAE 3.2.35:
- Without `--late`, the driver refuses the recording (vector `$6C` is already `$BD08` at debugger entry) and exits 1.
- `--late … 2235`: 100 frames, 1 settled, 2 tier 2 dumps. Two runs (`late_a`, `late_b`) gave byte-identical `input.log`, `trace.txt`, `vars.bin`, `chip_*.bin` and slow dumps. `parity` reads the result and stops at the first untranslated resume point, as expected.
- `--late … 5134`: 2999 frames, 81 settled, 11 `L` lines, 8 overrun bits, 38 tier 2 dumps. Slow RAM is unchanged between the first and last frames.

Not exercised: key codes, because the recording has no key presses. Ticket 09's master run will cover them.
