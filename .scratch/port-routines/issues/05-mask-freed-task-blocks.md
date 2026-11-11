# Parity ignores what ended tasks leave in their freed blocks

Status: done

Spec: [Port routines until parity covers master1](../spec.md). Found while working on ticket 01.

## Problem

A task that ends through `TaskExit` (`$4F0C` in `TaskCodeSum`) frees its block, but its stack bytes stay in that block: the original's saved registers and return addresses, from `+$E` to `+$111`. The port's tasks run in C and never write those bytes. While the block is live the parity mask covers them (ADR 0008's task-stack range), but once it's freed the mask no longer applies, so parity reports them as differences.

It doesn't show up in frames 0–`$105`. The `TaskCodeSum` Musashi test hit it, and `tests/test_routines.c` works around it by copying those bytes from the original's run. In game the SFX coroutines start and end all the time, so they will hit it. See `re/notes.md`, under the mask notes.

## What to decide

- Mask a freed task block's stack range until the block is reused. This needs the parity side to remember freed task blocks, or the free list to say a block was a task's.
- Or have `TaskExit` in the port write what the original leaves behind. That's hard, because the bytes are 68k register state the C code doesn't have.

The first option looks right. Record the decision as an ADR next to ADR 0008.

## Acceptance

- [x] A task that ends doesn't cause a parity difference in its freed block.
- [x] The `TaskCodeSum` test no longer copies the stack bytes across (nor does `TaskLoading`'s).
- [x] `mise run test` passes.

## Answer

The first option, done while working on ticket 03, where master1's first sound effect task blocked parity at `$4D4`. `TaskExit` calls `TaskExitHook`, and the runner and the Musashi harness record the block's `+$E..+$111` in ADR 0010's `Residue`. See [ADR 0011](../../../docs/adr/0011-mask-ended-tasks-stacks.md).
