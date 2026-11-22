# 05: Two players (`master17`)

Status: ready-for-agent

Spec: [Two-player play](../spec.md).

**What to build:** a two-player master run from boot with no floppy overlay. Both players join from the menu and play several levels. Each kills the other at least once with a smashed enemy, the only way (03): on a normal level, smash a fresh enemy once while the other player stands 29 to 55 px behind you on the same floor. Add a "kills between players" anchor for each. One player goes to game over while the other plays on; the run records whether the first can rejoin. Then both go to game over and enter names at once. Parity passes the whole run, and a live two-player game gets from boot to the high-score table with no stop.

- The user records it with `mise run record master17` and notes the last vsync once the high-score table shows. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, each kill between players, each game over, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master17` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012, 0016), checked against every other run.
- Put what the run shows about rejoining and the two name entries into `re/notes.md`, and any new terms into `GLOSSARY.md`.
- Keep a live two-player session as a fixture, `session1` extended or a new `session2`, with a replay ctest.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 03 (How one player kills the other), 04 (Player 2 alone).

- [ ] `master17` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master17` ctest are in, and parity passes the whole run.
- [ ] Whether a player out can rejoin, and how the two name entries run, are in `re/notes.md`.
- [ ] The user plays a live two-player game from boot to the high-score table with no stop, and its session replays under its ctest.
- [ ] `mise run test` passes, every parity ctest included.
