# 04: Live play

Status: ready-for-agent

Spec: [Playable level 1](../spec.md).

**What to build:** without a log, `rodland` plays live from boot with keyboard or gamepad.

- `InputSource` gets a live mode. Each frame's `InputFrame` comes from the frontend, loads take the nominal duration (about 10 frames per track read, plus 1 per track stepped, never 0), sync points don't wait, and the overrun bit is 0. The core reads live input only through the existing calls.
- Player 1 is `JoyPort1`. Take the bit layout from the existing fixture logs.
- Keyboard: the arrow keys and a fire key drive the joystick byte. Every other key the game reads (from `VblKeyCommands`, the high-score entry and the rest) maps to its raw Amiga code, with press and release, through the same level-2 handler path logged keys take. List the table here.
- Gamepad: any SDL3 gamepad. D-pad and left stick with a dead zone, and the south button for fire.

**Blocked by:** 03 (`rodland` window replaying a log).

- [ ] The key and gamepad table is listed here.
- [ ] The developer can start a game from the title and play level 0 with the keyboard, and with a gamepad.
- [ ] P pauses and unpauses, and the high-score entry takes typed letters.
- [ ] Loads take about as long as on the original, and the loading screen behaves.
- [ ] `mise run test` passes.
