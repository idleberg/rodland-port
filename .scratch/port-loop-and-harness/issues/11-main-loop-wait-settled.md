# Count the main loop's wait after MapPackFree as settled

Status: ready-for-agent
Blocked by: 

Spec: [Port loop and verification harness](../spec.md), user story 20 (settled frames). Found in ticket [09](09-record-master-run.md).

## What to build

Only 16 of master1's 1706 frames are settled, so parity checks almost nothing. Bucketing the trace's interrupted PCs by nearest preceding code symbol gives 734 × `MapPackFree`, 390 × `Unpack`, 207 × `CiaDelay`, 139 × `DiskIo`, 122 × `CiaTimerPoll`, 12 × `Yield`. The 734 most likely sit in unnamed code just after `MapPackFree`.

1. In Ghidra, find and name the code those PCs fall in (`mise run symbols-export`). Note what it does in `re/notes.md`.
2. Decide whether a frame interrupted there has the same state at every hit, the way a frame interrupted in `Yield`, `MainLoop` or `RunTaskList*` does: a main-list wait or idle point, not the middle of a computation.
3. If it does, add its PC range to the capture's settled rule, with a unit test. If it doesn't, record why under `## Answer` and leave the rule alone.

Loader frames (`Unpack`, `DiskIo`, `Cia*`) stay unsettled by design ([Loader to pack reads](../../runtime-model/issues/10-loader-to-pack-reads.md)).

## Acceptance

- [ ] The code is named in `re/symbols.txt` and described in `re/notes.md`.
- [ ] The decision and its reason are under `## Answer`.
- [ ] If the rule changed: a unit test shows a PC in the new range counts as settled and one just outside doesn't. `mise run test` passes.
