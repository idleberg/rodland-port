# 08: Gamepads keep their player

**What to build:** A gamepad keeps its number, so it keeps its player, while pads come and go. Today a pad is "the first" or "the second" by its place in SDL's list of connected pads, oldest first. A pad that's unplugged and plugged back in goes to the end of that list, so two pads trade players. And with `--host` or `--join`, pads connected before the start are never opened: the wait for the peer drops the event that opens them, so only pads plugged in later work.

- **Two slots:** the game keeps a slot for gamepad 1 and one for gamepad 2. A pad that connects takes the first empty slot. One that leaves empties its own, and the other pad stays where it is. So a pad plugged back in takes the slot it left, unless another pad took it in the meantime. A third pad is ignored, even after one of the two leaves.
- **Every event loop:** the launch screen, the wait for the peer and the game all fill the slots the same way, so pads connected at start count however the game was started.
- **The LED:** a pad that takes a slot is told its player number, so a pad with a player LED or light bar shows 1 or 2.
- **Otherwise as today:** gamepad 1 is player 1's, and gamepad 2 goes with the keyboard to player 2. OPTIONS swaps the two as before. The input log holds the port bytes as before, so replays don't care which pad made them.

Left out:
- Knowing a pad again in a later run, by its GUID, serial or USB path. Two pads of one model share a GUID, serials are often missing, and a path changes with the USB port.
- Joysticks that SDL has no gamepad mapping for, such as some USB adapters for Amiga joysticks. SDL doesn't list them as gamepads at all. Add a joystick fallback or a mapping database when someone's stick isn't seen.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] Two pads: unplug gamepad 1 during a game and plug it back in. It drives player 1 again, and gamepad 2 drives player 2 throughout
- [ ] One pad: unplug it during a game and plug it back in. It drives its player again
- [ ] On pads with a player LED, gamepad 1 shows 1 and gamepad 2 shows 2 (or noted as not tried, with no such pad at hand)
- [ ] `--host` and `--join` with a pad connected before the start: the pad drives that machine's player
- [ ] With nothing unplugged, the controls are as before, swapped or not
- [ ] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [ ] `mise run test` still passes
