# 08: Parity covers levels 17 to 19 and the second boss stage (`master11`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through level 16, then levels 17, 18 and 19, the second boss stage and into the start of level 20. Parity passes the whole run, and live play gets through it with no stop.

- Levels 17 and 19 have the first cell pairs (`LevelCellPair`, `$5D84`).
- The boss stage after level 19 is one kind `$17` (`TaskBoss17`, `$76CC`). Beat it.
- The user records it with `mise run record master11` and notes the last vsync once level 20 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master11` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 07 (`master10`).

- [ ] `master11` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master11` ctest are in, and parity passes the whole run.
- [ ] `LevelCellPair` and `TaskBoss17` are translated.
- [ ] `session1` reaches level 20, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.
