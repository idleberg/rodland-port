# Spec: port loop and verification harness

Status: ready-for-agent

Source: the resolved [runtime-model map](../runtime-model/map.md). Every decision below traces to one of its tickets (02, 05, 08, 10, 11, 12, 13), to ADRs 0001–0007, or to the scoping check made while writing this spec.

## Problem Statement

Phase 4 is meant to be a loop: translate one 68000 routine into C, check it, move on. Today nothing makes that loop possible. No game core runs a frame, nothing records what the original game saw and did frame by frame, and nothing tells the developer whether a translated routine matches the original, or where the first divergence is when it doesn't. Every runtime-model decision has been made, but it all exists only as prose in tickets. Without a harness, every translated routine is unverified until someone plays the game to that point in an emulator and eyeballs it. Parity (ADR 0001) is the project's only objective check, and right now it can't be measured.

## Solution

Build the skeleton the port loop runs on, and the tools that check it:

- A **game core** that holds the flat 512 KB RAM, runs the original's cooperative task scheduler as native coroutines, and advances one **frame** per step. It replaces only the hardware seams decided on the map (`DiskIo`, `ReadJoysticks`, the VBL overrun read, `BBUSY` spins, `INTENA` writes), and it gives Paula writes to a register sink. Untranslated routines are simply absent. The core can still step, and parity tells you what's missing.
- A **capture driver** that replays a master FS-UAE recording and writes the **input log** (what the port consumes) and the **reference trace** (what only parity uses), in two passes.
- A **`parity` runner** that starts the core from the reference frame-0 dump, steps the input log, compares RAM against the trace minus the **parity mask** on **settled frames**, and stops at the first difference with a symbol-named report and a coverage line.
- A **Musashi differential harness** that runs an original routine and its C translation on the same RAM state and compares RAM, plus the ordered Paula write log for audio routines.

The developer's loop becomes: translate a routine, run its Musashi test, run `parity` on a reference run, read the first named difference, fix it, repeat.

## User Stories

### Recording a reference run

1. As the developer, I want to record a master run as an FS-UAE `.rec` file plus the config and the ADF's SHA-256, so that a reference run can be reproduced exactly.
2. As the developer, I want a checklist that tells me to press left Cmd+D before the game installs its VBL handler, so that frame 0 is inside the recording.
3. As the developer, I want the capture driver to fail with a clear message if the recording entered the debugger after `$BD08` was installed, so that I don't capture a run that's missing frame 0.
4. As the developer, I want the capture driver to run as a `mise` task, so that capturing is one command like every other tool here.
5. As the developer, I want the capture driver to be a C program in the repo's own build, so that the project stays Python-free.
6. As the developer, I want the capture driver to start FS-UAE with input grab off, so that host input can't truncate the replay.
7. As the developer, I want the capture driver to drive FS-UAE's debugger over stdin and parse breakpoint hits and memory reads from stdout, so that it doesn't depend on pre-written command files that break when a breakpoint hit consumes a `g`.
8. As the developer, I want the capture to stop at the recording's last frame, taken from the record run's vsync counter, so that it never runs into live input.
9. As the developer, I want each capture to work from a fresh copy of the `.rec` file, so that FS-UAE appending to it on exit can't corrupt the master.

### The input log

10. As the developer, I want frame 0 to be the first `VblHandler` entry, not an FS-UAE vsync count, so that frame numbers mean the same thing in the emulator and in the port.
11. As the developer, I want each frame's `JoyPort1` and `JoyPort0` bytes in the log, so that the port's `ReadJoysticks` replacement writes exactly what the original read.
12. As the developer, I want each frame's raw key codes in the log, as the level-2 handler decoded them, so that pause and the other key commands replay.
13. As the developer, I want each frame's overrun bit (`INTREQR` VERTB at `$BD44`) in the log, so that `FrameSkip` matches the original.
14. As the developer, I want one `L` line per `DiskIo` call with the number of VBLs it took, so that loads take the same number of frames in the port as on the reference.
15. As the developer, I want the log to be line-oriented hex text with a header naming the ADF SHA-256, the FS-UAE version and the `.rec` name, so that I can read it, diff it, and tell which disk and run it belongs to.
16. As the developer, I want input logs committed as test fixtures, so that parity runs are reproducible from the repo plus my own disk and local reference data.
17. As the developer, I want the port to reject a log whose ADF hash doesn't match the loaded disk, so that I never chase a parity failure caused by the wrong disk.
18. As the developer, I want a malformed log to fail with the line number and reason, so that a broken fixture is obvious.

