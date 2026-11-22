# Spec: widen parity to a whole one-player game

Status: ready-for-agent

Follows [Port routines until parity covers master1](../port-routines/spec.md). That spec's loop is the unit of work here too: run parity, translate what it names, add a Musashi differential test, run the tests and parity again. This spec adds master runs to drive that loop, plus the boot path.

## Problem Statement

Parity passes all of master1, but master1 only shows one stretch of the game: the attract mode, starting a game, part of level 0 and one death. About 60 branches still stop as `Untranslated`: demo playback, clearing a level, the next level's setup, game over, the high-score entry and more. The boot path still stops at `Start`, so every parity run starts from master1's frame-0 dump. A playable level 1 needs all of that code, and none of it is checked against the original yet.

There's also a hidden input to every master run. FS-UAE keeps a floppy write overlay for this config, and any high score the original game saves goes into it. Later replays then read that saved score back, while the port always reads the clean ADF. master1 was recorded with an overlay present.

## Solution

Four new targets for the port loop, each with its own milestone:

- **`demo1`**: a master run with no input. The attract mode runs through both demos and returns to the title screen.
- **`master2`**: clear level 0, then reach level 1's `InGame` and play it for about 10 s.
- **`master3`**: lose every life on level 0, enter a high score at game over, and return to the attract mode with the new score on the table.
- **Boot**: `parity --boot` runs from the bootblock to frame 0 and matches master1's frame-0 dump under the parity mask.

Before any of these, recording and capturing start every master run with no overlay, and master1 is re-captured that way to show it never depended on one.

When the effort is done, parity covers a whole one-player game on level 0: clearing it, the start of level 1, game over, the high-score entry, the attract demos and boot. Every run keeps passing.

## User Stories

### Master run hygiene

1. As the developer, I want recording a master run to be one `mise run record <run>` command, so that I never assemble an FS-UAE command line by hand.
2. As the developer, I want the record step to delete the config's floppy write overlay before FS-UAE starts, so that the original game reads the same clean high-score sector the port reads.
3. As the developer, I want the capture driver to delete the same overlay before each replay, so that a replay can't pick up writes from the recording or from an earlier replay.
4. As the developer, I want master1 re-captured without an overlay and checked against the committed fixture, so that I know whether the overlay leaked into master1.
5. As the developer, I want every new master run recorded only after the overlay cleanup is in, so that no run depends on saved state.

### Attract demos (`demo1`)

6. As the developer, I want a master run with no input that leaves the attract mode running through both demos, so that demo playback is checked without anyone playing.
7. As the developer, I want the run to end back on the title screen after the second demo, so that the return from a demo into the attract mode is covered too.
8. As the developer, I want demo stream playback translated (`DemoStreamStart`, `$B34E`, and `PlayerReadInput` playback, `$B3A0`), so that the port plays the demos from the main image's streams like the original.
9. As the developer, I want the demos' two-player streams to exercise the second player's code, so that two-player branches the demos take are covered in this effort.
10. As the developer, I want a demo with a death in it to be fine, so that I don't have to pick runs where the demos happen to go well. The original replays the same stream, and the port only has to match what it does.

### Level 0 clear (`master2`)

11. As the developer, I want a master run that clears level 0, so that the level-clear sequence is checked.
12. As the developer, I want that run to continue into level 1's `InGame` and about 10 s of play, so that the level-0 → level-1 transition and level 1's setup are checked without needing level-1 skill.
13. As the developer, I want the branches of `LevelPlay`'s setup that only other levels take translated, so that level 1's record, map pack, map and enemies load like the original.

### Game over and high score (`master3`)

14. As the developer, I want a master run that loses every life on level 0, so that the game-over sequence is checked.
15. As the developer, I want that run to enter a high score, so that the high-score entry and its input are checked.
16. As the developer, I want the run to end back in the attract mode with the new score on the table, so that the table's update and its display are checked.
17. As the developer, I want the high-score save's `DiskIo` call paired with its logged load and checked like any other, so that the save stays a no-op in the port without slipping out of step with the log.

### Boot

18. As the developer, I want `parity --boot` to run from the bootblock to frame 0, so that the port no longer needs a reference dump to start.
19. As the developer, I want the booted frame 0 compared against master1's frame-0 dump under the parity mask, so that boot is checked like any other frame.
20. As the developer, I want the Copylock key reproduced on the boot path, so that boot follows the copy-protection decision (reproduced, not masked).

