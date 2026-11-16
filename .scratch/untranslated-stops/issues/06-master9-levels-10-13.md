# 06: Parity covers levels 10 to 13 and picture 3 (`master9`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through the first boss stage, then levels 10 to 13, story picture 3 and into the start of level 14. Parity passes the whole run, and live play gets through it with no stop.

- Kinds 6 and 7 start on level 10; lifts on levels 10 and 12.
- Level 11 has the first path-5 enemies (`$A20E`): smash one to death before every flower is picked.
- Picture 3 shows after level 13.
- The user records it with `mise run record master9` and notes the last vsync once level 14 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master9` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 05 (`master8`).

- [ ] `master9` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master9` ctest are in, and parity passes the whole run.
- [ ] `$A20E`'s bonus is translated.
- [ ] `session1` reaches level 14, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.
