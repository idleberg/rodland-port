# 11: The picked gamepad's name in the hint

**What to build:** When a player line on OPTIONS shows a gamepad and is picked, the hint row shows that pad's name as the system reports it, for example `XBOX SERIES X CONTROLLER`, in the hints' white and grey. The menu keeps its generic GAMEPAD, GAMEPAD 1 and GAMEPAD 2, and the hint says which physical pad that is.

- **The name:** it's shown in the font's capitals, and characters the font lacks are left out. A name too long for the row wraps onto the next, as a long error does. A pad with no name shows no hint.
- **Other lines:** KEYBOARD, NONE and FULLSCREEN show no hint. Their descriptions were taken out on purpose.
- **Live:** the hint follows the pads. A pad unplugged while its line is picked takes its name with it.
- **Before 10:** the GAMEPAD line names gamepad 1. Once 10 is done, GAMEPAD 1 and GAMEPAD 2 each name their own pad. Whichever of 10 and 11 lands second keeps both working.

**Blocked by:** 08 (the gamepad slots, which say which pad a line means)

**Status:** ready-for-agent

- [ ] On a picked GAMEPAD line, the hint shows that pad's name. On KEYBOARD, NONE and FULLSCREEN it shows nothing
- [ ] Once 10 is done: GAMEPAD 1 and GAMEPAD 2 show their own pads' names, and two pads of one model can be told apart by their LEDs (or noted as not tried)
- [ ] Unplugging the pad while its line is picked clears the hint, and plugging it back in shows the name again
- [ ] A name with characters the font lacks still shows the rest (or noted as not tried)
- [ ] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [ ] `mise run test` still passes
