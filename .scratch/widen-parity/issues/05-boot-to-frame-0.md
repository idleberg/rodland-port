# 05: Boot reaches frame 0 (`parity --boot`)

Status: ready-for-agent

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** `parity --boot` runs the port from the bootblock to frame 0 (the first `$BD08` hit), and its RAM matches master1's frame-0 dump under the parity mask. Today it stops at `untranslated: Start at $3A6E`.

- Run the port-routines loop with `parity --boot` until it reaches frame 0 and matches, with a Musashi differential test for each translated routine.
- The Copylock key and the three checksums follow the copy-protection decision (runtime-model ticket 12): reproduced, not masked.
- Change `parity_boot` from expecting `untranslated: Start` to expecting a match.
- The parity runs keep starting from the frame-0 dump. Switching them to boot is out of scope.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 01 (Start every master run without a floppy overlay), which may re-capture master1's frame-0 dump.

- [ ] `parity --boot` reaches frame 0 and matches master1's frame-0 dump under the parity mask.
- [ ] Nothing on the boot path is masked to get past Copylock or the checksums.
- [ ] `parity_boot` expects the match.
- [ ] `mise run test` passes, every parity ctest included.

## Comments
