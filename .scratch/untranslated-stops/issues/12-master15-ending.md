# 12: Parity covers the last levels, the last boss and the ending (`master15`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through level 34, then levels 35 to 39, story picture 4, the last boss stage, and on through the ending into the high-score entry. Parity passes the whole run, and live play gets through it with no stop.

- Picture 4 shows after level 39, before the boss stage.
- The last boss is one kind `$19` (`TaskBoss19`, `$6106`). Beating it sets `GameWon` (`$633C`), which ends the game: picture 5 (`PlayGame picture 5`, `$4626`), `GameOverScreen` and the high-score entry. Enter a name and let the table show.
- 01 couldn't tell from the code whether "Please Try Again" shows after a win; this run shows it.
- The user records it with `mise run record master15` and notes the last vsync once the high-score table shows. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master15` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 11 (`master14`).

- [ ] `master15` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master15` ctest are in, and parity passes the whole run.
- [ ] `TaskBoss19` and `PlayGame picture 5` (`$4626`) are translated.
- [ ] The user plays live from boot to the ending with no stop.
- [ ] `mise run test` passes, every parity ctest included.
