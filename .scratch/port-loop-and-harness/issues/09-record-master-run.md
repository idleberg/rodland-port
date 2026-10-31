# Record the first master run and capture it

Status: ready-for-human
Blocked by: 08

Spec: [Port loop and verification harness](../spec.md), § Further Notes; user stories 1–2, 16.

## What to do

The agent writes the checklist and does the diffing. The human records.

1. Record with `fs-uae emu/rodland.fs-uae --record="$PWD/work/rec/master1.rec"` (the full command is in ticket [11](../../runtime-model/issues/11-fsuae-record-replay-check.md)). Press **left Cmd+D during the bootblock or cracktro**, before the click that skips the cracktro, then `g` and play: title, start a game, play into level 1, include one pause, and lose a life. Quit with `q` at a debugger stop.
2. Note the last vsync from the log ("amiga vsync counter = N").
3. Run the capture driver twice. The two logs and traces must be identical.
4. Commit the input log as a fixture, for example `tests/fixtures/master1.log` (it holds no game bytes, per ADR 0002). The `.rec` and `work/ref/master1/` stay local.
5. Record in this ticket: the lowest supervisor `sp` seen across the tier 2 dumps (for ticket 06), what the tier 2 dumps show of the copy-protection window (ticket 12), and the coverage the capture reports.

## Acceptance

- The two capture runs are byte-identical.
- The log fixture is in the tree, ready to commit.
- The measurements above are recorded under `## Answer`.