### The reference trace

19. As the developer, I want the trace to record the interrupted PC and a settled flag for every frame, so that parity knows which frames to compare.
20. As the developer, I want a frame to count as settled only when the interrupted PC is inside `Yield`, `MainLoop` or `RunTaskList*`, so that I never compare in the middle of a computation.
21. As the developer, I want tier 1 (`Vars` through the demo buffers, `$1F488`..`$23000`) captured every frame and packed into one file at a fixed stride, so that cheap comparisons run every settled frame.
22. As the developer, I want tier 2 (full chip RAM) captured at the first settled frame at or after each 50-frame mark and after each `DiskIo` return, so that heap and display state get checked without dumping 512 KB every frame.
23. As the developer, I want tier 2 frames chosen from the first pass's settled flags and captured in a second pass, so that full dumps are only taken where they can be compared.
24. As the developer, I want the trace stored under `work/ref/<run>/`, so that reference dumps never enter git (ADR 0002).
25. As the developer, I want each reference run to check that slow RAM is the same at its first and last frames, and to fail loudly otherwise, so that the "no slow RAM" assumption is enforced rather than hoped for.

### Stepping the game core

26. As the developer, I want game state in a flat 512 KB array at the original addresses with big-endian accessors, so that translated code reads like the original and parity is a `memcmp` (ADR 0003).
27. As the developer, I want each task to be a native coroutine with its own stack, switched at `Yield`, `WaitTicks`, `SpawnTask*` and `TaskExit`, so that translated routines keep their original shape (ADR 0006).
28. As the developer, I want task blocks, links, priorities and the allocator kept in flat RAM, so that heap history and list order match the original.
29. As the developer, I want one frame step to deliver that frame's key events to the level-2 handler, run `VblHandler`, run main-list passes until a pass yields at the same sites as the pass before (with a cap), then present, so that frame N in the port is frame N on the reference.
30. As the developer, I want the main-list loop to report when it hits its cap, so that a polling loop that never settles shows up and gets its documented exception.
31. As the developer, I want `ReadJoysticks` replaced by "write the logged bytes", and paused frames to ignore them (pause skips `ReadJoysticks`, `TickCount` and the whole VBL task pass, music included), so that input goes through the same RAM the game reads.
32. As the developer, I want `DiskIo` replaced by a plain sector copy from the ADF that repeats the original's RAM side effects and returns 0, so that everything above it runs 1:1.
33. As the developer, I want `DiskIo` to run the logged number of frame steps (VBL handler only, main list blocked) before returning, so that VBL tasks and the music keep ticking for exactly as long as on the reference.
34. As the player (later), I want loads without a log to take a nominal duration of about 10 frames per track read plus 1 per track stepped, never 0, so that the anti-tamper checksum and loading-screen music behave as on the original.
35. As the developer, I want a `DiskIo` write to be a no-op that returns success, so that the user's ADF is never modified.
36. As the developer, I want all 45 runtime packs unpacked, size-checked against `PackTable` and hashed at startup, so that a runtime read can't fail and any failure later is fatal.
37. As the developer, I want `BBUSY` spins to return at once and `INTENA` writes to be no-ops while `IntsOffNest` stays in RAM, so that blits are synchronous and the nesting counter still matches.
38. As the developer, I want the overrun bit read from the log at `$BD44`, and 0 in live play, so that `FrameSkip` is an input, not a timing accident.
39. As the developer, I want Paula writes to go to a register sink from the start, so that music and SFX code is ported with the scheduler and nothing is stubbed (ADR 0007).
40. As the developer, I want the Copylock key derived from the main image (`NOT $51C4631C`) and seeded at `$60`, `$3A6A` and `SavedVec60`, so that the three checksums run 1:1 and nothing is masked for copy protection.
41. As the developer, I want a routine that hasn't been translated yet to be visibly absent (a named trap or report when reached), so that I know what to translate next instead of getting silent garbage.

