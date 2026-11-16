# 07: Parity covers levels 14 to 16 (`master10`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through level 13, then levels 14, 15 and 16 and into the start of level 17. Parity passes the whole run, and live play gets through it with no stop.

- Kind 8 starts on level 14: let one swoop (`EnemyAttack kind 8 swoop`, `$887A`).
- Kind `$A` (one on level 15, five on level 16): let one shoot (`EnemyAttack kind $A shot`, `$894E`).
- Level 16 has the first path-6 enemy (`$9F94`): smash it to death before every flower is picked.
- The user records it with `mise run record master10` and notes the last vsync once level 17 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master10` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 06 (`master9`).

- [ ] `master10` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master10` ctest are in, and parity passes the whole run.
- [ ] Kind 8's swoop, kind `$A`'s shot and `$9F94`'s bonus are translated.
- [ ] `session1` reaches level 17, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.
