# Frame step and hardware seams

Status: ready-for-agent
Blocked by: 01, 02, 03

Spec: [Port loop and verification harness](../spec.md), § Modules (frame step, untranslated routines, hardware seams, startup checks, Copylock), user stories 26–41. Tickets [02](../../runtime-model/issues/02-wait-loops-to-frame-steps.md), [10](../../runtime-model/issues/10-loader-to-pack-reads.md), [12](../../runtime-model/issues/12-copy-protection-state.md).

## What to build

- **`step()`:** feed the frame's key events to the level-2 handler; run `VblHandler` (`VblKeyCommands`, `VblTick` unless paused, `RunTaskListVbl`, the overrun/`FrameSkip` logic with the logged bit); run main-list passes until two consecutive passes yield at the same set of sites, with a cap that's reported and not fatal; present (a no-op for now). Translate `VblHandler`, `VblKeyCommands`, `VblTick` and `MainLoop` 1:1. The level-2 handler is translated as far as decoding a logged key code into `LastKeyCode`.
- **Untranslated routines:** a named fatal stop, "untranslated: `<symbol>` at `$addr`", that callers can see.
- **Seams:**
  - `DiskIo` as a sector copy from the ADF. Its full list of RAM side effects (including `$6A(a6)`) comes from Ghidra and goes in `re/notes.md`.
  - VBL-only frame steps while `DiskIo` runs (the logged count, or the nominal duration without a log, never 0).
  - A write is a successful no-op.
  - `ReadJoysticks` writes the logged bytes.
  - `$BD44` uses the logged overrun bit.
  - `BBUSY` spins return at once.
  - `INTENA` writes are no-ops.
- **Startup:** check the supported-release hash; unpack all 45 runtime packs and check each against `PackTable` (its size or 2 more); reject the disk on any failure. Seed the Copylock key `NOT $51C4631C` at `$60`, `$3A6A` and `SavedVec60`.

## Acceptance

- No game data needed:
  - a step with an empty VBL list and an empty main list settles after 2 passes
  - a main-list task that yields at a different site every pass hits the cap and is reported
  - the paused flag freezes `TickCount` but not the frame counter
  - `DiskIo` with a logged count of 3 runs 3 VBL-only steps
  - a logged overrun bit sets `FrameSkip` in game mode
  - reaching an untranslated routine stops with its name
- With the fixture ADF (skipped when it's absent):
  - startup accepts the CSL disk and rejects a copy with one pack byte flipped
  - a `DiskIo` read of sector `$6DF` matches the ADF bytes at `$DBE00`
