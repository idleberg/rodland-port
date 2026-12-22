# 10: Two gamepads: three choices per player

**What to build:** With two gamepads connected, each player line on OPTIONS picks one of three devices: KEYBOARD, GAMEPAD 1 or GAMEPAD 2. Today the keyboard and gamepad 2 count as one device. So with two pads the keyboard always shares a player with pad 2, and the two pads can't swap.

- **The lines:** with two pads, left and right cycle a line through KEYBOARD, GAMEPAD 1 and GAMEPAD 2, and picking the line moves it on, as on DELAY. The two lines never show the same device: if a line takes the other line's device, the other line takes its old one. The device that neither player has does nothing. The values are padded to the longest, GAMEPAD 1, and FULLSCREEN's with them, so the brackets line up and nothing moves.
- **One pad, no pad:** with one pad the lines read KEYBOARD and GAMEPAD, as in 06, and changing either swaps both. With no pad, as in 09.
- **Each device on its own:** the keyboard, gamepad 1 and gamepad 2 are read separately, so the keyboard no longer goes with gamepad 2. Gamepad 1 and gamepad 2 are 08's slots, and their LEDs show the numbers.
- **Remembered:** `options.txt` gets a `player1=` and a `player2=` line, each `keyboard`, `gamepad1` or `gamepad2`.
  - **No file:** gamepad 1 drives player 1 and gamepad 2 drives player 2.
  - **A file from 06:** `player1=gamepad` reads as gamepad 1 and gamepad 2, and `player1=keyboard` as the keyboard and gamepad 1.
  - **A missing `player2` line,** or one that names player 1's device, gives player 2 the first gamepad player 1 doesn't have.
- **With fewer pads:** with one pad, player 1 has the keyboard if `player1=keyboard`, and the pad otherwise, and player 2 has the other. Changing a line with one pad saves player 1 as `keyboard` or `gamepad1`, and player 2 as the first gamepad player 1 doesn't have. So a two-pad choice that leaves the keyboard out, or swaps the pads, is kept until a line is changed with one pad. With no pad, as in 09.
- **In the game:** the devices are decided on the first live frame, as in 09.
- **Netplay:** the keyboard and both pads all drive that machine's player.

Left out:
- A third gamepad (08 ignores it).
- A second set of keys.

**Blocked by:** 09 (the rule that gives each player a device, which this extends to two pads)

**Status:** ready-for-agent

- [ ] Two pads: left, right, Return, A and a click cycle each line through the three devices, the lines never match, and nothing moves
- [ ] Two pads, PLAYER 1 GAMEPAD 2 and PLAYER 2 GAMEPAD 1: the pads drive the players that way, and the keyboard moves nobody
- [ ] Two pads, PLAYER 1 KEYBOARD and PLAYER 2 GAMEPAD 2: the arrow keys with Shift or Alt move player 1, gamepad 2 moves player 2, and gamepad 1 moves nobody
- [ ] One pad and no pad: as in 06 and 09
- [ ] With no `options.txt`, two pads play gamepad 1 on player 1 and gamepad 2 on player 2, and a file from 06 reads as described above
- [ ] The choice comes back after quitting from the launch screen and from the game
- [ ] Netplay: on each machine, the keyboard and both pads drive that machine's player
- [ ] If 11 is done, the hint still names the pad that each line shows
- [ ] The README's Launch screen and Controls sections describe the three choices and the new `options.txt` lines
- [ ] `mise run test` still passes, and covers:
  - the new lines
  - a file from 06
  - a missing or clashing `player2` line
  - a save read back
  - the device rule with two pads
- [ ] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
