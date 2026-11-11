# DiskIo checks it's serving the logged load

Status: ready-for-agent

Spec: [Port routines until parity covers master1](../spec.md). Found while working on ticket 01.

## Problem

`input_load_vbls` (`src/reflog.c`) pairs each `DiskIo` call with the next `L` line whose frame is at or after the current one. If the port starts a load early, it waits until the logged frame. It never checks that the call is the same load: the `L` line has no sector or count, so a port that reads the wrong pack, or skips or adds a load, gets the wrong timing for that load and every load after it. Parity then fails later with an unrelated-looking difference.

The pairing is right for all of master1 today (ticket 04). This is a safety net for later recordings and port changes. The oracle (`tools/oracle.c`) prints each call's sector and count next to the log line it used.

## What to build

- Capture (`tools/capture.c`, `DISK_IO` breakpoint) reads D1 (sector) and D2 (count) at DiskIo's entry and passes them to `capture_load`.
- `InputLoad` gets `sector` and `count`. The new `L` format is `L <frame> <vbls> <busy> <sector> <count>`: `busy` is always written, even when 0, when sector and count are present, so the field count tells the forms apart. Old 2- and 3-field lines still parse and skip the check.
- `input_load_vbls` takes the sector and count and reports a mismatch. `DiskIo` (`src/frame.c`) stops the core (`CoreStop`) on it, and the oracle exits on it.
- Re-capture `work/ref/master1/` with `mise run capture`, then refresh `tests/fixtures/master1.log` from it. Don't backfill from the oracle's output: that trusts the pairing this ticket is meant to check.

## Acceptance

- [ ] A `DiskIo` call with a sector or count that doesn't match its logged load stops the core with a message naming both.
- [ ] `tests/test_reflog.c` covers the new fields, the old formats, and the mismatch.
- [ ] The re-captured master1 log has a sector and count on every `L` line.
- [ ] Parity still passes all of master1, and `mise run test` passes.
