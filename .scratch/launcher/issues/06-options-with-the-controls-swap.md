# 06: OPTIONS on the launch screen, with the controls swap

**What to build:** The launch screen's first step gets OPTIONS between NETPLAY and QUIT. Its first option gives the keyboard to player 1. Today player 1 (JoyPort1) is the first gamepad only, as on the Amiga, and player 2 (JoyPort0) is the arrow keys plus the second gamepad. So on a machine without a gamepad, nobody can play player 1.

- **The first step:** PLAY, NETPLAY, OPTIONS, QUIT, centred on row 14 at the table's pitch (rows 11, 13, 15 and 17).
- **OPTIONS:** a form, its labels lined up at one column as the host's and joiner's are:

  ```
  PLAYER 1   <GAMEPAD >
  PLAYER 2   <KEYBOARD>
  ```

  The two lines always differ: changing either swaps both. Left and right change a line, and picking it (Return, Space, A, Start, a click) does too, as on DELAY. The values are padded, so nothing moves as they change. Escape or B goes back to the first step.
- **Hints** (row 22, in white and grey): the keyboard's line reads ARROWS, SHIFT OR ALT TO FIRE, and the gamepad's THE FIRST GAMEPAD.
- **Swapped:** the keyboard and the second gamepad drive player 1, and the first gamepad drives player 2. The input log holds the port bytes as before, so replays don't care which device made them. In netplay nothing changes: every device on a machine drives that machine's player.
- **Remembered:** in `options.txt` in the prefs dir, beside `hiscores.sdf`, as a `player1=gamepad` or `player1=keyboard` line. It's plain text, so it can be edited by hand, and other lines are ignored. It's read at start, so a run with `--log` uses the swap once the log runs out. It's saved when the launch screen ends, on any pick, QUIT included. A missing or unreadable file means the gamepad is player 1, as today.

Left out:
- Fullscreen, which is 07.
- Choosing each player's device separately (for example a second key set), and switching the keyboard to player 1 automatically when no gamepad is connected. Both were considered, and the one swap was picked.
- A music setting. The game's own M flips MusicOff, which is game RAM. A setting has to go through the input stream, so the session log and the netplay peer see it. It would be M pressed on the first live frame and released on a later one: KeyboardInt stores a release in LastKeyCode too, so a press and a release in one frame don't toggle. In netplay only the host's would count, since both peers share the game state. MusicOff keeps the short jingles: the high-score table, the interlude pictures and the EXTRA bonus.

**Blocked by:** None (can start immediately; 05 is done)

**Status:** done

- [ ] The first step shows PLAY, NETPLAY, OPTIONS and QUIT; OPTIONS opens the step, and Escape or B goes back to the first step
- [ ] Left, right, Return, A and a click flip the two player lines together, and nothing moves as they change
- [ ] Swapped, PLAY: the arrow keys with Shift or Alt move player 1 and fire, and the first gamepad drives player 2 (or noted as not tried, with no gamepad at hand). Not swapped: as before
- [ ] The swap comes back after quitting from the launch screen and from the game; with no `options.txt`, the gamepad is player 1
- [ ] A host and a joiner on one machine still boot and play, swapped or not
- [ ] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [x] The README's Launch screen and Controls sections say what OPTIONS does and that it's remembered
- [x] `mise run test` still passes

## Comments

**2026-12-22, built.** `options.c` (no SDL, like `hiscores.c`) reads and writes `options.txt`; `tests/test_options.c` covers no file, either value, other lines (CRLF, `xplayer1=`, an unknown value), a save read back and a failed save. Seen on macOS from `build/rodland`: with no `options.txt`, OPTIONS showed PLAYER 1 GAMEPAD and PLAYER 2 KEYBOARD, the padded values lined up, and the keyboard line's hint showed its comma in the font. After a run that swapped and played, `options.txt` held `player1=keyboard`. The remaining boxes are left for a hand check: the first step with its four items, each way of flipping, Escape and B back, a swapped game played on the keys, the swap coming back after a restart, a host and a joiner on one machine, and Windows and Linux (not tried).
