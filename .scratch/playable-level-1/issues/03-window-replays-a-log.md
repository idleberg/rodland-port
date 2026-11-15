# 03: `rodland` window replaying a log

Status: ready-for-agent

Spec: [Playable level 1](../spec.md).

**What to build:** the first executable you can watch. `rodland` finds the ADF, boots through `CoreBoot`, and plays a given input log (such as master1's fixture) in a window at 50 Hz, drawn through the display model.

- SDL3 comes in through FetchContent, pinned to an exact tag. Only this executable links it. The parity tools and tests stay headless.
- ADF search, in order: the command-line argument, the path remembered in the SDL prefs dir, the SDL3 open-file dialog. A remembered path that fails falls through to the dialog. An unsupported or unreadable disk shows `CoreLoadAdf`'s reason in a message box. The ADF is never written.
- A fixed 50 Hz step from an accumulator on the high-resolution clock, clamped when the host falls behind. Present the newest finished frame as a streaming texture at an integer scale, letterboxed when resized or fullscreen. A step with a `DiskIo` in it takes as long as it takes, with no catch-up.
- Quit by closing the window or with a quit key.
- Add `mise run play`.

**Blocked by:** 01 (Display model and render tool).

- [ ] `mise run play` with master1's fixture log shows the attract mode, the game start and level 0 at the original's speed.
- [ ] The ADF is found through each of the three ways, and a bad disk gives a clear message.
- [ ] Resizing and fullscreen keep a sharp integer scale.
- [ ] The parity tools and tests don't link SDL3, and `mise run test` passes.
