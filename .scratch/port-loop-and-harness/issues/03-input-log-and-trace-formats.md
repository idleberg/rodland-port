# Input log and reference trace: readers and writers

Status: ready-for-agent
Blocked by:

Spec: [Port loop and verification harness](../spec.md), § Input log format, § Reference trace format, user stories 10–25. Ticket [05](../../runtime-model/issues/05-reference-emulator-and-log.md), [13](../../runtime-model/issues/13-parity-comparison-granularity.md).

## What to build

A small library, shared by the capture driver (writes) and the core and `parity` (read):

- **Input log:**
  - Header: ADF SHA-256, FS-UAE version, `.rec` name.
  - `F <frame> <joy1> <joy0> <ovr> [<key>…]` lines, one per frame from 0, consecutive.
  - `L <frame> <vbls>` lines.
  - Errors name the line number and the reason.
- **The input source:** it answers per frame (JoyPort bytes, key codes, overrun bit) and per `DiskIo` call (VBL count, consumed in order). The core reads input only through this interface.
- **Reference trace:**
  - `trace.txt`: frame, interrupted PC, settled flag.
  - `vars.bin`: `$1F488`..`$23000` per frame at a fixed `$3B78` stride.
  - `chip_<frame>.bin`.
  - Reading the settled flag of a frame, the tier 1 bytes of a frame, and whether a tier 2 dump exists for a frame.
- **Settled rule:** a helper that decides "settled" from an interrupted PC (inside `Yield`, `MainLoop` or `RunTaskList*`, with the routine ranges taken from `re/symbols.txt`), for the capture driver to use.
- **ADF check:** a SHA-256 of the ADF compared with the log header, using a small vendored public-domain implementation if nothing in the build already provides one.

## Acceptance

Unit tests with no game data:
- write a log and read it back unchanged
- malformed lines fail, naming the line number
- a gap in the frame numbers fails
- an ADF hash mismatch is reported
- reading a synthetic trace dir gives the right settled flags and tier 1 slices, and tier 2 exists only for the frames that have a dump
