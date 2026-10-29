Type: grilling
Status: resolved
Blocked by: 02, 06, 07

## Question

How does the port produce audio: a 1:1 translation of the replayer driving a Paula model, an existing open-source player for the format, or something else? Account for parity with the original (ADR 0001), keeping sound effects and music in sync with game frames, and test strategy (ADR 0005).

## Context

- [Replayer and music data](06-replayer-and-music-data.md): all music state is in `Vars`, SFX are VBL coroutines, music and SFX share `ChannelAlloc` priorities. Paula is touched only from the VBL list; no audio interrupts, no `ADKCON`. The research file's Consequences section lists what a Paula model would need.

## Answer

A 1:1 port of the in-house driver onto a minimal Paula model, recorded as ADR 0007 (`docs/adr/0007-audio-through-minimal-paula-model.md`).

- **Engine:** translate `MusicTick`, `ChannelAlloc`, `PlaySfx` and the SFX coroutines 1:1. No library player: none reads the format ([Identify replayer](07-identify-replayer.md)), and music state and channel stealing live in game RAM.
- **Paula model:** per-channel `LC`/`LEN`/`PER`/`VOL`; `DMACON` enable bits with `LC`/`LEN` latched at DMA start and reloaded at each loop end; audio `INTENA`/`INTREQ` accepted and ignored; no `ADKCON`, no audio interrupts, no cycle timing.
- **Output:** channels 0/3 left, 1/2 right; nearest-sample stepping at Paula clock / `PER`; filter off. The game forces it off (`BSET #1,CIAA_PRA` at `$4F4C` and `$DBCE`, never cleared), so this is also the parity-correct choice. Interpolation, filtering and softer stereo are enhancements behind a flag (ADR 0001).
- **Timing:** register writes take effect at the frame edge. Each frame step renders exactly 1/50 s of audio into an SDL audio stream. The 50 Hz step is the master clock and audio follows it.
- **Parity, in three layers:**
  - End to end: only RAM is compared (`Vars` `$3634`..`$3983` and the SFX task blocks). Paula registers aren't dumped.
  - Musashi (ADR 0005): RAM plus the ordered log of Paula register writes per routine.
  - Paula model: small unit tests of its own (latch at DMA start, loop reload, DMA off).
  - UADE playing `cust.Rodland` is a manual ear check only.
- **Milestone:** the Paula model exists from the first milestone as a register sink. Music and SFX code is ported with the scheduler, and "no audio" only means "no mixer yet". PLAN.md is updated.
- **Phase 3:** audio needs no converter. Songs and samples are used in place in the main image (ADR 0003), and "audio" has been removed from PLAN.md's Phase 3.