### Running parity

42. As the developer, I want to run `parity <log> <refdir>`, so that one command checks the port against one reference run.
43. As the developer, I want parity to start the core from the reference frame-0 chip dump, so that parity doesn't depend on the boot path being translated.
44. As the developer, I want parity to compare tier 1 on every settled frame and tier 2 on every captured frame, both minus the parity mask, so that it covers what the trace holds.
45. As the developer, I want the parity mask to cover `+$E..+$111` of every live task block, found by walking the task lists, so that native stacks never cause false differences.
46. As the developer, I want the supervisor stack below `$3632(a6)` masked, so that interrupt frames never cause false differences.
47. As the developer, I want the `$3300`-byte track buffer masked from the first load until the allocator hands out a block that overlaps it, so that stale MFM data never causes false differences.
48. As the developer, I want parity to stop at the first frame with any unmasked difference, with no tolerances, so that errors are found where they start.
49. As the developer, I want the report to merge differing bytes into runs named by `re/symbols.txt` symbol plus offset, with expected and actual bytes, so that I can tell at a glance which variable diverged.
50. As the developer, I want the report to name the frame, its tier and the last good tier-2 frame, so that I know which window to re-capture with full dumps when I need to narrow it down.
51. As the developer, I want every run to print a coverage line (frames compared out of total, longest unsettled gap) and warn when a gap is above 500 frames, so that I can see how much of a run parity actually checked.
52. As the developer, I want `parity` to exit non-zero on any difference or harness error, so that it can run in CI or scripts.
53. As the developer, I want a separate boot-path check that compares the port's own boot (ADF to frame 0) against the frame-0 dump minus a residue mask that includes `$3E6C`..`$3E75`, so that the boot path gets checked too once it's translated.
54. As the developer, I want attract demo runs to work as ordinary reference runs with no player input, so that I get an input-free parity target for free.

### Per-routine differential tests

55. As the developer, I want to run an original routine from the main image on Musashi and its C translation on the same RAM state, then compare RAM, so that each translation is checked in seconds (ADR 0005).
56. As the developer, I want to set up a routine's input registers and RAM from a reference dump or a hand-built state, so that I can test routines that need real game state.
57. As the developer, I want task code tested from one `Yield` to the next on both sides, then compared with the task-stack mask, so that coroutine routines are testable too.
58. As the developer, I want audio routines' tests to also compare the ordered log of Paula register writes, so that driver translations are checked beyond RAM.
59. As the developer, I want the Musashi side to trap reads and writes of custom-chip and CIA registers into the same seams the port uses, so that both sides see the same hardware.
60. As the developer, I want differential tests to skip, not fail, when `out/main.bin` or the reference dumps are absent, so that a fresh clone without game data still passes the test suite.
61. As the developer, I want a failing differential test to report differences using the same symbol-named runs as parity, so that both tools speak the same language.
62. As the developer, I want Musashi only in the test and parity targets and never linked into the port, so that the shipped program stays a pure translation.

### Paula sink

63. As the developer, I want the Paula sink to keep per-channel `LC`/`LEN`/`PER`/`VOL` and `DMACON` enable bits, latching `LC`/`LEN` at DMA start and reloading at loop end, so that the mixer can be added later without changing it.
64. As the developer, I want audio `INTENA`/`INTREQ` writes accepted and ignored, so that the driver runs as written.
65. As the developer, I want unit tests for the sink's latch, loop-reload and DMA-off behaviour, so that the model is trusted before a mixer reads it.

## Implementation Decisions

### Modules

