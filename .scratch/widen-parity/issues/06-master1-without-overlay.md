# 06: Pass parity on master1's capture without the overlay

Status: ready-for-agent

Spec: [Widen parity to a whole one-player game](../spec.md), user story 4.

**What to build:** ticket 01 re-captured master1 without the floppy overlay into `work/ref/master1nov/`. The oracle matches that capture at every tier 2 dump, but the port doesn't: `parity work/ref/master1nov/input.log work/ref/master1nov` stops at frame `$24C` (tier 1, last good tier 2 `$241`). `FreeListChip+$419` is `CA` where the capture has `D0`, and `FreeListChip+$5C2` is `00 00` where it has `38 11`. The overlay run's timing never reached this branch. See [ticket 01's Answer](01-no-overlay-master-runs.md#answer) for how the two captures differ.

- Diagnose the divergence at `$24C`. It lies between the syncs at `$23D` (`PictureScreen`, `$4684`) and `$24E` (`PictureBlit`, `$BA5A`). The oracle passes, so the fault is in a translation, not the frame model or the capture.
- Fix it with a Musashi differential test for each routine you change, as in the port-routines loop.
- Then run parity on to the end of the clean capture and translate anything else it reaches. The clean run reaches `LoadingScreen` (`S 2AC 4E18`), which the overlay run doesn't.
- Once it passes, make the clean capture master1: move `work/ref/master1nov/` over `work/ref/master1/` and copy its `input.log` to `tests/fixtures/master1.log`. Keep the `REC master1.rec` header.

**Blocked by:** 01.

- [ ] `parity work/ref/master1nov/input.log work/ref/master1nov` passes the whole run.
- [ ] `tests/fixtures/master1.log` and `work/ref/master1/` hold the clean capture.
- [ ] `mise run test` passes, `parity_master1` and `parity_boot` included.

## Comments
