# 11: Parity covers levels 30 to 34 (`master14`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through the third boss stage, then levels 30 to 34 and into the start of level 35. Parity passes the whole run, and live play gets through it with no stop.

- Level 30 has lifts, bobbers, cell pairs and a path-6 enemy at once; level 31 bobbers again.
- Nothing in 01's list is new here, so whatever parity names is the work.
- The user records it with `mise run record master14` and notes the last vsync once level 35 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master14` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 10 (`master13`).

- [ ] `master14` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master14` ctest are in, and parity passes the whole run.
- [ ] `session1` reaches level 35, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.
