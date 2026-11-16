# 01: Stop-site survey and run plan

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md).

**What to build:** a list of every remaining `Untranslated` site, each with what reaches it in a one-player game (a level, a flow such as a block transition, picture or ending, or an input) or, for an unreachable one, the reason. The game's structure, read from the code: how many levels there are, where the every-tenth-level flow (`$46D2`) and picture 5 (`$4626`) come, where each boss is and how the game ends. From that, a plan of master runs, one per stretch, sized so one sitting can record it, and a ticket file for each run after 03.

- AFK: Ghidra and the C translation, no recording. Name what's found, export it to `re/symbols.txt`, and put notes in `re/notes.md`.
- The list goes under `## Comments` here, one line per site: name, address, what reaches it, and which planned run covers it.
- For each site marked unreachable (spec: the high-score save retry, `ObjectAlloc` failing, a score popup record past chip RAM, the demo recorder), say what in the code rules it out. Leave its `Untranslated` call in place.
- The new run tickets follow 02 and 03: what the run plays, the stops it should reach, the record/capture/parity steps, blocked by the run before it. If the structure changes 03's scope, re-scope or split 03 too.

**Blocked by:** None (can start immediately).

- [ ] Every `Untranslated` site in the code is listed with what reaches it, or why nothing does.
- [ ] The game's level count, block transitions, story pictures, bosses and ending are in `re/notes.md`, with addresses.
- [ ] A ticket file exists for each planned master run after 03, with its blocking edge.
- [ ] `re/symbols.txt` round-trips (import, then export, gives no diff).
