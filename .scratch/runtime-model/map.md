# Map: runtime model for the port

Label: wayfinder:map

## Destination

Every item in PLAN.md's "Left for `/wayfinder`" list has a decision, recorded in PLAN.md (and as an ADR where it's hard to reverse), so the Phase 4 port loop and the verification harness can go to `/to-spec` with nothing left open. The four items: the audio replayer, turning wait loops into per-frame steps, the reference emulator for input logs, and how loader calls map to pack reads. This map decides and hands off. It builds nothing.

## Notes

- Domain: Amiga 68000 reverse engineering for a C port. Read GLOSSARY.md and docs/adr/ first (parity first, no game bytes in the repo, flat 512 KB RAM, minimal display model, Musashi differential tests).
- Grilling tickets: run the `grilling` and `domain-modeling` skills.
- Task tickets are Ghidra investigation, AFK, limited to what the decision needs. This is not a general Phase 2 sweep. Run `mise run extract`, then `mise run import`. Name what you find in Ghidra, then run `mise run symbols-export` to save the names to `re/symbols.txt`. Notes go in `re/notes.md`.
- Facts already known:
  - No pack contains a ProTracker `M.K.` signature.
  - `main.bin` contains the strings `DEMO`, `RECORD` and `PAUSED`, which suggests a built-in demo recorder.
  - The bootblock jumps to `$C0`, which is not in the main image.
- No git writes. Research findings go in `.scratch/runtime-model/research/`, not on a branch.

## Decisions so far

- [Emulator determinism](issues/04-emulator-determinism.md): FS-UAE's undocumented `record` option replays input deterministically, and the debugger reads `S` dumps from stdin, but entering it takes one F12+D and screenshots aren't frame-exact. A WinUAE master source build is the scriptable fallback. Not yet checked by running an emulator.
- [Frame loop and waits](issues/01-frame-loop-and-waits.md): a cooperative task scheduler; one task-list pass per VBL plus a background list in the main loop; waits are tick-counter yields; the only hardware spins are blitter and disk.
- [Wait loops to frame steps](issues/02-wait-loops-to-frame-steps.md): the scheduler is ported 1:1 as native coroutines (ADR 0006); frame N = Nth VBL; a step runs the VBL handler, then the main list until settled, then presents; the overrun bit is a logged input; only settled frames are compared, with task stacks masked.
- [Demo recorder](issues/03-demo-recorder.md): attract demos are 2-player run-length `JoyPort`-byte streams in the main image (`$22E0C`/`$2320C`), seed zeroed per demo; holding down at demo start records; deterministic only without deaths. Too narrow as the general log, but a free input-less parity target.
- [Replayer and music data](issues/06-replayer-and-music-data.md): a custom VBL-driven driver (`TaskMusic` `$F45A`, formerly `TaskChecksum`) with songs and samples all in the main image; SFX are VBL coroutines sharing one priority channel allocator with music; no audio interrupts.
- [Runtime loader](issues/09-runtime-loader.md): `DiskIo` reads absolute sectors; `PackTable` (`$F2EE`) maps all 45 runtime packs, unpacked in place into heap blocks by a copy of the bootblock unpacker; loads run between screens while VBL tasks keep ticking; the game writes high scores to sector `$6DF`.
- [Identify replayer](issues/07-identify-replayer.md): no known format. Ronald Pieket Weeserik wrote a one-off driver for Rodland, and no open-source player can decode its data. ExoticA's `cust.Rodland` is the game's own 68k code ripped out; run in UADE it gives a music-only reference recording, not a parity oracle.
- [Audio approach](issues/08-audio-approach.md): a 1:1 port of the in-house driver onto a minimal Paula model (ADR 0007). Writes take effect at the frame edge, one frame of audio per step, filter off as the game sets it; RAM parity end to end, register-write logs in Musashi tests, the Paula model is a register sink from the first milestone.
- [FS-UAE record/replay check](issues/11-fsuae-record-replay-check.md): checked by running FS-UAE 3.2.35. The left Cmd+D debugger entry replays from the `record` file, and two replays give byte-identical chip and slow RAM dumps at entry and 50 `VblHandler` hits later. Replay with input grab off and hands off the mouse. `fs` doesn't wait in this core, so step frames with `f bd08` plus one `g` per frame.
- [Loader to pack reads](issues/10-loader-to-pack-reads.md): only `DiskIo` is replaced, by a plain ADF sector copy that repeats its RAM writes; everything above it is 1:1. Load duration is a logged input (VBLs per `DiskIo` call), nominal and never 0 without a log. Packs are checked at startup, so there is no runtime error path, and writes are no-ops.
- [Reference emulator and log](issues/05-reference-emulator-and-log.md): FS-UAE `record`. The `.rec` file, the config and the ADF hash are the master run, and a capture replay produces the port's input log from it. Cmd+D is pressed before `$BD08` is installed, and frame 0 is the first `$BD08` hit. The log is hex text: `F` lines carry `JoyPort1`/`JoyPort0` (which replace `ReadJoysticks`), the overrun bit and key codes, and `L` lines carry VBLs per `DiskIo` call. PCs and dumps go in a separate reference trace. Logs are committed; recordings and dumps are not.

## Not yet specified

- **Parity comparison granularity:** which RAM ranges to compare and how often. The point in the frame is decided: `VblHandler` entry, settled frames only, with task stacks masked (see Wait loops to frame steps). The rest depends on what the reference emulator can dump and how fast it can do so. Load time shifts frame numbers (see Runtime loader), but load duration is now a logged input (see Loader to pack reads), so raw frame counts can stay aligned. Must also mask the stale track-buffer area after each load. The capture runs at about 50 debugger stops a second, close to real time. The title/attract frames sampled are all unsettled: their interrupted PCs are inside the main-list task at `$AED0`, which alternates `bsr Yield` with work calls (see Reference emulator and log).
- **Copy-protection state:** the Copylock key (`$60` → `SavedVec60`) and `TaskMusic`'s one-shot checksum, which is added into `BankPtrs[0]` and normally overwritten when bank 0 loads (timing-dependent). The port must either reproduce them or exclude them from parity. This depends on what the reference dump shows at `$60` and `$C0` and on the parity granularity.

## Out of scope

- The CSL cracktro.
- Anything after parity (ADR 0001).
- Building what these decisions describe.
- Phase 3 asset formats. Audio needs none: songs and samples are used in place (see Audio approach).
