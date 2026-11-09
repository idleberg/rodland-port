# Fix the $10B4(a6) checksum note

Status: done
Blocked by: 

Found in ticket [09](09-record-master-run.md). Concerns [Copy-protection state](../../runtime-model/issues/12-copy-protection-state.md).

## What to build

`re/notes.md` and runtime-model ticket 12 say the routine at `$4EE4` sums `$100`..`$BD04` into `$10B4(a6)` (`$2053C`). In master1, `$2053C` alternates between `$1F91A` and `$1F510` at every `$BD08` hit from frame 0 on, so it holds a pointer into `Vars` at frame boundaries, not a checksum.

Read `$4EE4` and the writers of `$10B4(a6)` in Ghidra. Find out whether the sum goes somewhere else, or whether it is written once and the slot is then reused, for example as a double-buffer pointer. Name what you find and correct the notes.

## Acceptance

- [x] Where the `$4EE4` sum ends up, and what writes `$10B4(a6)` every frame, are both named in `re/symbols.txt` and described in `re/notes.md` § Copy protection.
- [x] Runtime-model ticket 12's answer gets a short correction under `## Comments`, and the port decision there ("translate the three sums 1:1") still holds or is updated.

## Answer

- **Where the `$4EE4` sum goes:** `TaskCodeSum` (`$4EE4`) is a VBL task. It sums one word per `YieldN(3)` and adds the 16-bit total to `CopperList` (`$10B4(a6)`) once, after about 72,000 frames, then exits. It is 0 on genuine RAM (master1 `chip_0`), so the add is a no-op unless the code is patched.
- **What writes `$10B4(a6)` every frame:** `TaskCopperSwap` (`$4AA8`) swaps `CopperList` / `CopperListOther` (`$10B4` / `$10B0`), which hold the copper lists at `$1F91A` and `$1F510`. That's the alternation seen in ticket 09.
- Also named `CopylockKeyCheck` (`$4F10`). Correction comment added to runtime-model ticket 12; its "translate the three sums 1:1" decision holds.
