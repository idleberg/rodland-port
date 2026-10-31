Type: grilling
Status: resolved
Blocked by: 12

## Question

What does a parity check compare, and how often? Decide the RAM ranges (all of chip and slow RAM, or `Vars` plus the heap), the cadence (every settled frame or every Nth, plus always at load boundaries), the full mask list, and what counts as a failure and how it is reported. Account for ADR 0001 (parity first), ADR 0005 (Musashi differential tests) and the cost of capture.

## Context

- [Wait loops to frame steps](02-wait-loops-to-frame-steps.md): compare at `VblHandler` entry, settled frames only, with task stacks masked.
- [Reference emulator and log](05-reference-emulator-and-log.md): the dumps go in a separate reference trace, not in the input log. The title/attract frames sampled so far are all unsettled (PCs inside the main-list task at `$AED0`).
- [FS-UAE record/replay check](11-fsuae-record-replay-check.md): `S` dumps of chip and slow RAM replay byte-identically. Stepping is `f bd08` plus one `g` per frame, at about 50 debugger stops a second. 87 chip bytes changed over 50 VBLs on the title screen.
- [Loader to pack reads](10-loader-to-pack-reads.md): load duration is a logged input, so frame numbers stay aligned. The stale track-buffer area has to be masked after each load.
- [Copy-protection state](12-copy-protection-state.md): the Copylock key is seeded, not masked. Whether `BankPtrs[0]` joins the mask list depends on that ticket.

## Answer

Decided by grilling. New term in GLOSSARY.md: Parity mask.

1. **Ranges:** `memcmp` all of chip RAM (`$0`..`$80000`) minus the parity mask. Slow RAM is not modelled (ADR 0003). Each reference run checks once that its first and last slow dumps match, and fails loudly if the game writes there.
2. **Two tiers.** Tier 1: `Vars` through the demo buffers (`$1F488`..`$23000`, `$3B78` bytes) every frame. Tier 2: full chip at the first settled frame at or after each 50-frame mark, and at the first settled frame after each `DiskIo` return. Only settled frames are compared. Masks apply to both tiers.
3. **Capture is two passes over the same replay.** Pass 1 records the interrupted PC and tier 1 per frame. Pass 2 takes the tier-2 dumps at frames chosen from pass 1. This is valid because replay is byte-identical ([11](11-fsuae-record-replay-check.md)).
4. **Failure:** any unmasked byte difference stops the run at the first frame. The report merges differences into runs named by `re/symbols.txt` symbol plus offset. To narrow it down, re-capture with full dumps every frame across the window since the last good full dump. No tolerances.
5. **Starting state:** the replay test starts the port from the reference frame-0 chip dump (a local file under `work/`, allowed by ADR 0002). The boot path (ADF to frame 0) gets its own frame-0 check, with a residue mask found by inspection. It includes the Copylock ciphertext bytes `$3E6C`..`$3E75` ([12](12-copy-protection-state.md)).
6. **Parity mask:** `+$E..+$111` of every live task block (found by walking the task lists); the supervisor stack below `$3632(a6)` (interrupt frames); the `$3300`-byte track buffer from the first load until the 1:1 allocator hands out a block overlapping it (a hook in the allocator clears it). Copy-protection state is reproduced, not masked ([12](12-copy-protection-state.md)).
7. **Unsettled stretches** are not compared. Title and attract may never settle (the main-list task at `$AED0` works every pass). They are covered by the Musashi tests and by errors carrying into the next settled frame. Each run prints a coverage line (frames compared / total, longest gap) and warns above 500 frames. If the gaps matter, the fallback is yield-aligned compares: the Nth return from `bsr Yield` in a named busy task.
8. **Reference trace layout:** `work/ref/<run>/` with `trace.txt` (hex lines: frame, interrupted PC, settled flag), `vars.bin` (tier 1 at a fixed `$3B78` stride, packed from FS-UAE's per-`S` files after capture) and `chip_<frame>.bin` (tier 2).
9. **Runner:** a separate `parity <log> <refdir>` executable next to the Musashi tests. It links the game core, loads the frame-0 dump, steps the input log and compares against the trace. It never ships (like ADR 0005).

Left for implementation: the lowest supervisor `sp` (the mask's extent) and the boot-path residue ranges.
