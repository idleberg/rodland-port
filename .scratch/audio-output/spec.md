# Spec: audio output

Status: ready-for-agent

Follows [Playable level 1](../playable-level-1/spec.md), which left "audio output and the mixer" out of scope. It builds what ADR 0007 decided: the driver is already a 1:1 port writing to a minimal Paula model, and this spec gives that model a mixer and gives `rodland` a speaker.

## Problem Statement

`rodland` plays silent. The sound driver (`TaskMusic`, `ChannelAlloc`, `PlaySfx` and the SFX coroutines) is translated and runs every frame, and its register writes reach the Paula model, but nothing turns them into sound. The model doesn't even run its DMA during play: the per-frame DMA step exists and is unit-tested, but the core never calls it, so the channels' DMA pointers stand still. The developer can't hear whether the music and effects are right, and a player gets a silent game.

## Solution

The Paula model renders one frame of stereo PCM per frame step from chip RAM, the way ADR 0007 describes: Amiga panning, no interpolation, filter off. The core advances it once per frame, so frames spent inside a load play too. `rodland` queues each frame's PCM to an SDL3 audio stream. Headless, `parity --session --wav` writes a log's audio to a WAV file to listen to next to FS-UAE, and the `session1` ctest checks that the audio is deterministic and not silent.

When the effort is done, the developer hears the title music, the in-game music and the effects in `rodland`. They match the original by ear.

## User Stories

### Hearing the game

1. As a player, I want to hear the music and sound effects while I play, so that the game feels like Rodland.
2. As a player, I want the title and attract music to play from boot, so that the game starts like the original.
3. As a player, I want the music to keep playing during loads, as it does on the original, so that loading screens aren't silent.
4. As a player, I want channels 0 and 3 on the left and 1 and 2 on the right, so that the stereo image matches an Amiga.
5. As a player, I want the sound to stay in step with the picture over a long session, so that effects don't drift away from what causes them.
6. As a player, I want no clicks or gaps in normal play, so that the sound isn't distracting.
7. As a player, I want the game to keep running silent if the host has no audio device, so that a missing device never stops play.
8. As a player, I want sound to stop when the game freezes on a stop, so that a stop isn't a stuck tone.
9. As a player, I want a log replayed in `rodland` to sound the same as live play, so that a replay sounds like the game.

### Faithfulness (ADR 0007)

10. As the developer, I want each channel to play its sample bytes from chip RAM as signed 8-bit at its period, so that pitch matches the original.
11. As the developer, I want each channel scaled by its volume (0..64, higher values treated as 64), so that the mix levels match.
12. As the developer, I want `LC` and `LEN` latched at DMA start and reloaded at each loop end, as the model already does, so that one-shot and looping samples behave like Paula.
13. As the developer, I want a channel whose DMA is off to output silence, so that stopped notes stop.
14. As the developer, I want register writes to take effect at the frame edge, so that the mixer stays a pure function of the model's state and RAM.
15. As the developer, I want no interpolation and no low-pass filter, with the filter off as the game sets it, so that the default output is the original's without enhancements (ADR 0001).
16. As the developer, I want the DMA step to run once per frame inside the core's frame step, frames inside a load included, so that the counters are right whatever the host does.
17. As the developer, I want the mixer to change no game RAM, so that parity can't be affected by audio.

### Checking it

18. As the developer, I want `test_paula` to check the PCM from small synthetic samples (pitch, volume, panning, loop reload, DMA off), so that the mixer's logic is pinned down without the ADF.
19. As the developer, I want `parity --session <log> --wav <file>` to write the session's audio as a 16-bit stereo WAV, so that I can listen to any log without a window.
20. As the developer, I want that WAV to cover every frame of the log, loads included, so that I can line it up against an FS-UAE recording of the same stretch.
21. As the developer, I want the `session1` ctest to render the audio on both replays and require identical PCM, so that a nondeterministic mixer fails a test.
22. As the developer, I want `session1` to fail if its whole audio is silent, so that a mixer wired up wrong can't pass.
23. As the developer, I want every parity ctest to keep passing with the mixer in, so that audio provably doesn't touch game state.
24. As the developer, I want CI to build and run the audio tests on Windows and macOS without the ADF, so that the mixer stays portable.

