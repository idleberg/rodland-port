# Fix the $10B4(a6) checksum note

Status: ready-for-agent
Blocked by: 

Found in ticket [09](09-record-master-run.md). Concerns [Copy-protection state](../../runtime-model/issues/12-copy-protection-state.md).

## What to build

`re/notes.md` and runtime-model ticket 12 say the routine at `$4EE4` sums `$100`..`$BD04` into `$10B4(a6)` (`$2053C`). In master1, `$2053C` alternates between `$1F91A` and `$1F510` at every `$BD08` hit from frame 0 on, so it holds a pointer into `Vars` at frame boundaries, not a checksum.

Read `$4EE4` and the writers of `$10B4(a6)` in Ghidra. Find out whether the sum goes somewhere else, or whether it is written once and the slot is then reused, for example as a double-buffer pointer. Name what you find and correct the notes.

## Acceptance

- [ ] Where the `$4EE4` sum ends up, and what writes `$10B4(a6)` every frame, are both named in `re/symbols.txt` and described in `re/notes.md` § Copy protection.
- [ ] Runtime-model ticket 12's answer gets a short correction under `## Comments`, and the port decision there ("translate the three sums 1:1") still holds or is updated.
