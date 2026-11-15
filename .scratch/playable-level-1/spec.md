# Spec: playable level 1

Status: ready-for-agent

Follows [Widen parity to a whole one-player game](../widen-parity/spec.md), which left "display, audio output, live input and the playable executable" to this spec. This is PLAN.md's first playable milestone: a playable level 1 with no audio mixer.

## Problem Statement

Parity covers a whole one-player game on level 0, the start of level 1, game over, the high-score entry, the attract demos and boot. But nothing can be played or even seen. The only way to run the port is to replay a recorded input log through `parity` or `oracle` and read a RAM diff. There's no window, the copper lists the game builds in RAM are never turned into pixels, input only comes from a log, and nothing finds the user's ADF the way a player would. The developer can't check by eye that the port looks right, and nobody else can try it.

Live play will also reach code no master run has taken yet. About 25 branches still stop as `Untranslated`, among them `TaskHurry`, several enemy attack kinds, some bonuses and `LevelSlideIn`'s branch for levels from 2. In a parity run a stop is a report. In live play it's a dead game with nothing to reproduce it from.

## Solution

A `rodland` executable on SDL3 that boots the port from the user's ADF and plays it at 50 Hz in a window, with keyboard or gamepad, no sound.

- **Display model (ADR 0004).** A pure function from RAM and `COP1LC` to an RGB frame. It walks the copper list the game swapped in, applies the display registers it writes (bitplane pointers, modulos, display window, palette, splits), and converts planar to chunky. It's checked against FS-UAE screenshots of master runs.
- **Live input.** Host keys and gamepads become the same per-frame input the log carries: the `JoyPort` bytes and raw Amiga key codes. Loads take the nominal duration. The core sees live play through the same `InputSource` calls as a log.
- **Session log.** Every live session can be written as an input log, so any live run replays through the core. A stop freezes the game with its reason on screen and saves the log.
- **Closing the gaps.** A new master run clears level 1 into the start of level 2, with the hurry-up on the way. The port loop translates what it reaches until its parity passes.

When the effort is done, the developer can launch `rodland`, pick their ADF once, and play from boot through level 0 and level 1 to the start of level 2 with one player. Windows builds come from CI.

## User Stories

### Launching

1. As a player, I want to start the game by running one executable, so that I don't need the developer's tools.
2. As a player, I want to pass my ADF on the command line, so that I can launch a specific disk.
3. As a player, I want the game to remember the ADF I used last, so that I don't pick it every time.
4. As a player, I want a file dialog when no ADF is given or remembered, so that I can find my disk without the command line.
5. As a player, I want a clear message when the disk isn't a supported release or doesn't read, so that I know it's the disk and not the game.
6. As a player, I want a remembered path that no longer works to fall through to the dialog, so that moving my ADF doesn't lock me out.
7. As a player, I want the game to never write to my ADF, so that my disk image stays as it was. High-score saves are no-ops, as in the core.
8. As the developer, I want the executable to boot through the same path `parity --boot` checks, so that what I play starts from a verified frame 0.
9. As the developer, I want `mise run play` to build and launch the executable, so that playing is one command like every other tool here.

### Seeing the game

10. As a player, I want the game in a window at the original's resolution, scaled up by a whole number, so that pixels stay sharp.
11. As a player, I want to resize the window or go fullscreen and keep the picture at a whole-number scale, letterboxed, so that it never smears.
12. As the developer, I want each frame drawn from the copper list `COP1LC` points at, so that the picture comes from the same state parity checks.
13. As the developer, I want the display model to take the copper list's register writes in order, waits included, so that palette changes partway down the screen land on the right line.
14. As the developer, I want the display model to read bitplane pointers, modulos, the display window and the plane count from what the copper list writes, so that the picture follows the game's setup and not constants of mine.
15. As the developer, I want the 12-bit Amiga palette widened to 24-bit the same way FS-UAE does, so that colours compare exactly against its screenshots.
16. As the developer, I want a copper write to a register the model doesn't handle to be a named stop that gives the register and list address, so that a missing display feature is never silent garbage.
17. As the developer, I want the display model to be a pure function of RAM and `COP1LC` with no SDL in it, so that tests render reference dumps without a window.
18. As the developer, I want a tool that renders any reference dump to an image file, so that I can look at what the port would show at any captured frame.