- **Game core library** (new): flat RAM, big-endian accessors, the coroutine scheduler, the frame step, the hardware seams, the Paula sink and startup checks. Linked by the port executable (later), `parity` and the Musashi tests. It reuses the existing disk library for ADF reading and `disk_unpack`.
  - Interface, deliberately small: load ADF and verify it is a supported release; seed RAM (from a frame-0 dump, or later from the boot path); attach an input source (log reader, or live input later); `step()` one frame; read-only access to RAM and the Paula register state.
  - The input source is the only seam between the core and the log. It answers per frame: JoyPort bytes, key codes, overrun bit; and per `DiskIo` call: VBL count. A live-input source (nominal load durations, overrun 0) comes with the playable port, behind the same interface.
- **Coroutines:** one internal primitive, "native stack per task, switch". It must build on macOS arm64 and on MSVC x64. The ADRs don't choose the implementation. Use a pinned single-header library through FetchContent, or hand-written switch code per platform. Nothing outside the scheduler may see it.
- **Scheduler:** `Yield`, `WaitTicks`, `WaitFrame`, `WaitTicksAbortable`, `SpawnTaskMain`, `SpawnTaskVbl`, `SpawnTaskVblRetry`, `TaskExit`, `RunTaskListMain`, `RunTaskListVbl`, translated 1:1 with task blocks in flat RAM (`$116` bytes; `+0` next, `+4` prev, `+$E` saved sp, stack top `+$112`, priority `+$112`, size `+$114`). The saved-`sp` field is written with a value of the port's choosing; it is masked.
- **Frame step:** key events → level-2 handler; `VblHandler` (`VblKeyCommands`, `VblTick` unless paused, `RunTaskListVbl`, the overrun/`FrameSkip` logic using the logged bit); then main-list passes until two consecutive passes yield at the same set of sites, with a cap (cap hit = reported, not fatal); then present (a no-op in this spec). Parity compares at step start, which corresponds to the reference dump at `VblHandler` entry.
- **Untranslated routines:** a routine the core reaches but doesn't have yet is a named fatal stop ("untranslated: `<symbol>` at `$addr`"). `parity` reports it like a difference, so the next routine to translate is always named.
- **Hardware seams:**
  - `DiskIo` (`$E934`): copy `d2*512` bytes from ADF offset `d1*512` to `a0`; reproduce the original's RAM writes (including the per-drive head-position cache at `$6A(a6)`; the full list comes from reading `DiskIo` in Ghidra and goes in `re/notes.md`); `d0 = 0`; write flag (`d3` low byte = 1) is a successful no-op. Before returning, run the VBL-only frame steps: the logged count, or the nominal duration without a log.
  - `ReadJoysticks` (`$B828`): write the input source's `JoyPort1`/`JoyPort0` bytes.
  - `$BD44` overrun read: the input source's bit.
  - `BlitStart` / `LoaderBlitWait` `BBUSY` spins: return at once.
  - `INTENA` writes: no-op. `IntsOffNest` stays in RAM.
- **Startup checks:** the main image and the 45 unpacked runtime packs must match the supported release's SHA-256 hashes, and each pack must unpack to its `PackTable` size or 2 bytes more. The packs have no CRC and most single-byte corruptions still unpack to the right size, so the size check alone isn't enough. Any failure rejects the disk. After startup, a failed read is fatal and `DiskReadRetry` never loops.
- **Copylock:** the key is derived as `NOT $51C4631C` from the main image and seeded at `$60`, `$3A6A` and `SavedVec60`. The `TaskMusic` sum, the `$4F10` key check and the `$4EE4` sum are translated 1:1 when their routines are. None of this is masked.
- **Paula sink:** the register model from ADR 0007, no mixer. It also records an ordered write log, used by the Musashi tests.

### Input log format (from ticket 05)

- Line-oriented hex text. Header: ADF SHA-256, FS-UAE version, `.rec` name.
- `F <frame> <joy1> <joy0> <ovr> [<key>…]`: one per frame, from frame 0.
- `L <frame> <vbls> [<busy>]`: one per `DiskIo` call, `vbls` = `VblHandler` entries between `DiskIo` entry and return. `busy` (added in port-routines ticket 01) = `VblHandler` entries after the return until the next settled frame, while the main list is still computing (Unpack, bank setup); left out when 0 or when another load comes first. The port's `DiskIo` runs all of them, after first waiting for the logged entry frame if it got there early.
- A key event belongs to the frame whose `VblHandler` entry comes next. No compression.
- Committed as a test fixture. The port only reads logs. A live-play log writer comes later, behind a flag.

