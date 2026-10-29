Type: research
Status: resolved
Blocked by: 06

## Question

Which known replayer or composer format is Rodland's music, if any? Use the signatures and data layout from the replayer investigation. Is there a documented format and an open-source player for it (libxmp, UADE/eagleplayer sources, others)? Cite primary sources.

## Context

- [Replayer and music data](06-replayer-and-music-data.md) is resolved: the driver looks custom (no header or ID string, built on the game's scheduler and `Vars`). Signatures and the full command set are in [research/replayer-and-music-data.md](../research/replayer-and-music-data.md) § Byte signatures. Worth checking UADE/eagleplayer lists for a Sales Curve or Storm player.

## Answer

Details and sources in [research/identify-replayer.md](../research/identify-replayer.md).

- **Format:** none known. Ronald Pieket Weeserik (code and music conversion; the arcade score came from Jaleco) wrote the driver for Rodland only. He says the music code and data format were "thoroughly revised" between St Dragon, Rodland and Q-Bic, so there's no family format either.
- **Archives:** ExoticA has `cust.Rodland` (64,248 bytes, 9 subsongs) under "Music Format: Custom". That is a DeliTracker custom module, meaning the game's own 68k replayer and data wrapped in a hunk file, not a documented format.
- **Players:** UADE has no Rodland or Sales Curve player. It runs `cust.*` only by emulating the ripped 68k code. libxmp has nothing. No open-source decoder for the data layout exists.
- **Fit:** the author's own account matches the static findings: "dynamic voice allocation" (`ChannelAlloc`), sheet music hand-converted to numbers (note/duration streams), instrument waves from his own FM synth (one waveform per octave).
- **For 08:** nothing to adopt; port 1:1. `cust.Rodland` in UADE can serve as a music-only reference recording, not a parity oracle.
