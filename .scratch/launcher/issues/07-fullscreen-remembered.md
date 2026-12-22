# 07: FULLSCREEN on OPTIONS, and the window opens as you left it

**What to build:** The window opens the way it was at the last quit, and OPTIONS gets a line for it. Today the window always opens windowed at 3×, and F11 or Alt+Return only switches it for the session.

- **The line:** OPTIONS gets a third line, FULLSCREEN with ON or OFF, lined up with 06's player lines and padded the same way. Left, right or picking it switches the window at once. The line shows the window as it is, so F11 and Alt+Return on the launch screen show up there too. Where the switch takes a moment, as with macOS's animation, the line follows once the window has switched.
- **One state:** the line, F11 and Alt+Return, in the launch screen or in the game, all change the same thing. It's SDL's desktop fullscreen, as F11 is today. Windowed, the window opens at 3× as now.
- **Remembered:** `options.txt` (06) gains a `fullscreen=0` or `fullscreen=1` line, read before the window is made. It's saved from the window's state when the launch screen ends and when the game quits, so the OS's own fullscreen control counts too. Runs with `--host`, `--join` or `--log` open as remembered, and save on quitting too. A missing line means windowed.
- **Hint** (row 22): F11 TOGGLES IT IN THE GAME TOO.

Left out: a `--fullscreen` flag. The remembered state already covers runs with the flags, and F11 covers a one-off.

**Blocked by:** 06 (the OPTIONS step and `options.txt`)

**Status:** done

- [ ] FULLSCREEN switches the window at once from left, right, Return, A or a click, and the line follows F11 and Alt+Return
- [ ] Quit fullscreen (from the launch screen, and from the game after F11), then start again: it opens fullscreen. Quit windowed: it opens windowed at 3×
- [ ] `--log` and `--host` open as remembered
- [x] With no `options.txt`, or no fullscreen line in it, it opens windowed at 3×
- [ ] Opening fullscreen, the ADF's open-file dialog (no ADF beside the binary or remembered) still shows and works
- [x] 06's swap is kept when the file is saved
- [ ] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [x] The README's Controls section says the window opens as it was left
- [x] `mise run test` still passes
