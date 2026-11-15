# 05: Boot reaches frame 0 (`parity --boot`)

Status: done

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** `parity --boot` runs the port from the bootblock to frame 0 (the first `$BD08` hit), and its RAM matches master1's frame-0 dump under the parity mask. Today it stops at `untranslated: Start at $3A6E`.

- Run the port-routines loop with `parity --boot` until it reaches frame 0 and matches, with a Musashi differential test for each translated routine.
- The Copylock key and the three checksums follow the copy-protection decision (runtime-model ticket 12): reproduced, not masked.
- Change `parity_boot` from expecting `untranslated: Start` to expecting a match.
- The parity runs keep starting from the frame-0 dump. Switching them to boot is out of scope.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 01 (Start every master run without a floppy overlay), which may re-capture master1's frame-0 dump.

- [x] `parity --boot` reaches frame 0 and matches master1's frame-0 dump under the parity mask.
- [x] Nothing on the boot path is masked to get past Copylock or the checksums.
- [x] `parity_boot` expects the match.
- [x] `mise run test` passes, every parity ctest included.

## Comments

Translated, one line each (Musashi: `test_boot` in `tests/test_routines.c`, unless noted):

- Bootblock: the main image unpacked to `$100` from the ADF (`disk_unpack`, already translated). Parity only.
- Cracktro decruncher (`disk_crack_unpack`, `$68000`): only to read the crack stub's 10 bytes off the ADF. `test_disk` checks it against a separate decrunch that matched master1's `chip_0` at `$68000`.
- `Start` (`$3A6E`), `HardwareInit` (`$4F26`): parity only (COLOR00 and the CIA have no model in the harness).
- `VarsClear` (`$4B26`), run on the bootblock's stack, since it clears the supervisor stack in `Vars`.
- `Copylock` (`$3A92`): not translated, its effects are. Key at `$60` and `$3A6A`, and the stub's 10 bytes at `$3E6C`. They were thought to be Copylock residue, but the crack's stub at `$CC` writes them. Parity only.
- `MainInit` (`$43BA`), `KeyboardInit` (`$B8B2`): parity only. `MemInit` and `TaskListsInit` (already translated) are re-run in `test_boot` in MainInit's order.
- `InstallVblHandler` (`$BD98`).
- `CopperInit` (`$BB26`) with `CopperListInit` (`$BB64`), `QueueInit` (`$C40E`), `CopperPlanesSet` (`$BACC`).
- `TextInit` (`$C474`) with `TextPlanesSet` (`$BAFE`), and the palette at `$BA9E`.
- `AudioInit` (`$E80C`).
- `TaskGameFlow` (`$4412`) from its entry: `TileMasksBuild` (`$5EBC`), `PlayersInit` (`$B19E`)/`PlayerInit` (`$B1EA`), the five spawns and `TitleScreen` (`$4C5C`), two main-list passes.

Two findings:

- **TaskHud's place at frame 0 is CPU time.** It's at `$AEE6`, five draws in, before the first VBL. `parity_boot` syncs it to the trace like any parity run (ADR 0012).
- **Boot residue is masked, by rule (ADR 0013).** That covers everything below `$100` except `$60`, `$68` and `$6C`, plus the free heap's block bodies and both copper lists' bitplanes, not yet drawn at frame 0 (master1 has 3 stray bytes at `$31D21`). The key and the stub's bytes are compared. Dropping either shows up by name.

`parity --boot` also matches `master1nov`, `master2` and `master3`. It doesn't match `demo1`, because demo1's frame 0 caught `FadeIn` mid-step, which is why `parity_demo1` starts `--from 2`.
