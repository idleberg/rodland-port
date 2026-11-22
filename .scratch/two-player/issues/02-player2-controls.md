# 02: Player 2's controls in `rodland`

Status: ready-for-agent

Spec: [Two-player play](../spec.md).

**What to build:** player 2 plays live in `rodland`. The host keys for the Amiga keys found in 01, and a second gamepad, feed `JoyPort0` each frame, as the port-1 stick and player 1's keys feed `JoyPort1` today. If player 2's keys clash with player 1's, player 1's keyboard mapping moves (the user's decision, in the spec).

- Update the controls comment at the top of `rodland`'s main source.
- A session log keeps `joy0`, so `parity --session` replays player 2's input.

**Blocked by:** 01 (Player 2's port-0 keys).

- [ ] Player 2 can join from the menu, move, fire and enter a name on the keyboard, and on a second gamepad.
- [ ] Player 1's keys still work, moved if they clashed; the controls comment says where each key is.
- [ ] A short live session with player 2 replays twice the same under `parity --session`.
- [ ] `mise run test` passes.
