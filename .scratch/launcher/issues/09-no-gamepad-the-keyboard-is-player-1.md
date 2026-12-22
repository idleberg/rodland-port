# 09: No gamepad: the keyboard is player 1

**What to build:** With no gamepad connected, the keyboard drives player 1 and nothing drives player 2, whatever OPTIONS holds. Today, without a gamepad, nobody can play player 1 until OPTIONS is swapped. 06 left this out, and it's now wanted.

- **OPTIONS:** with no pad connected, the lines read `PLAYER 1   <KEYBOARD>` and `PLAYER 2   <NONE    >`. Left, right and picking change nothing, and the values stay padded, so nothing moves. The screen follows the pads as they come and go. Plugging one in while OPTIONS is open brings 06's toggle back at once, showing the stored choice. Unplugging the last one goes back to KEYBOARD and NONE.
- **Remembered:** `options.txt` keeps what was chosen with a pad connected. A run with no pad doesn't save `player1=keyboard` over a stored `player1=gamepad`, so the next run with a pad plays as before.
- **In the game:** which device drives which player is decided once, on the first live frame. That's right after PLAY, or when a `--log` runs out, by which time the pads connected at start have been seen. After that it stays fixed. With no pad at start, player 2 waits for gamepad 1 (08's slot): a pad plugged in during the game drives player 2, and the keyboard stays on player 1. A pad lost during the game leaves its player standing until it comes back.
- **Netplay:** nothing changes. Every device on a machine drives that machine's player.

Left out: changing the players' devices during the game as pads come and go. It was considered and dropped, because plugging a pad in would take player 1 away from whoever plays on the keyboard.

**Blocked by:** 08 (the gamepad slots, which the pad count comes from)

**Status:** ready-for-agent

- [ ] No pad: OPTIONS shows PLAYER 1 KEYBOARD and PLAYER 2 NONE. Left, right, Return, A and a click change nothing, and nothing moves
- [ ] Plugging a pad in on OPTIONS brings the toggle back with the stored choice. Unplugging it goes back to KEYBOARD and NONE
- [ ] No pad, PLAY: the arrow keys with Shift or Alt move player 1 and fire
- [ ] No pad at start: a pad plugged in during the game drives player 2, and the keyboard stays on player 1
- [ ] After a run with no pad, `options.txt` still holds the choice made with a pad
- [ ] One pad: as in 06
- [ ] A `--log` run with no pad: once the log runs out, the keyboard drives player 1
- [ ] A host and a joiner on one machine still boot and play
- [ ] The README's Launch screen and Controls sections say what happens with no gamepad
- [ ] `mise run test` still passes. The rule that gives each player a device is tested for no pad and for one pad in either slot, with the keyboard chosen for player 1 and without
- [ ] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
