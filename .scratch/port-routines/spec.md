# Port routines until parity covers master1

Follows [Port loop and verification harness](../port-loop-and-harness/spec.md), which built the harness and left translation itself out of scope ("the port loop's unit of work").

## The loop

1. `build/parity tests/fixtures/master1.log work/ref/master1` stops at the first thing the port can't do. That's either `untranslated: resume point at $addr` / `untranslated: <name> at $addr`, or the first frame with an unmasked RAM difference.
2. Translate the named routine into C at its original addresses (ADR 0003). If it yields, also add its resume points to `ResumePoints` in `src/sched.c` (ADR 0006, `re/notes.md` § Resuming tasks).
3. Add one Musashi differential test that runs the original and the translation on the same RAM (ADR 0005, `tests/diff.h`).
4. `mise run test`, then run parity again.

There's one ticket per milestone, not per routine, because each parity run names the next routine. A milestone is reached when parity gets past a measured point in master1. Each ticket logs progress under `## Comments`, one line per translated routine:

```
- `TaskRender` ($4A74): parity now stops at frame $0, `untranslated: … at $…`
```

## Anchors in master1

Measured from `work/ref/master1` (ticket 12 capture):

| What | Frame |
|---|---|
| First `DiskIo` load (`L 3 2B`) | `$3` |
| First settled frame | `$105` |
| `InGame` (`$229A6`) first set | `$46E` |
| Last frame | `$6A9` |
| Settled frames / tier 2 dumps | 454 / 32 |

## Out of scope

- The boot path (`parity --boot`, stops at `Start`). It gets its own effort once the main loop runs.
- Display, audio output and input devices beyond the existing seams. Parity compares RAM only.
