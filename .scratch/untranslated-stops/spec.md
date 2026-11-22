# Spec: close the untranslated stops for a whole one-player game

Status: ready-for-agent

Follows [Playable level 1](../playable-level-1/spec.md), which left "levels beyond the start of level 2" out of scope. The unit of work is the same port loop as in [Port routines until parity covers master1](../port-routines/spec.md) and [Widen parity](../widen-parity/spec.md): run parity, translate what it names, add a Musashi differential test, then run the tests and parity again. This spec adds the master runs that drive the loop through the rest of the game.

## Problem Statement

A player can now go from boot through level 2 with one player. Somewhere in level 3 the game freezes on a stop. The developer has hit two so far, both saved as session logs on 2026-11-16: `LevelPlay scrolled in at $C050` at frame `$16A6`, and `btst past a word at $8C6A` at frame `$1B1D`. About 30 branches still end in `Untranslated`. They include:

- the flow between level blocks (`PlayGame every tenth level`, `$46D2`) and story picture 5 (`$4626`)
- enemy types not seen yet (`TaskEnemy type`, `$6106`), along with `EnemyAppear` held
- the attacks of enemy kinds 2, 8, `$A` and `$D`
- ladders taken by enemies (`TaskLadder taken`)
- level setup and terrain branches: `LevelCellPair`, the `ObjectDraw` and `ObjectExit` variants, the past-column-15 terrain and rod cases, and the bonus floor bit
- music commands and sound effects the driver doesn't handle yet

Each one is a dead game in live play. Later levels, the bosses and the ending are out of reach, and no part of them is checked against the original.

## Solution

New master runs, each picking up where the previous ones stop. The port loop runs on each until its `parity_<run>` ctest passes. Each new run aims at the next stretch of the game: level 3 first (both known stops are there), then each block of levels, the every-tenth-level flow, each boss, and the ending into the high-score table. The story pictures and loading screens in between come along with them.

At the end of this effort, the developer can play a one-player game from boot to the ending in `rodland` without a stop. Every stop site that a one-player game can reach is translated and checked by parity. The sites that are left can't be reached that way, and each one says why.

## User Stories

### Finding the stops

1. As the developer, I want each live stop saved as a session log, as it is today, so that I can reproduce it headless with `parity --session`.
2. As the developer, I want `parity --session` to report the frame and level of a stop, so that I know which stretch a new master run has to cover.
3. As the developer, I want a list of every remaining `Untranslated` site, with the level or flow that reaches it when that's known, so that master runs are planned against what's left rather than found by playing.
4. As the developer, I want stop sites that look unreachable in a one-player game (a disk write retry, a failed allocation, the demo recorder, a record past chip RAM) to be checked against the code and marked as such, so that nobody records a master run chasing them.

### Master runs

5. As the developer, I want a master run that plays into level 3 and through it, so that `LevelPlay`'s scrolled-in branch at `$C050` and the `btst` past a word at `$8C6A` are checked.
6. As the developer, I want one master run per stretch of the game, sized so that one sitting can record it, so that a failed take only costs one stretch.
7. As the developer, I want each run to begin from boot with no floppy overlay, like every master run since widen-parity, so that no run depends on saved state.
8. As the developer, I want each run recorded with `mise run record <run>` and captured with `mise run capture`, so that new runs work the same way as master1..5.
9. As the developer, I want a run that crosses a tenth level, so that the block-transition flow at `$46D2` is checked.
10. As the developer, I want story picture 5 covered by whichever run reaches it, so that the picture flow at `$4626` is checked like pictures 1, 2 and 44.
11. As the developer, I want each boss fought and beaten in a master run, so that the boss's code is checked against the original.
12. As the developer, I want a run that plays the last level into the ending and the high-score entry, so that the end of the game is checked.
13. As the developer, I want deaths and game overs on late levels to be fine in a run, so that recording doesn't need flawless play. The port only has to match what the original did.
14. As the developer, I want the EXTRA bonus taken again on a later level whenever a run happens to complete EXTRA, so that it's checked away from level 1 too.

### The port loop

15. As the developer, I want parity on each new run to stop at the first difference or `Untranslated` site, as it does now, so that each step of the loop is one routine or one branch.
16. As the developer, I want every branch a run reaches translated, whether or not the run aimed at it, as in widen-parity, so that a run's milestone is simply "parity passes".
17. As the developer, I want each newly translated routine or branch covered by a Musashi differential test, so that it's checked against the original's own code over the inputs that matter (ADR 0005).
18. As the developer, I want new music commands and sound effects translated 1:1 onto the Paula register sink like the rest of the driver, so that the sound in later levels is right once a mixer exists (ADR 0007).
19. As the developer, I want CPU-time gaps the machine model lacks to be closed with sync points (ADR 0009), with the `TaskHud` rules (ADR 0012) and with the parity mask, as before, so that a missing translation is never hidden behind a mask.
20. As the developer, I want any new sync point checked against every existing master run, so that fixing one run never breaks another.
21. As the developer, I want a run that starts its game later than frame 0 to use `--from`, as demo1 and master5 do, so that recordings with a cracktro or menu detour still work.
22. As the developer, I want every existing ctest (master1..5, demo1, boot, session1, routines, display) to keep passing after every step, so that later levels don't break earlier ones.

### Live play

