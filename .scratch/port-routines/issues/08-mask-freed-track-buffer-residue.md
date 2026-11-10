# Parity ignores the MFM a freed track buffer leaves behind

Status: resolved
Blocked by: 

Spec: [Port routines until parity covers master1](../spec.md). Found while working on ticket 07. Blocks 02.

## Problem

The original's disk DMA writes raw MFM into the track buffer (`DiskTrackBuf`, `$1562(a6)`). The port and the oracle copy sectors straight from the ADF and never write MFM, so the runner masks the buffer: from the first `DiskRead` through it until `AllocHook` sees `AllocMem` hand out a block that overlaps it (`re/notes.md`, Masks and checks the runner adds).

That end point is too early. The block allocated over the old buffer doesn't write all of its bytes, so the original's MFM still shows wherever the new owner didn't write, and the port has zeros there. In master1 both track buffers do this:

| Buffer | Live | Shows at |
|---|---|---|
| `$3FF88`..`$43287` | `$1F5`..`$214` | `$452` (from `$41710`), `$458` |
| `$550D0`..`$583CF` | `$2AE`..`$44A` | `$458` (from `$555B2`) |

The bytes look like `A5 45 24 4A 91 49 24 91`: MFM. With ticket 07's sync points these are the only differences the oracle has against master1 through `$46E` (564 bytes at `$452`, 286 at `$458`), and they are parity's first difference (`$452`, tier 2).

## What to decide

- Keep masking each byte of a freed track buffer until something writes it. One way is to snapshot the port's bytes when the mask would end, and keep masking the ones that still hold the snapshot. That misses a write of the same value, which is harmless. The other way is a per-byte written flag behind `wr8`/`wr16`/`wr32`, which is exact but touches every RAM write.
- Or have `DiskIo` in the port write MFM into the track buffer as the original does. That's exact, but it means an MFM encoder only to match bytes nothing reads.

The first option looks right. Record the decision as an ADR next to ADR 0008, and apply the same rule in `tools/oracle.c`, which copies the runner's track rule.

## Acceptance

- [x] `tools/oracle.c` against `work/ref/master1` compares clean through `$46E`.
- [x] Parity's first difference for master1 is no longer in a freed track buffer.
- [x] `mise run test` passes.

## Comments

Done with the snapshot rule (ADR 0010): `residue_take`/`residue_mask` in `src/parity.c`, used by `src/runner.c` and `tools/oracle.c`. The oracle compares clean through `$46E` against master1. Parity's first stop is now `frame 46E: untranslated: routine at $BF24`.
