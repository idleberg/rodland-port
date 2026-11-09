# Parity compares master1's first settled frame

Status: ready-for-agent
Blocked by: 

Spec: [Port routines until parity covers master1](../spec.md).

## What to build

Run the loop from the spec, starting at `TaskRender` (`$4A74`), the first resume point parity can't find. It continues until the port steps from frame 0 to frame `$105` and parity compares that frame without a difference.

This milestone covers the VBL tasks that run every frame (`TaskRender`, `TaskCopperSwap`, `TaskMusic`, the others spawned in `MainInit`, see `re/notes.md`), `TaskGameFlow`'s opening steps, and the loader path behind the first load at frame 3 (`PackLookup`, `Unpack`, `BankLoad` or `MapPackLoad`, whichever the run reaches; `DiskIo` is already a seam).

`TaskMusic` writes Paula registers, so its test also compares the ordered Paula write log (spec story in [port-loop-and-harness](../../port-loop-and-harness/spec.md), Musashi harness).

## Acceptance

- [ ] Parity's first difference or stop is after frame `$105`, and its coverage line shows at least 1 frame compared.
- [ ] Every translated routine has a Musashi differential test, and `mise run test` passes.
- [ ] `## Comments` lists each routine in the order it was translated, with the parity stop after it.