### Keeping parity green

21. As the developer, I want every master run to have its own fixture log and its own `parity_<run>` ctest, so that a failure names the run it came from.
22. As the developer, I want `mise run test` to run every master run's parity, so that translating for one run can't quietly break another.
23. As the developer, I want each milestone's ticket to log one line per translated routine, as port-routines did, so that progress and the next stop are visible.
24. As the developer, I want the agent to hand me the exact record and capture commands and wait, so that the runs that need me playing are clear about what I do.

## Implementation Decisions

### Milestones and order

One ticket per milestone, in this order:

1. Overlay cleanup and master1 re-capture. It blocks every later capture.
2. `demo1`.
3. `master2`.
4. `master3`.
5. Boot.

The demos come first because they need no playing skill and mostly reuse translated in-game code. The level clear opens up the most new code. Game over and the high-score entry build on solid level code. Boot doesn't depend on the in-game work, so it goes last.

A milestone is done when its own parity ctest passes and every other ctest still passes.

### Master runs

- Each run is a master run in the glossary's sense: an FS-UAE recording, its config and the ADF hash. A capture replay turns it into an input log and reference dumps, as in port-loop-and-harness ticket 09.
- Each run is short and aimed at its milestone, so it fails independently and is cheap to re-capture. No long run covers several milestones.
- The user plays every recording. The agent gives the exact `record` and `capture` commands (run name and decimal last vsync) and waits. The last vsync for each run is read off while recording, as for master1.
- Recordings and `work/ref/<run>/` stay local. Fixture logs are committed, refreshed from the capture and never from the oracle's output.
- Each run's anchors (first `InGame`, last frame, settled frames, tier 2 dumps) are measured from its capture and recorded in its ticket, like the port-routines anchor table.

### Overlay cleanup

- FS-UAE keeps a floppy write overlay for the config, named after the ADF, under its save-states directory. Both the new `record` task and the capture driver delete it before FS-UAE starts.
- That's simpler than giving the port a matching high-score table. It also keeps the loader decision intact: disk writes are no-ops in the port, and every run starts from the clean ADF.
- The re-capture uses the existing master1 recording and the same last vsync as ticket 06 (2621). If the new capture's log or dumps differ from the committed fixture and the existing capture, the ticket records what differed and why before master1 is re-fixed.

### Boot

- Boot is done when `parity --boot` reaches frame 0 (the first `$BD08` hit) and matches master1's frame-0 dump under the parity mask.
- The Copylock key and the three checksums follow the copy-protection decision (runtime-model ticket 12), so nothing on the boot path is masked to get past them.
- `parity_boot` changes from expecting `untranslated: Start` to expecting a match.

## Testing Decisions

- A good test checks the port against the original at the highest seam that can see the behaviour: RAM after a frame, not the steps a routine takes to get there.
- **Parity runner (main seam).** Each master run gets a `parity_<run>` ctest next to `parity_master1`, reading its fixture log and `work/ref/<run>/`, and skipping when the capture isn't present. `parity_boot` checks the booted frame 0. This is the acceptance seam for every milestone.
- **Musashi differential tests.** One per newly translated routine, running the original and the translation on the same RAM (ADR 0005), the same as in the port-routines loop.
- **Capture driver.** One case in the capture driver's tests checks that it removes the overlay before it starts FS-UAE. The `record` task is a thin wrapper and gets no test of its own: the master1 re-capture is its check.
- No new seams.

## Out of Scope

- The demo recorder (holding down at demo start, `PlayerReadInput` record at `$B3BC`). It's a developer feature players never use.
- A two-player master run (two-player selection from the menu, two-player game over and continue). It gets its own run later, before two-player play ships. Until then, only the two-player branches the demos take are translated. Now its own effort: [Two-player play](../two-player/spec.md).
- Switching parity runs to start from boot instead of the frame-0 dump. The dump start stays because it's faster and isolates failures.
- Levels beyond the start of level 1.
- Display, audio output, live input and the playable executable (PLAN.md's first playable milestone has its own spec).
- Everything after parity (ADR 0001).

## Further Notes

- Decisions come from the grilling session on 2026-11-11, which followed the port-routines effort's close.
- The term **Master run** was added to `GLOSSARY.md` in that session.
- If a run reaches a branch that no milestone here was aimed at, translate it anyway: the milestone is defined by its run passing, not by a list of routines.