23. As the developer, I want the committed session log extended to the furthest stretch closed so far, with its replay ctest, so that live play from boot is checked headless as far as the port goes.
24. As a player, I want to play from boot to the ending with one player and never hit a stop, so that the whole game can be played.
25. As a player, I want the game's own difficulty, timing and scoring on later levels to match the original, so that the port plays like Rodland and not like an approximation.
26. As the developer, I want a live stop on the way to the ending to become its own small master run when no existing run reaches it, as the playable-level-1 spec does, so that each fix is still checked by parity.

### Housekeeping

27. As the developer, I want each run's progress logged under `## Comments` in its ticket (anchors, sync points, stops met and how each was closed), as for master2..5, so that the next session picks up where this one left off.
28. As the developer, I want names found along the way added in Ghidra and exported to `re/symbols.txt`, so that the symbol file stays the single source of truth.
29. As the developer, I want no game bytes, reference dumps or recordings committed, only input logs, so that ADR 0002 holds.
30. As the developer, I want CI to keep passing on Windows and macOS with the new code, and with every new parity ctest skipping cleanly without `work/`, so that portability doesn't rot.

## Implementation Decisions

- **No new modules or seams.** The work is translation inside the existing core modules (flow, level, enemy, player, object, bonus, music), plus a new module only where a whole new subsystem shows up (a boss, say). It follows the existing conventions: original names, flat RAM (ADR 0003), the scheduler as native coroutines (ADR 0006).
- **`Untranslated` stays the way to mark a gap.** Each branch that isn't translated yet keeps calling it with its name and original address. When a branch is translated, its `Untranslated` call is removed in the same change, so the list of remaining sites is always the list in the code.
- **Master runs aim at stretches, not single stop sites.** A run is planned from the stop list and the level structure. Where stops in a stretch are known, it targets them first: level 3 holds the two stops from the 2026-11-16 session logs. Run names continue as `master6`, `master7`, and so on. Each one gets a ticket, a committed input log fixture and a `parity_<run>` ctest that skips without its capture.
- **Unreachable sites stay as named stops.** A site reachable only through failing hardware (the high-score save retry), memory running out (`ObjectAlloc` failing, a score popup record past chip RAM), or the demo recorder (`PlayerReadInput` record) stays an `Untranslated` stop. The ticket that lists the sites says why for each one. The port's `DiskIo` writes always succeed, so the retry is never reached.
- **The scheduler's `resume point` stop** is translated when a run needs a new resume point, like any other site. It isn't widened in advance.
- **Audio translation without output.** New driver commands and sound effects are translated onto the Paula sink. Parity checks their RAM effects, and their register writes are checked in Musashi tests. Audio output is still not part of this spec.
- **The parity mask only grows through an ADR.** A new masked range needs an ADR or an amendment, as with ADRs 0008, 0010, 0011 and 0013.

## Testing Decisions

- **A good test checks behaviour against the original, not the port's internals.** The acceptance check for a stretch is its master run passing parity, which compares chip RAM against reference dumps from the original. A routine-level test runs the original 68000 code on Musashi next to the C translation, and compares RAM, registers and Paula writes over the inputs that matter. No test asserts how the C is structured.
- **Parity runner (existing main seam).** One `parity_<run>` ctest per new master run, which reads its fixture log and `work/ref/<run>/` and skips without them. Prior art: `parity_master2` to `parity_master5`.
- **Musashi differential tests (existing).** One per newly translated routine or branch, in the `routines` ctest. Prior art: `test_extra_bonus`, and the enemy and player tests from widen-parity.
- **Live-log replay (existing).** `session1` replays the committed session log twice. It's extended as stretches close, by cutting a live session log before its first stop, as was done for level 2. Prior art: the `session1` ctest.
- **Display check (existing).** Screenshots of new runs can join the display ctest when a later level uses copper or display features that earlier runs don't. Otherwise nothing changes.
- **CI** runs only what skips cleanly without the ADF and `work/`.

## Out of Scope

- Audio output and the mixer.
- Two-player play: player 2's controls, the two-player menu path and its master runs. Now its own effort: [Two-player play](../two-player/spec.md).
- The demo recorder (`PlayerReadInput` record).
- Any change beyond parity (ADR 0001): fixes, cheats, level select, save states.
- Other releases than the CSL crack.
- Switching parity runs to start from boot.
- Linux builds, signed bundles and installers.

## Further Notes

- Known stops at the start: `stop-20261116-123909.log` (`$16A6`, `LevelPlay scrolled in at $C050`) and `stop-20261116-132454.log` (`$1B1D`, `btst past a word at $8C6A`), both on `LevelIndex` 3 and both in the rodland prefs dir. `tests/fixtures/session1.log` is the second one cut at `$1300`.
- The `Walk` stop (`$CE70`) is Space (key code `$40`) pressed on frame 2 of a walking figure's animation. One player can reach it with the keyboard, so it's in scope. A master run presses Space during a walk-on to cover it. (Later, ticket 04: it's walker 2 on the high-score table, and only a key interrupt landing mid-VBL reaches it, so it's unreachable in practice; translated and Musashi-checked, no master run.)
- Master runs to late levels get long. Parity and capture times grow with them, so splitting a run at a stretch boundary is preferred over one long take. Nothing yet lets a run start partway into a game, so every run still plays from boot through the earlier levels. If that gets too slow to record, it's a decision for a new ADR, not something to work around inside this spec.
- If a stop needs skill the developer doesn't have on the original (a hard boss, say), the run can take as many tries as it needs. Only the take that gets recorded counts.
