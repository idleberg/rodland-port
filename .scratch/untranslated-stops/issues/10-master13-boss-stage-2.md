# 10: Parity covers levels 25 to 29 and the third boss stage (`master13`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through level 24, then levels 25 to 29, the third boss stage and into the start of level 30. Parity passes the whole run, and live play gets through it with no stop.

- Kinds `$C` and `$D` start on level 25: let a kind `$D` shoot (`EnemyAttack kind $D shot`, `$88CE`).
- Level 27 has the first bobbers.
- The boss stage after level 29 is one kind `$18` (`TaskBoss18`, `$70AC`). Beat it.
- The user records it with `mise run record master13` and notes the last vsync once level 30 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master13` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 09 (`master12`).

- [ ] `master13` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master13` ctest are in, and parity passes the whole run.
- [ ] Kind `$D`'s shot and `TaskBoss18` are translated.
- [ ] `session1` reaches level 30, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.