## Implementation Decisions

- **Paula model.** The per-frame DMA step gains chip RAM to read from and an optional output buffer. Given a buffer, it writes one PAL frame of interleaved stereo signed 16-bit PCM at a fixed host rate of 48000 Hz (960 sample frames per PAL frame). Given none, it advances the DMA counters exactly as before, so tools and tests that don't need sound pay nothing. It doesn't allocate per frame.
- **Mixing.** At each output sample, each running channel contributes its current byte (no interpolation), times its volume. Paula's clock decides which byte is current, as the existing word stepping already does. Channels 0 and 3 sum to the left, 1 and 2 to the right. The scale leaves headroom so two full-volume channels on a side never clip.
- **Filter.** None. The game sets the CIA-A filter bit (filter off) in `HardwareInit` and the port has no CIA model. Filtering, interpolation and softer stereo stay enhancements for after parity, behind a flag (ADR 0001, 0007).
- **Core.** The frame step calls the DMA step once per frame, at the same point the frame counter advances, so frames spent inside a load are covered. The core keeps each frame's PCM in a fixed buffer that any frontend or tool can read after a step, together with how many frames it holds (a step across a load holds several). The core does no audio I/O.
- **`rodland`.** It opens one SDL3 audio stream (48000 Hz, stereo, signed 16-bit) and queues the PCM of every frame stepped. Pacing stays on the performance counter, as it is now. If the queue grows past a few frames' worth (the host fell behind, or a load's frames arrived at once), the oldest audio is dropped rather than letting the picture and sound drift. An empty queue plays silence. If no device opens, the game runs silent and says so once on stderr. On a stop, nothing more is queued. ponytail: queue capping is simpler than pacing the game off the audio clock. Revisit if drift or crackle shows up in long sessions.
- **`parity --session --wav <file>`.** It writes the first replay's PCM, every frame of the log, as a canonical 16-bit stereo 48000 Hz WAV. The second replay's PCM must match it byte for byte, and the whole of it must not be silent. Without `--wav`, the session check still compares the two replays' PCM and checks it isn't silent.
- **No new ADR.** ADR 0007 already covers this. Only the fixed host rate and the queue cap are new, and they're easy to change.

## Testing Decisions

- **A good test checks what comes out, not how.** The mixer is tested by its PCM from known register writes and known sample bytes. No test reaches into its stepping state beyond what the existing model tests already check.
- **`test_paula` (existing seam).** New cases: a constant sample at a known period gives the expected number of samples per byte; volume scales linearly and clamps above 64; channel 0 appears only on the left and channel 1 only on the right; a looping sample wraps at its loop end and a newly written `LC` takes effect only there; DMA off gives silence; a call with no buffer advances the counters exactly as one with a buffer. Prior art: the existing DMA latch and loop reload tests.
- **`session1` ctest (existing seam).** It also requires the two replays' PCM to be identical and not all silent. Prior art: its existing two-replay RAM compare.
- **Parity ctests (existing).** These are unchanged and must keep passing. That shows the mixer writes no game RAM.
- **By ear.** The developer compares `parity --session --wav` of a master run's input log with FS-UAE playing the same recording, with FS-UAE's audio filter off. No automated audio reference: register writes land at frame edges in the port (ADR 0007), so the PCM can't match the original sample for sample.
- **Frontend.** No automated tests. It's checked by playing.

## Out of Scope

- Interpolation, the A500's fixed low-pass, the LED filter, softer stereo separation and volume controls. These are after parity, behind a flag.
- Sub-frame timing of register writes and audio interrupts. The driver doesn't use the interrupts (ADR 0007).
- Pacing the game off the audio clock.
- Translating new music commands or sound effects. Those are stops for the untranslated-stops spec.
- A sample-exact audio comparison against the original.
- A mute key or settings screen.

## Further Notes

- Today the core never calls the DMA step, so this spec also turns on DMA counting during play for the first time. Nothing in game RAM depends on it (the driver doesn't read the counters back), which the parity ctests confirm.
- Music and effects the driver doesn't handle yet still stop the game as `Untranslated`. Audio output only makes what's already translated audible.
