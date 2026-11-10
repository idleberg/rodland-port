# DiskIo checks it's serving the logged load

Status: needs-triage

Spec: [Port routines until parity covers master1](../spec.md). Found while working on ticket 01.

## Problem

`input_load_vbls` (`src/reflog.c`) pairs each `DiskIo` call with the next `L` line whose frame is at or after the current one. If the port starts a load early, it waits until the logged frame. It never checks that the call is the same load: the `L` line has no sector or count, so a port that reads the wrong pack, or skips or adds a load, gets the wrong timing for that load and every load after it. Parity then fails later with an unrelated-looking difference.

Within master1's first `$105` frames the pairing is right. The oracle (`tools/oracle.c`) prints each call's sector and count next to the log line it used.

## What to build

- Have capture record the sector and count in each `L` line, after `<busy>` or in its place. Keep the old format readable, like `busy` is.
- Make `input_load_vbls` take the sector and count, and have `DiskIo` stop the core (`CoreStop`) when they don't match the logged load.
- Backfill `tests/fixtures/master1.log` and `work/ref/master1/input.log`, or re-capture them.

## Acceptance

- [ ] A `DiskIo` call with a sector or count that doesn't match its logged load stops the core with a message naming both.
- [ ] `tests/test_reflog.c` covers the new field and the mismatch.
- [ ] Parity on master1 still gets to `$106`, and `mise run test` passes.