### Checking the picture

19. As the developer, I want FS-UAE screenshots of a master run compared pixel for pixel with the display model's rendering of that run's reference dumps, so that the display model is checked against the original and not my eye.
20. As the developer, I want to take the screenshots by hotkey while recording, on screens I hold still for at least 2 s, so that a tier 2 dump is sure to fall inside the still stretch even though FS-UAE screenshots aren't frame-exact.
21. As the developer, I want each screenshot matched against every tier 2 dump of its run, with a pass when one renders identically, so that nobody keeps a table of which frame each screenshot shows.
22. As the developer, I want a failed match to report the closest dump and how many pixels differ there, and to write both images out, so that I can see what's wrong.
23. As the developer, I want screenshots covering the title, the high-score table, a picture screen, level 0 paused and level 1 paused, so that the full-screen pictures, text, playfield, BOBs and HUD are each checked.
24. As the developer, I want the FS-UAE config to produce unscaled, unfiltered screenshots, so that the compare doesn't have to undo a filter.
25. As the developer, I want screenshots kept under `work/ref/<run>/` and never committed, so that no game imagery enters git (ADR 0002).

### Playing

26. As a player, I want the arrow keys and a fire key to drive player 1, so that I can play without a gamepad.
27. As a player, I want a connected gamepad's D-pad, left stick and south button to drive player 1 too, so that it plays like a joystick.
28. As a player, I want the game's own key commands (P to pause, Help and the others the game reads) to work from the host keyboard, so that the original's controls behave as the manual says.
29. As the developer, I want host keys turned into raw Amiga key codes and fed through the level-2 handler like logged keys, so that key commands go through the same RAM the game reads.
30. As the developer, I want joystick and gamepad state turned into `JoyPort1` bytes, so that live input is the same kind of input as the log.
31. As a player, I want the game to run at 50 frames per second on any display refresh rate, so that it plays at the original's speed.
32. As the developer, I want a fixed 50 Hz frame step decoupled from the host's vsync, presenting the newest finished frame, so that a 60 Hz or 120 Hz display doesn't change game speed.
33. As the developer, I want the overrun bit to be 0 in live play, so that `FrameSkip` never fires because of host timing.
34. As a player, I want loads to take about as long as on the original, so that the loading screen and its music behave as they should.
35. As the developer, I want loads without a log to take the nominal duration (about 10 frames per track read, plus 1 per track stepped, never 0), so that the anti-tamper checksum and the loading screen run as on the original.
36. As the developer, I want sync points not to wait in live play, so that live play runs without a log.
37. As a player, I want to quit by closing the window or with a quit key, so that leaving is obvious.

### Session logs and stops

38. As the developer, I want a live session written as an input log in the existing format, so that anything I play can be replayed through the core.
39. As the developer, I want the session log's loads written with the durations they took, so that a replay takes the same frames as the live run.
40. As the developer, I want the session log's header to name the ADF hash and to mark it as a port session rather than an FS-UAE recording, so that it's never mistaken for a master run.
41. As the developer, I want a command-line option to replay a session log in the window, so that I can watch a stop happen again.
42. As a player, I want the game to freeze on its last frame with a message when it reaches code that isn't ported yet, so that it doesn't crash or show garbage.
43. As the developer, I want that message to give the stop reason, and the log to be saved automatically to the prefs dir with the path printed, so that every stop in live play can be reproduced.
44. As the developer, I want a stop outside a task to freeze the same way instead of exiting the process, so that no stop loses the session.
45. As the developer, I want a stop to be reproduced by recording a master run that reaches the same branch, so that the fix is checked by parity like every other routine.

### Closing the gaps

