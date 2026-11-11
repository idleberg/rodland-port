# DiskIo checks it's serving the logged load

Status: done

Spec: [Port routines until parity covers master1](../spec.md). Found while working on ticket 01.

## Problem

`input_load_vbls` (`src/reflog.c`) pairs each `DiskIo` call with the next `L` line whose frame is at or after the current one. If the port starts a load early, it waits until the logged frame. It never checks that the call is the same load: the `L` line has no sector or count, so a port that reads the wrong pack, or skips or adds a load, gets the wrong timing for that load and every load after it. Parity then fails later with an unrelated-looking difference.

The pairing is right for all of master1 today (ticket 04). This is a safety net for later recordings and port changes. The oracle (`tools/oracle.c`) prints each call's sector and count next to the log line it used.

## What to build

- Capture (`tools/capture.c`, `DISK_IO` breakpoint) reads D1 (sector) and D2 (count) at DiskIo's entry and passes them to `capture_load`.
- `InputLoad` gets `sector` and `count`. The new `L` format is `L <frame> <vbls> <busy> <sector> <count>`: `busy` is always written, even when 0, when sector and count are present, so the field count tells the forms apart. Old 2- and 3-field lines still parse and skip the check.
- `input_load_vbls` takes the sector and count and reports a mismatch. `DiskIo` (`src/frame.c`) stops the core (`CoreStop`) on it, and the oracle exits on it.
- Re-capture `work/ref/master1/` by replaying the existing recording, not by playing again: `mise run capture work/rec/master1.rec master1 2621` (decimal last vsync, the same as in port-loop-and-harness ticket 12). Keep your hands off the mouse and keyboard while it runs. Then refresh `tests/fixtures/master1.log` from it, and check that the new log matches the old one apart from the extra fields on `L` lines. Don't backfill from the oracle's output: that trusts the pairing this ticket is meant to check. The re-capture needs FS-UAE and the recording. If the agent can't run it, hand the user the exact command and wait.

## Acceptance

- [x] A `DiskIo` call with a sector or count that doesn't match its logged load stops the core with a message naming both.
- [x] `tests/test_reflog.c` covers the new fields, the old formats, and the mismatch.
- [x] The re-captured master1 log has a sector and count on every `L` line that reads the disk (see Answer).
- [x] Parity still passes all of master1, and `mise run test` passes.

## Answer

Re-captured on 2026-11-11, last vsync 2621. The new log differs from the old one only in its `L` lines: 16 of the 19 gained a sector and count.

The other 3 (frames `$189`, `$213`, `$449`) are `DiskMotorOff`'s `DiskIo(0, 0, …)` calls. With count 0, DiskIo fails before it seeks, and they are logged in the old form and not checked. `count == 0` is what marks a load as unchecked, which also lets zero-filled test loads match any call.

`tests/fixtures/master1.log` is refreshed from the capture. `mise run test` passes 13/13, `parity_master1` included, so every disk-reading `DiskIo` call the port makes matches its logged sector and count. `test_reflog.c` covers the fields and the mismatch, `test_capture.c` the D1/D2 parse, and `test_frame.c` the `CoreStop` message.
