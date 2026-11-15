# 05: Session logs and freeze on stops

Status: ready-for-agent

Spec: [Playable level 1](../spec.md).

**What to build:** anything played live can be saved and replayed, and reaching untranslated code freezes the game with its reason instead of crashing.

- The live source appends each frame it hands out, and each load's duration, to an in-memory `InputLog`, written with the existing writer. The header names the ADF hash and marks the log as a port session, not an FS-UAE recording.
- A command-line option replays a session log in the window.
- `CoreStop` gets a hook so a stop outside a task ends the step as `STEP_STOPPED` instead of exiting. The parity tools keep today's behaviour.
- On a stop: freeze the last frame with the stop reason on screen, save the session log to the prefs dir automatically, and print its path.
- Commit a session log played from boot into level 1 as a fixture. A headless ctest replays it through the core twice and checks it never stops, both replays end on identical RAM, and the frame count matches the log.

**Blocked by:** 04 (Live play).

- [ ] A saved session replays in the window exactly as it was played.
- [ ] A stop, inside or outside a task, freezes with its reason, and the log is saved.
- [ ] The live-log replay ctest passes.
- [ ] `mise run test` passes.