### Reference trace format (from ticket 13)

- `work/ref/<run>/trace.txt`: hex lines of frame, interrupted PC, settled flag.
- `work/ref/<run>/vars.bin`: tier 1 (`$1F488`..`$23000`, `$3B78` bytes) per frame at a fixed stride, packed from FS-UAE's per-dump files after capture.
- `work/ref/<run>/chip_<frame>.bin`: tier 2 full chip (`$0`..`$80000`), including frame 0.
- Slow RAM first/last dumps, kept only long enough for the equality check.

### Capture driver

- A C executable in the repo's build, run as a `mise` task, taking the `.rec`, the run name and the last frame. It spawns FS-UAE 3.2.35 with `emu/rodland.fs-uae`, `--record=<fresh copy>`, `--initial_input_grab=0` and `--automatic_input_grab=0`. It writes debugger commands to stdin interactively as it parses stdout. Debugger number arguments are hex.
- Breakpoints: `$BD08` (count frames; read the interrupted PC from the stack: at entry `A7` points at the SR word, then the PC long; read the JoyPort bytes), `$BD44` (overrun bit), `DiskIo` entry and its return (most likely a temporary breakpoint on the return address read at entry; confirming this is part of the work). Frame stepping is `f bd08` plus one `g` per frame, because `fs` doesn't wait in this core.
- The key-code capture point inside the level-2 handler is still open (ticket 05, "left to the spec"). Find it in Ghidra, name it in `re/symbols.txt`, and note it in `re/notes.md` as part of this work.
- Pass 1 writes the input log, `trace.txt` and the tier 1 dumps. Pass 2 replays again and dumps tier 2 at the frames chosen from pass 1. Replays are byte-identical (ticket 11), so the two passes line up.
- Refuse a run where frame 0 (the first `$BD08` hit) isn't reached after debugger entry, that is, where `$BD08` was already installed when the debugger was entered.

### Parity runner

- A separate `parity <log> <refdir>` executable next to the tests, linking the game core and the trace reader. It never ships.
- Mask, computed per compared frame: live task blocks' `+$E..+$111` (walk `TaskListMain`, `TaskListVbl`, `TaskList3` in the port's RAM); the supervisor stack below `$3632(a6)` down to the lowest supervisor `sp` (`$22A90`, measured in master1); the track buffer from its first allocation until an allocator hook sees a block overlapping it; `VblRegSave` (`$208E0`..`$20917`, `$1458(a6)`), where `VblHandler` saves the interrupted registers, which the port doesn't have.
- Report: frame, tier, last good tier-2 frame, then runs of differing bytes as `Symbol+off: expected … actual …`, using `re/symbols.txt` (the nearest preceding symbol). Stops at the first differing frame. Always ends with the coverage line. Exit codes: 0 parity, 1 difference or untranslated stop, 2 harness error (bad log, missing trace, ADF hash mismatch).
- **Boot-path check:** a separate mode that compares the core's own boot (ADF → first `VblHandler` entry) with `chip_0.bin` minus a residue mask. The mask starts with `$3E6C`..`$3E75`, and the rest is found by inspection. It is expected to fail until the boot path is translated, and is reported as such.

### Musashi differential harness

- Musashi comes in through FetchContent, pinned to an exact tag, and links only into test and parity targets.
- A harness API used by test files: load `out/main.bin` at `$100` (or a chip dump) into both RAMs; set registers; run the original from an entry address until `rts` back to a sentinel, or for task code until the next `Yield`; run the C translation on the core's RAM; compare RAM with the same mask and report code as parity; for audio routines, also compare the Paula write logs.
- Custom-chip and CIA accesses on the Musashi side go through the same seams as the core: Paula writes to a sink instance, `INTENA` no-op, `DMACONR` `BBUSY` reads 0. Unexpected hardware access is a test failure that names the address.

### Startup state for parity

