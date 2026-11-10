# The frame model accounts for the original's CPU time between loads

Status: needs-triage
Blocked by: 

Spec: [Port routines until parity covers master1](../spec.md). Blocks 02.

## What to build

The port does no CPU time. Ticket 01 covered it for loads (`DiskIo` waits for the logged entry frame, then runs `vbls` and `busy`), and the logged input lines the flow up again too. Between those, the original's longer stretches of drawing take frames that the port doesn't, so work lands early. `tools/oracle.c` runs the original itself under the port's frame model and drifts from master1 at the same points (`re/notes.md`, Loads and the original's CPU time):

| Frame | What differs | Why |
|---|---|---|
| `$1CC` on | `$34F8(a6)` (`ColorCycle`'s counter) 3 ahead, later the copper colours | the title text (`$D2DC`..`$D302`) takes `$1C7`..`$1CA` in master1 |
| `$241` | the palette mid-fade, `$3509(a6)` | a fade's frames |
| `$28A` | one blit still queued in master1 | a draw's frames |
| `$452`, `$458` | screen bits, a fade | the level setup's frames |
| `$46A` | `InGame` set 4 frames early | the same |

Settledness alone can't place the time. Running the VBLs of the unsettled frames that follow a step before its main passes (the `busy` convention) breaks frames 0..3: there the main list's work itself waits on VBLs (`BlitQueueWait` needs `TaskRender`).

Options seen so far:

- More sync points in the log. Capture logs the entry frame of more routines (`WaitTicksAbortable`, `FadeIn`/`FadeOut`, `BlitQueueWait`), and the port waits there the way `DiskIo` does. Needs new capture breakpoints and a re-capture of master1.
- A CPU cost model in the port (per blit, per character): a lot of work, and approximate.
- An ADR-0008-style mask for the racy state (`$34F8`, copper colours, fade level, blit queue). Cheap, but it hides real palette and queue bugs, and it doesn't cover `$452`.

## Acceptance

- [ ] A decision recorded as an ADR.
- [ ] `tools/oracle.c` against `work/ref/master1` compares clean through `$46E`.
- [ ] Parity's first difference or stop for master1 is at or after `$46E` (ticket 02's acceptance).
