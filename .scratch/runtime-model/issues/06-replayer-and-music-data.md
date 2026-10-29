Type: task
Status: resolved
Blocked by: 

## Question

Where is the audio code (writes to AUDx/DMACON, the audio interrupts), how is it driven (every VBL, a CIA timer, or its own interrupt), and which packs hold music data and samples? Record the replayer's entry points, the layout of the song data, how sound effects share channels with music, and any distinctive byte signatures, in re/notes.md.

## Answer

Static analysis only; details in [research/replayer-and-music-data.md](../research/replayer-and-music-data.md), notes in `re/notes.md` § Audio.

- **Where:** all audio code, songs and samples are in the main image; no pack holds audio. SFX `$DC00`..`$E80B`, channel allocator `$E80C`..`$E8D1`, music task `$F45A`, song table `$F518` (10 songs × 4 tracks), track data `$F678`..`$10E55`, replayer `$10E56`.., instruments `$115E8`, samples `$11708`..`$1E807`.
- **Driven by:** the VBL only. The music driver is the VBL task formerly named `TaskChecksum`, now `TaskMusic`; its checksum is a one-shot prelude. `MusicTick` runs a tempo accumulator (default one step per frame). No audio interrupts (`AudioInit` disables them), no CIA timer, no `ADKCON` modulation.
- **Song data:** per-voice byte streams of `note, duration` / `command, param` pairs; 1/256-semitone pitch, a 16-steps-per-semitone period table, octave-split multisampled instruments. No header or ID string.
- **SFX vs. music:** `PlaySfx` (`$DC38`, 14 effects) spawns each effect as its own VBL coroutine. Music and SFX share one priority allocator `ChannelAlloc` (`$E866`); SFX (`$64`) beat music (`$32`). A music voice that loses its channel goes quiet until its next note; an SFX that loses one exits.
- **Family:** custom, in-house (inferred strongly); ticket 07 confirms.

Points ticket 08 toward a 1:1 port onto a small Paula model: all music state is in `Vars`, SFX are scheduler coroutines (ADR 0006), and channel stealing is game logic.