46. As the developer, I want a master run (`master4`) that clears level 1 into the start of level 2, so that the level-1 clear and level 2's setup, including `LevelSlideIn`'s branch at `$C050`, are checked.
47. As the developer, I want `master4` to let the hurry-up come on during level 1 before clearing it, so that `TaskHurry` is checked.
48. As the developer, I want the port loop run on `master4` until `parity_master4` passes, with a Musashi differential test per translated routine, so that the gaps are closed the same way as before.
49. As the developer, I want any branch `master4` reaches translated, whether or not it was aimed at, so that the milestone is defined by the run passing.
50. As the developer, I want every existing parity ctest to keep passing, so that the executable and the display work can't break the core.

### Building

51. As the developer, I want SDL3 fetched and pinned to an exact tag like Musashi, so that the build needs nothing installed beyond the mise tools.
52. As the developer, I want the parity tools and tests to build without SDL3 linked into them, so that the harness stays headless and fast.
53. As the developer, I want a GitHub Actions job that builds the executable with MSVC on Windows and with clang on macOS and runs the tests that need no ADF, so that Windows support doesn't rot (PLAN.md: CI starts at the first playable milestone).
54. As the developer, I want CI to never need the ADF or any game bytes, so that nothing copyrighted goes near a runner (ADR 0002).

## Implementation Decisions

### Modules

- **Display model.** A new core module with one entry point: render RAM and `COP1LC` into an RGB frame of a fixed size. It interprets copper `MOVE`s and `WAIT`s, holds the display registers the game writes, and does planar to chunky per line. It has no SDL, no allocation per frame and no state between frames beyond its output buffer. It follows ADR 0004: no cycle timing, only what Rodland's copper lists use. The first ticket finds out which registers those are from the lists in master1's reference dumps, including whether hardware sprites are used, and the model handles exactly that set. Anything else is a named stop.
- **Live input source.** `InputSource` grows a live mode. Each frame's `InputFrame` comes from the frontend, loads get the nominal duration, sync points don't wait, and the overrun bit is 0. As the header has said all along, the core reads live input only through the existing calls. `CoreAttachInput(NULL)`'s "no input, nominal loads" stays as is for tools.
- **Session log.** The live source appends each frame it hands out, and each load's duration, to an in-memory `InputLog`, written with the existing log writer. The header field that names the FS-UAE version says the log came from the port instead.
- **Stops.** `CoreStop` outside a task gets a hook the executable sets, so a stop there ends the step as `STEP_STOPPED` instead of exiting. The parity tools keep today's behaviour.
- **Frontend.** A new executable, the only thing that links SDL3. It handles the ADF search order (argument, remembered path in the SDL prefs dir, SDL3 open-file dialog, as in PLAN.md), `CoreLoadAdf`, `CoreBoot`, the 50 Hz accumulator loop around `CoreStep`, key and gamepad mapping, presenting the display model's frame as a streaming texture with integer scaling, the freeze screen, and saving and replaying session logs. It stays thin: anything worth testing lives in the core.
- **Render tool.** A small headless tool that renders a reference dump through the display model to an image file. The screenshot test shares its code.

### Input mapping

- Player 1 is `JoyPort1`. The bit layout is whatever `ReadJoysticks` wrote in the master runs' logs. The live source produces the same byte for the same stick position, and the first frontend ticket takes the layout from the existing fixture logs.
- Keyboard: the arrows and a fire key (Right Ctrl, Space or Left Alt, chosen in the ticket) map to the joystick byte. Every other key the game reads is mapped to its raw Amiga code and delivered through the level-2 handler path that logged keys already take, with press and release. The ticket lists the full table, taken from the keys `VblKeyCommands` and the high-score entry read.
- Gamepad: any SDL3 gamepad. D-pad and left stick (with a dead zone) for directions, the south button for fire.

### Timing

- The core advances in whole frames at 50 Hz from an accumulator on the host's high-resolution clock. The window presents the newest finished frame at the host's refresh rate. If the host falls more than a few frames behind, the accumulator is clamped, so the game slows instead of spiralling.
- A `DiskIo` inside a step runs several frames, as in parity. The frontend lets that step take as long as it takes and doesn't try to catch up afterwards, so a load looks like a pause.

### Screenshot check

