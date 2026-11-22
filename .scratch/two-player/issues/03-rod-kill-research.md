# 03: How one player kills the other

Status: ready-for-agent

Spec: [Two-player play](../spec.md).

**What to build:** the answer to how one player's rod, or an enemy that player smashed, kills the other player in the original. Find the routine or routines (a rod tip on a player, a carried or thrown enemy landing on one, or both), whether they're translated, and what a master run has to do to set each one off.

- AFK: the disassembly and the C translation, no recording.
- Name what's found, export it to `re/symbols.txt`, and add a note to `re/notes.md`.
- If a case can't happen in the original (no such path), say what in the code rules it out.

**Blocked by:** None (can start immediately).

- [ ] Each way one player kills the other is named, with its address, whether it's translated, and how to set it off in a run, under `## Comments` here and in `re/notes.md`.
- [ ] 05's plan for its kills is updated if the findings change it.