- Parity starts from the reference `chip_0.bin` (local, under `work/`, allowed by ADR 0002). The coroutine stacks for tasks that are live in the dump are rebuilt by starting each task's translated code at its resume point. How a task's resume point is recovered from the dump (the saved `sp` and return address in its block) is the hardest open part of this spec. Expect a small table mapping original resume addresses to C resume points, filled as tasks are translated.

## Testing Decisions

- **What a good test is here:** it checks external behaviour at a seam: bytes in RAM, Paula writes, the parity report and its exit code. It never checks how the core is built inside. Tests that need game bytes skip when `out/`, the ADF or `work/ref/` is missing, the same way `test_disk` skips without the fixture ADF.
- **Seam 1, the `parity` runner (main seam):**
  - Synthetic fixtures that hold no game bytes: a tiny hand-written input log and a generated reference dir (a zeroed RAM image plus planted values, a trace with settled and unsettled frames). They check the log parser (good, malformed, wrong hash), the settled-frame selection, both tiers, each mask rule (a planted difference inside a task block's stack is ignored, one at `+$D` is reported), the symbol-named report, first-difference stop, coverage line and exit codes.
  - Real runs: `parity` on the committed log of the first master run against the local `work/ref/<run>/`, skipped when absent. This test is expected to fail until routines are translated. It tracks progress (frames reached before the first difference) and isn't a gate.
- **Seam 2, the Musashi harness (per-routine seam):**
  - The harness's self-test runs a small original routine that is pure and well understood (for example `RandomNext` at `$4A5E`) against its translation, plus one scheduler routine from `Yield` to `Yield`, to show both modes work.
  - Every later translated routine gets one differential test of this kind. That is the port loop's unit of work, not part of this spec.
- **Paula sink unit tests:** latch at DMA start, reload at loop end, DMA off stops the channel, audio interrupt writes ignored. These need no game data.
- **Capture driver:** checked by hand, HITL like ticket 11. It is run on a fresh master recording, and the result is accepted when two capture runs produce identical logs and traces. There's no automated test, because it needs FS-UAE and a human-made recording.
- **Prior art:** `tests/test_disk.c` (plain C asserts registered with CTest, skip-when-fixture-absent), ticket 11's replay and diff procedure, and ticket 12's per-frame dump loop.

## Out of Scope

- Translating game routines beyond the scheduler, the frame step, the hardware seams and the harness self-test routines. That is the port loop this spec enables.
- The display hardware model, presenting frames, SDL3 windowing, and the visual screenshot diff (ADR 0004 has its own spec).
- The audio mixer and SDL audio output. Only the Paula register sink is built here.
- Live input, the playable executable, a live-play log writer, and finding the ADF through argument, prefs or dialog.
- High-score saving, fast loads, and every other post-parity enhancement (ADR 0001).
- Yield-aligned compares for unsettled stretches. They are the fallback if coverage gaps turn out to matter.
- The CSL cracktro, and parsing `.rec` files directly.
- Windows CI. It starts at the first playable milestone. The coroutine primitive must still build on MSVC.

## Further Notes

- **Language decision made while writing this spec:** the capture driver is C, not Python as ticket 05 suggested. This keeps PLAN.md's "There's no Python" rule. Ticket 05's wording should be updated to match.
- **Open items to settle during implementation** (all small, each recorded in `re/notes.md` or the relevant ticket when found):
  - where the level-2 handler has the decoded key code
  - catching `DiskIo`'s return in FS-UAE
  - `DiskIo`'s full list of RAM side effects
  - the lowest supervisor `sp`
  - the boot-path residue ranges
  - how live tasks' resume points are recovered from the frame-0 dump
- `work/rec/rodland.rec` entered the debugger at vsync 2134, after `$BD08` was installed. It is useful for developing the capture driver, but can't be a master run. The first real deliverable is a fresh master recording with Cmd+D pressed during the bootblock or cracktro.
- Title and attract frames sampled so far are all unsettled (PCs in the main-list task at `$AED0`). Expect low coverage on attract runs at first. The coverage line exists to make that visible, not to hide it.
