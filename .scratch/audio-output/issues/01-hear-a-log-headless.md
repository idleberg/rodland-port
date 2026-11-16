# 01: Hear a log headless

Status: ready-for-agent

Spec: [Audio output](../spec.md).

**What to build:** `parity --session <log> --wav <file>` writes a log's audio as a 16-bit stereo 48000 Hz WAV that sounds like the original, loads included. To get there, the Paula model renders one frame of PCM from chip RAM (no interpolation, no filter, channels 0 and 3 left, 1 and 2 right, volume clamped at 64). The core runs that DMA step once per frame at the point the frame counter advances, so frames inside a load are covered, and keeps the step's PCM in a fixed buffer for tools to read. Called without a buffer, the step only advances the DMA counters.

- Today nothing in the core calls the DMA step. Turning it on must leave every parity ctest passing, which shows the mixer writes no game RAM.
- The `session1` check also renders the PCM on both replays, requires it to be identical and requires it not to be all silent, with or without `--wav`.
- Listen to the WAV of a master run's input log (master1's attract and level 0 is enough) next to FS-UAE replaying the same recording with its audio filter off. Note what you hear under `## Comments`.

**Blocked by:** None (can start immediately).

- [ ] `test_paula` covers samples per byte at a known period, linear volume with the clamp above 64, panning per channel, the wrap at loop end with a new `LC` taking effect only there, silence with DMA off, and a call with no buffer advancing the counters exactly as one with a buffer.
- [ ] `parity --session <log> --wav <file>` writes a valid WAV covering every frame of the log.
- [ ] `session1` fails on PCM that differs between replays or is all silent, and passes now.
- [ ] Every parity ctest still passes.
- [ ] A WAV of master1 has been compared by ear with FS-UAE, with the result noted here.
- [ ] `mise run test` passes.
