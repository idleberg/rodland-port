# 02: Player 2's controls in `rodland`

Status: ready-for-agent

Spec: [Two-player play](../spec.md).

**What to build:** player 2 plays live in `rodland`. The host keys for the Amiga keys found in 01, and a second gamepad, feed `JoyPort0` each frame, as the port-1 stick and player 1's keys feed `JoyPort1` today. If player 2's keys clash with player 1's, player 1's keyboard mapping moves (the user's decision, in the spec).

- Update the controls comment at the top of `rodland`'s main source.
- A session log keeps `joy0`, so `parity --session` replays player 2's input.

**Blocked by:** 01 (Player 2's port-0 keys).

- [ ] Player 2 can join from the menu, move, fire and enter a name on the keyboard, and on a second gamepad.
- [x] Player 1's keys still work, moved if they clashed; the controls comment says where each key is.
- [ ] A short live session with player 2 replays twice the same under `parity --session`.
- [x] `mise run test` passes.

## Comments

Player 1's keys moved to none (the user's decision): player 1 is the first gamepad only, as port 1 read no keys on the Amiga. Player 2 is the arrow keys with Shift, Alt or Ctrl for fire, and the second gamepad. Left out of player 2's fire: Caps Lock (host lock behaviour varies), Cmd/Win (macOS Cmd+Q, Cmd+W, Cmd+H), and Ctrl on macOS only (Ctrl+arrows switch Spaces). Gamepads count in SDL's list order, oldest first. The session log already carried `joy0`; `test_reflog`'s live-session test now round-trips it.

Still to do by hand: play player 2 live (keyboard and a second gamepad), then replay that session twice under `parity --session`.
