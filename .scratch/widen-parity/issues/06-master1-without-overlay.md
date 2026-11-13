# 06: Pass parity on master1's capture without the overlay

Status: done

Spec: [Widen parity to a whole one-player game](../spec.md), user story 4.

**What to build:** ticket 01 re-captured master1 without the floppy overlay into `work/ref/master1nov/`. The oracle matches that capture at every tier 2 dump, but the port doesn't: `parity work/ref/master1nov/input.log work/ref/master1nov` stops at frame `$24C` (tier 1, last good tier 2 `$241`). `FreeListChip+$419` is `CA` where the capture has `D0`, and `FreeListChip+$5C2` is `00 00` where it has `38 11`. The overlay run's timing never reached this branch. See [ticket 01's Answer](01-no-overlay-master-runs.md#answer) for how the two captures differ.

- Diagnose the divergence at `$24C`. It lies between the syncs at `$23D` (`PictureScreen`, `$4684`) and `$24E` (`PictureBlit`, `$BA5A`). The oracle passes, so the fault is in a translation, not the frame model or the capture.
- Fix it with a Musashi differential test for each routine you change, as in the port-routines loop.
- Then run parity on to the end of the clean capture and translate anything else it reaches. The clean run reaches `LoadingScreen` (`S 2AC 4E18`), which the overlay run doesn't.
- Once it passes, make the clean capture master1: move `work/ref/master1nov/` over `work/ref/master1/` and copy its `input.log` to `tests/fixtures/master1.log`. Keep the `REC master1.rec` header.

**Blocked by:** 01.

- [x] `parity work/ref/master1nov/input.log work/ref/master1nov` passes the whole run.
- [x] `tests/fixtures/master1.log` and `work/ref/master1/` hold the clean capture.
- [x] `mise run test` passes, `parity_master1` and `parity_boot` included.

## Comments

### Diagnosis (2026-11-13)

Not a translation bug. The oracle's 0-differences were tier 2 only; `$24C` is a tier 1 frame the oracle never compares. Parity against the oracle's own reference (`oracle … 6A9 - <out>`) passes the whole clean run, so the port matches the original under the frame model.

The bytes are the first blit queue: `FreeListChip+$419` is the low byte of its write pointer (`$1F91E`), `+$5C2` its first entry (`$1FACA`). In the original, `PictureShow`'s first `ScreenClear` (`$D4FC`, return `$D500`) comes after `TextToLists` (`$D4CE`), which takes CPU time the port doesn't model. On the Amiga the clear's queued blit (`$3811`) is still waiting at the `$24C` vsync. In the port and the oracle it's queued and run within `$24B`.

Fix (ADR 0009): sync point `$D4FC`, `PictureShow`'s `bsr ScreenClear`, once a page. It replaces `$D542`, which it makes redundant, so capture still sets nine breakpoints. Checked with hand-placed `S` lines (`S 24B/266/284 D4FC` in master1nov, `S 766/805/8DE/997/148B/152A/1603/16BC D4FC` in demo1, the `D542` lines dropped): parity passes master1nov to `$6A9` (482/1706 frames) and demo1 as before (4146/7332). The oracle matches master1nov at every dump, and demo1 at every dump but the ADR 0011 byte, as at HEAD. Nothing else needed translating: the run through `LoadingScreen` to `$6A9` passes.

Re-captured with the new set (`master1d4fc`, `demo1d4fc`): both logs are line for line the hand-placed ones, every chip dump matches the earlier captures, parity passes both, and the oracle's leftovers are HEAD's (ADR 0011). Now `work/ref/master1` and `work/ref/demo1`, and the fixtures. The old captures are `work/ref/master1overlay` (still the routine tests' RAM source: they load its `chip_458` and `chip_524`) and `work/ref/demo1pre-d4fc`.
