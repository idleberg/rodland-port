# 04: A launch screen before the game, with PLAY and QUIT

**What to build:** When rodland starts without `--host`, `--join` or `--log`, it shows a launch screen in the game's window before the game boots. That's what you see first when you start the bundle from the Finder or run `mise run play`. PLAY boots the game as rodland does today. QUIT, Escape and closing the window end it. The three flags still skip the screen, so scripts, parity and the README's netplay commands work as before. An ADF argument and `--no-hiscores` don't skip it, and they still apply to the game PLAY starts.

This builds what 03 prototyped, in the same look, with only the first step. 05 adds NETPLAY. The prototype isn't merged: start from `git show prototype/launcher-rodland-look:src/prototype_launcher.c`.

- The screen is the high-score screen's plain backdrop: ScreenFill's colour 15, $234 in palette $4B06. It's 256×224, centred in the 320×256 display, from line 10 (the game screen's first line, DIWSTRT $3681). There's no HUD beside it.
- Text is in the game's second font ($1B04 + $3E0), drawn the way BigGlyph ($C61A) draws it, shadow included. It uses the high-score table's colour patterns (HiScoreText, $CAE6): the picked line is its top entry's ($CEC2, yellow) and the others are the rest's ($CEE2, green). The font, palette and patterns come from the main image on the ADF at run time, unpacked as the prototype does it, since the core hasn't booted yet (ADR 0002).
- The lines stack at the high-score table's pitch, two text rows (16 px) a line, centred on row 14. With three lines, they stand on rows 12, 14 and 16.
- Controls:
  - the arrows or a gamepad's d-pad move;
  - Return, Space, A or Start picks;
  - Escape or B goes back, which on the first step quits;
  - the mouse points and clicks;
  - Ctrl+Q quits, and F11 or Alt+Return toggles full screen, as in the game.
- It uses the game's window, renderer and texture at the same integer scale, so nothing jumps when the game boots.
- The code lives in `src/launcher.c`, with a small header, in the `rodland` target. main.c calls it once the ADF is found (any file picker comes first) and before anything that depends on the mode: the high-score file and netplay.

Left out: going back to the launch screen after a game (quit and start again), and remembering the last pick.

**Blocked by:** 03 (done)

**Status:** done

- [x] `rodland` with no flags, and the bundle started from the Finder, show the launch screen; PLAY boots the game, which plays as before
- [x] `--host`, `--join` and `--log` skip it; with an ADF argument or `--no-hiscores` it shows, and PLAY starts with that ADF, or without the high-score file
- [ ] The arrows, the d-pad and the mouse pick; Escape, B, QUIT, Ctrl+Q and closing the window quit before boot and leave `last-session.log` as it was
- [x] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [x] The README says what the launch screen is and that the flags skip it
- [x] `mise run test` still passes

## Comments

**2026-12-20, built.** Seen on macOS, from `build/rodland` and from the bundle opened with `open`. The arrows, the mouse, Escape, QUIT, Ctrl+Q and a quit event (the close button's path) all quit before boot and leave `last-session.log` as it was. The d-pad and B aren't ticked: no gamepad was at hand. Windows and Linux weren't tried: MinGW isn't installed, and Docker wasn't running for `build:linux`. A held A on PLAY reaches the game as fire for its first frames. Nothing was seen to come of it, but it wasn't tried either.