- The developer takes screenshots with FS-UAE's screenshot hotkey during a master recording, holding each screen still (a static screen, or the game paused with P) for at least 2 s. Debugger `sc` is stubbed out in FS-UAE, and the hotkey grabs whatever frame is on screen, so the screenshots can't be tied to a frame. Matching against every tier 2 dump replaces that bookkeeping.
- The FS-UAE config gets the screenshot options that give unscaled, unfiltered output. The first display ticket checks what FS-UAE 3.2.35 actually writes (size, borders, colour expansion) and records the crop, which is then fixed. If the screenshots can't be made exact, that ticket says why and how it falls back, before anything is fixed.
- Reading FS-UAE's screenshot files needs an image decoder. One small single-header decoder is fetched and pinned like Musashi, and only the screenshot test and the render tool link it. The executable doesn't.
- Screenshots live in `work/ref/<run>/` next to the dumps. The test skips when they're absent.

### Milestones and order

One ticket per milestone, in this order:

1. Display model and render tool, checked against master screenshots. It needs a fresh master run recorded with screenshots (or screenshots added to a re-recording of an existing run), and the agent gives the exact commands and waits, as in widen-parity.
2. The executable: ADF search, boot, window, 50 Hz loop, live input, no session logs yet.
3. Session logs, replay from the command line, the freeze on stops, and the live-log replay ctest.
4. `master4`: clear level 1 into level 2 with the hurry-up, run through the port loop until `parity_master4` passes.
5. CI on GitHub Actions for Windows (MSVC) and macOS.

The milestone is done when the developer has played from launch through level 1 into the start of level 2 with no stop, and every ctest passes.

## Testing Decisions

- A good test checks the port against the original at the highest seam that can see the behaviour: RAM after a frame, or the whole rendered frame, not the steps taken to get there.
- **Parity runner (existing main seam).** `parity_master4` joins the other runs' ctests, reading its fixture log and `work/ref/master4/` and skipping when the capture isn't present. It's the acceptance seam for closing the gaps.
- **Musashi differential tests (existing).** One per newly translated routine, as in the port-routines loop (ADR 0005).
- **Screenshot check (new seam, the display model's only one).** A ctest per run with screenshots renders every tier 2 dump of the run and requires each screenshot to match one exactly. It reports the closest dump and the pixel count otherwise. It skips without the capture. No per-register unit tests: whole frames from the original are a higher, stricter seam.
- **Live-log replay (existing seam, new input).** A committed session log, played live from boot into level 1 and saved by the executable, is replayed through the core headless twice. The test checks that it never stops, that both replays end on identical RAM, and that the frame count matches the log. This checks the live source, nominal loads and session-log writing without SDL. Prior art: `test_runner` and the `parity_<run>` ctests.
- **Frontend.** No automated tests. It's checked by playing, per the milestone's definition of done.
- CI runs only the tests that skip cleanly without the ADF and `work/`.

## Out of Scope

- Audio output and the mixer. Paula writes keep going to the register sink (ADR 0007), so sound can be added without touching game code.
- Two-player play, beyond what already runs. Player 2's controls, the two-player menu path and its master run come later, as in widen-parity.
- Levels beyond the start of level 2.
- Remappable controls, a settings screen, save states, filters and shaders, non-integer scaling.
- Linux builds, notarised or signed macOS bundles and installers.
- Switching parity runs to start from boot.
- The demo recorder.
- Everything after parity (ADR 0001).

## Further Notes

- Seams were agreed with the developer on 2026-11-15: FS-UAE screenshots for the display model, live sessions saved as input logs and replayed through the core, freeze plus a saved log on stops with gaps closed by new master runs, and "boot to the start of level 2" as the milestone.
- The research note on emulator determinism, under the runtime-model effort, has the FS-UAE screenshot details: debugger `sc` is a stub, and only the render-side hotkey works.
- If `master4` reaches a branch nobody aimed at, translate it anyway, as in widen-parity.
- A stop found in live play that no master run reaches yet becomes its own small master run. The session log only reproduces the stop. It isn't a parity fixture, because it has no reference trace.
