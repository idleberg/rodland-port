# The frame model accounts for the original's CPU time between loads

Status: done
Blocked by: 

Spec: [Port routines until parity covers master1](../spec.md). Blocks 02.

## Problem

The port does no CPU time. Ticket 01 covered it for loads (`DiskIo` waits for the logged entry frame, then runs `vbls` and `busy`), and the logged input lines the flow up again too. Between those, the original's longer stretches of drawing take frames that the port doesn't, so work lands early. `tools/oracle.c` runs the original itself under the port's frame model and drifts from master1 at the same points (`re/notes.md`, Loads and the original's CPU time):

| Frame | What differs | Why |
|---|---|---|
| `$1CC` on | `$34F8(a6)` (`ColorCycleCount`) 3 ahead, later the copper colours | the title text (`AttractTitle` `$D2DC`..`$D302`) takes `$1C7`..`$1CA` in master1; the clear at `$D302` should land in frame `$1CA` |
| `$241` | the palette mid-fade, `$3509(a6)` | a fade's frames |
| `$28A` | one blit still queued in master1 | a draw's frames |
| `$452`, `$458` | screen bits, a fade | the level setup's frames |
| `$46A` | `InGame` set 4 frames early | the same |

Settledness alone can't place the time. Running the VBLs of the unsettled frames that follow a step before its main passes (the `busy` convention) breaks frames 0..3: there the main list's work itself waits on VBLs (`BlitQueueWait` needs `TaskRender`).

## Decision: sync points in the log

Chosen over a CPU cost model (a lot of work, approximate) and an ADR-0008-style mask (hides real palette and queue bugs, doesn't cover `$452`). It generalises what already works for loads: the port always arrives early, because it does no CPU time, so it waits at a known routine entry until the frame the original got there.

## What to build

1. **Pick the sync routines.** Entries the main list reaches after a CPU-heavy stretch, called from `TaskGameFlow`. Candidates: `WaitTicksAbortable` (`$49F2`, ends the title's text stretch), `FadeIn` (`$BC66`), `FadeOut` (`$BC44`), `BlitQueueWait` (`$BCE8`). Use the oracle to find the smallest set that closes the drift. First add the rule to the oracle with frames taken from master1's dumps by hand (e.g. the `$D302` clear in frame `$1CA`, from `chip_1D5`'s counter), and check it compares clean through `$46E`. Avoid routines VBL tasks call (`WaitTicks`, `Yield`): the log would grow by a line a frame. If an entry is called from a VBL task too, sync only main-list calls (`a5` in `TaskListMain`).
2. **Log format** (`src/reflog.h`/`.c`). Add a line, e.g. `S <frame> <addr>`: the frame each sync routine was entered in, in order, the same way `L` gives `DiskIo`'s. Keep old logs readable: a log with no `S` lines means no syncs. Add a reader that the core calls like `input_load_vbls`: the VBLs to run before going on, or -1 if the next logged sync is for another routine or an earlier frame (out of step).
3. **Capture** (`tools/capture.c`, `src/capture.c`). Add a breakpoint on each sync routine, record the frame of each hit (the `VblHandler` hit count, as `L` lines do), and write the `S` lines. Re-capture master1 (`mise run capture`, FS-UAE replaying `master1.rec`), update `tests/fixtures/master1.log`, and check the new log matches the old one apart from the `S` lines. The re-capture needs FS-UAE and the recording; if the agent can't run it, hand the user the exact command and wait.
4. **Core** (`src/frame.c` or `src/sched.c`): at each translated sync routine's entry (`FadeIn`, `FadeOut`, …, in `gfx.c`/`sched.c`), call the reader and run that many `VblFrame`s, as `DiskIo` does. No log attached (live play): no wait.
5. **Oracle**: apply the same rule at the same entries, so `oracle ... - <out dir>` keeps matching the port.
6. **ADR**: record the decision and the sync set (`docs/adr/0009-…`), and update `re/notes.md` (Loads and the original's CPU time).
7. **Tests**: `reflog` parsing and writing of `S` lines, the reader's out-of-step cases, a capture test like the ones for `L`, and a port test that a sync entered early runs the right VBLs.

## Acceptance

- [x] The decision recorded as an ADR.
- [ ] `tools/oracle.c` against `work/ref/master1` compares clean through `$46E`. Moved to 08: the CPU-time drift is closed, and what's left at `$452` and `$458` is freed track buffer MFM.
- [ ] Parity's first difference or stop for master1 is at or after `$46E` (ticket 02's acceptance). Moved to 08, for the same reason.
- [x] `mise run test` passes.

## Comments

Done as ADR 0009. Sync points are addresses in `TaskGameFlow`'s callers, not routine entries: the fades and `BlitQueueWait` branch back to their own entry each step, and the `$34F8` clear at `$D302` comes before `jsr WaitTicksAbortable`. The set is `$4684`, `$BA5A`, `$D542`, `$4E18`, `$48F4` and `$BC68`, picked by capturing 22 candidates and dropping each in turn in the oracle. Each one is explained in `re/notes.md` (Sync points between loads).

- Log: master1 was re-captured and the fixture updated. It has 21 `S` lines, and `L 213 0 2D` became `L 213 0`, because a load's `busy` is now 0 when a sync point comes before its settled frame (`$4684` in `$23D`). Trace, vars and dumps are unchanged.
- Oracle: it matches master1's tier 1 at every settled frame through `$46E`, and its dumps through `$28A`. At `$452` and `$458` only freed track buffer MFM is left (ticket 08).
- Parity: the first difference is `$452` tier 2 (last good tier 2 frame `$28A`), the same MFM. Before this ticket it was `$1CC`.
- Capture: FS-UAE's replay went wrong from frame 2 with ten sync breakpoints on top of capture's four. Each set of five or six tried replayed exactly.
