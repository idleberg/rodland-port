Type: grilling
Status: open
Blocked by: 02, 06, 07

## Question

How does the port produce audio: a 1:1 translation of the replayer driving a Paula model, an existing open-source player for the format, or something else? Account for parity with the original (ADR 0001), keeping sound effects and music in sync with game frames, and test strategy (ADR 0005).

## Context

- [Replayer and music data](06-replayer-and-music-data.md): all music state is in `Vars`, SFX are VBL coroutines, music and SFX share `ChannelAlloc` priorities. Paula is touched only from the VBL list; no audio interrupts, no `ADKCON`. The research file's Consequences section lists what a Paula model would need.
