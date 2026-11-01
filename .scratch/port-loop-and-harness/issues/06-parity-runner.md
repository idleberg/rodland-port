# Parity runner and frame-0 start

Status: ready-for-agent
Blocked by: 04, 05

Spec: [Port loop and verification harness](../spec.md), § Parity runner, § Startup state for parity, user stories 42–54.

## What to build

- **The `parity <log> <refdir>` executable** (never shipped): load the ADF and check its hash against the log; seed the core from `chip_0.bin`; step the input log; at each step start, compare using the trace and ticket 04's engine; stop at the first difference or untranslated stop; print the coverage line.
- **Resume from the frame-0 dump:** each task that's live in the dump has to restart as a coroutine at its resume point. Recover the original resume address from the block's saved `sp` and the return address on its stack, then map it to a C resume point through a table that grows as tasks are translated. An address that isn't in the table is an untranslated stop that names it. This is the hardest part. Keep it small, and write down how it works in `re/notes.md`.
- **Track buffer mask:** from the first `DiskRead` allocation until an allocator hook sees a block that overlaps it.
- **`VblRegSave` mask:** `$208E0`..`$20917`, always. `VblHandler` saves the interrupted task's `d0`-`a5` there, inside tier 1, and the port has no registers to save (found in ticket 05, see `re/notes.md`).
- **Slow RAM:** check that the first and last slow RAM dumps are equal, and fail loudly if they aren't.
- **Boot-path check:** a mode that boots from the ADF to the first `VblHandler` entry and compares the result with `chip_0.bin` minus a residue mask that starts with `$3E6C`..`$3E75`. It's expected to stop as untranslated for now.
- **Lowest supervisor `sp`:** measure it from a reference dump when one exists. Until then the ticket 04 placeholder stays, and the measurement is flagged as still to do.

## Acceptance

- With no game data: a synthetic `chip_0.bin` that has no live tasks, plus a 3-frame log, runs to the end and exits 0. Planting a difference in frame 2's `vars.bin` makes it exit 1 and name the run. A difference planted inside `VblRegSave` is ignored.
- A real-run CTest entry runs `parity` on the committed master log against `work/ref/<run>/`. It's skipped when the data is absent, and it's expected to fail until routines are translated, so it reports progress and isn't a gate.
