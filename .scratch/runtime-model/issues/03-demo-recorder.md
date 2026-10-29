Type: task
Status: resolved
Blocked by: 

## Question

How does the game's built-in demo mode record and play back input? Start from the `DEMO`/`RECORD` strings. Find out what is stored (joystick bits per frame, run lengths, RNG seed), where it lives (RAM address, which pack), whether a player can start RECORD (a key or a cheat), and whether playing back a recording reproduces a whole level deterministically. Record the results in re/notes.md.

## Answer

Static analysis only; details and evidence in [research/demo-recorder.md](../research/demo-recorder.md), notes in `re/notes.md` § Demo recorder.

- **Stored:** per player, run-length `(JoyPort low byte, frame count)` pairs; count 0 = 256. No RNG seed, no header: `RunDemo` (`$4536`) zeroes `RandomSeed` before every demo.
- **Where:** in the main image right after `Vars`: P1 `$22E0C`, P2 `$2320C`, 4 slots × `$100` each. Slots play levels 5, 12, 24, 26 (`DemoLevels` `$459A`). Every demo is a 2-player game.
- **RECORD:** no cheat. Holding down (only) when a demo level starts makes that player record over its slot in RAM (`DemoStreamStart` `$B34E`). Nothing saves it to disk; no overflow check.
- **Deterministic?** Within one life, yes (seed 0, one input byte per tick from a VBL-list task). A death rewinds the stream, so only death-free recordings replay faithfully.
- **Correction:** `RandomSeed` is cleared at each demo start, not at game start.

For ticket 05: the demo format is too narrow to be the general input log, but the per-frame log can use the same `JoyPort` byte, and the shipped demos are a parity target that needs no input injection (align on `RunDemo` entry, not on absolute frame number).

Open (emulator checks, for ticket 05 or the harness): whether the shipped demos clear their level or lose lives; whether any bare-`Yield` main-list task calls `RandomNext` during a level.
