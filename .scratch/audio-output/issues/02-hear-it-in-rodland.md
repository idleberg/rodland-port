# 02: Hear it in `rodland`

Status: ready-for-agent

Spec: [Audio output](../spec.md).

**What to build:** `rodland` plays the game's sound. It opens one SDL3 audio stream (48000 Hz, stereo, signed 16-bit) and queues the PCM of every frame it steps, all the frames of a load included, live or replaying a log. Pacing stays on the performance counter. When the queue grows past a few frames, the oldest audio is dropped so sound and picture don't drift apart, and an empty queue plays silence. Mark the cap as a `ponytail:` shortcut whose upgrade path is pacing the game off the audio clock.

- If no audio device opens, the game runs silent and says so once on stderr.
- On a stop, nothing more is queued, so the freeze is silent.

**Blocked by:** 01 (Hear a log headless).

- [ ] The developer has heard the title music, the in-game music and effects, and music through a load in `rodland`, and they match FS-UAE by ear.
- [ ] A session of several minutes, a level clear included, has no audible drift, clicks or gaps.
- [ ] With no audio device, `rodland` plays silent and doesn't stop.
- [ ] A stop freezes the picture with no sound.
- [ ] CI builds on Windows and macOS, and `mise run test` passes.
