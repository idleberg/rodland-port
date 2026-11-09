Type: task
Status: resolved
Blocked by: 

## Question

How long does `TaskMusic`'s one-shot checksum stay in `BankPtrs[0]` (`$20926`, `$149E(a6)`), and does anything read it in that time? Record: the frame where the add happens, the value it leaves, the frame where the bank 0 load overwrites it, and every reader of `$149E(a6)` that can run in between. Then say whether the port reproduces the checksum or masks `BankPtrs[0]` until bank 0 loads.

## Context

- Copylock's key is already settled. In both [FS-UAE record/replay check](11-fsuae-record-replay-check.md) replays, `$60` and `SavedVec60` (`$20922`) hold `$AE3B9CE3` at debugger entry and 50 `VblHandler` hits later. It is a constant, so the port seeds it at both addresses and doesn't mask it.
- Those same dumps show `BankPtrs[0]` = `$0003C580` (a heap pointer) at vsync 2135. One snapshot doesn't show the window before that.
- `$C0` holds the same bootblock code in both replays.
- `TaskMusic` (`$F45A`): see `re/notes.md`. `Vars` is cleared in `Start`, so the value after the add is presumably the checksum itself.

## Steps

1. Static (Ghidra): list every reader of `$149E(a6)` and of `BankPtrs` indexed at 0. Note which of them can run before bank 0 loads.
2. Replay `work/rec/rodland.rec` from a fresh copy, exactly as in ticket 11 (input grab off, hands off the mouse). Use a cmds file of `f bd08`, then repeat `S work/rec/c_bp_<n>.bin 20926 4` + `g` for 3000 frames, then `q`. Generate it with a loop. Debugger entry replays by itself, so this can run AFK.
3. Find the first frame where the value is non-zero and the frame where it becomes a heap pointer. If it is already a pointer at frame 0, the add happened before `$BD08` was installed: use a memwatch on `$20926` from debugger entry instead.

## Answer

Run on 2026-10-31. Static search of `out/main.bin` for `$149E(a6)`, plus a 3000-frame replay of `work/rec/rodland.rec` dumping `$20926` at every `VblHandler` hit (`work/rec/c.cmds`, gitignored).

- **Window not measured.** `BankPtrs[0]` is the heap pointer `$0003C580` at frame 0 and stays so for all 3000 frames. This recording enters the debugger at vsync 2134, after the add and the bank 0 load. The master run (Cmd+D before `$BD08`, see [05](05-reference-emulator-and-log.md)) captures the window anyway, so no new recording was made.
- **Two writers, not one.** `TaskMusic` (`$F482`) adds a rolling 16-bit sum (`rol.w #1` + `add.w`) of `$5DFA`..`$D904`, sign-extended. `$4F10`..`$4F24` adds `(SavedVec60 XOR $51C4631C) + 1`, which is 0 for the real key `$AE3B9CE3`: a Copylock check that corrupts bank 0's pointer if the key is wrong.
- **A third checksum** at `$4EE4` sums `$100`..`$BD04` the same way into `$10B4(a6)` (`$2053C`).
- **The key is at three places:** `$60`, `$3A6A` (the long before `Start`) and `SavedVec60`. It equals `NOT $51C4631C`, so the port derives it from the main image (ADR 0002).
- **Copylock residue:** apart from `$3A6A`, RAM `$100`..`$1F488` at debugger entry matches `out/main.bin` except 10 ciphertext bytes at `$3E6C`..`$3E75`. They are inside the `$10B4` sum's range, not inside `TaskMusic`'s.
- **Readers of `BankPtrs`:** a bank lookup at `$B404` (masks the index, reads the slot, skips 0) and three `lea $149E(a6),a1` near `BankLoad` (`$B43E`, `$B468`, `$B498`). All treat the slot as a bank pointer.

Decision: **reproduce, don't mask.** The port seeds the derived key at all three places, translates the three sums 1:1, and adds nothing to the parity mask. Starting from the frame-0 dump gives it the ciphertext bytes. The boot-path check's residue mask includes `$3E6C`..`$3E75`. If the checksum window ever mismatches, the parity report names `BankPtrs+0` on that frame.

## Comments

**2026-11-09, correction (port-loop-and-harness ticket 13).** `$10B4(a6)` (`$2053C`) is not a checksum slot. It is `CopperList`, the copper list pointer that `TaskCopperSwap` swaps every tick. The third sum is `TaskCodeSum` (`$4EE4`), a VBL task that adds the sum into `CopperList` once, after about 72,000 frames (one word per `YieldN(3)`). On genuine RAM the sum is 0 (master1 `chip_0`: `$0000`; clean `main.bin`: `$3C32`), so the add changes nothing. The decision still holds: translate all three sums 1:1, add no mask. `TaskCodeSum` needs its 1:1 coroutine translation, and runs shorter than 24 minutes never reach the add.
