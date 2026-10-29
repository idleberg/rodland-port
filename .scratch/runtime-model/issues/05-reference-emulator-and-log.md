Type: grilling
Status: open
Blocked by: 02, 03, 04, 11

## Question

Which emulator records the reference runs, and what is the input log format? The format could be the game's own demo format, a per-frame joystick bit log, or the emulator's native recording. Decide how a reference run is captured and replayed, both in the port and as a check against the original.

## Context

- [Demo recorder](03-demo-recorder.md) is resolved: the game's demo format is too narrow for the general log, a per-frame log can reuse its `JoyPort` byte layout, and the shipped attract demos are an input-less parity target.
