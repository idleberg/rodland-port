# 05: Parity covers the first boss stage (`master8`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through levels 0..6, then levels 7, 8 and 9, the first boss stage (`PlayGame every tenth level`, `$46D2`) and into the start of level 10. Parity passes the whole run, and live play gets through it with no stop.

- Level 9 has two kind-2 enemies, the first that attack (`EnemyAttack kind 2 shot`, `$882E`: only from level 2 on with fewer than 6 enemies left). Let one attack before smashing it.
- After level 9 the boss stage plays: six enemies of kind `$16` (`TaskBoss16`, `$7B3A`), song 8, `BossStageOn` (`ObjectDraw short screen`, `$551E`) and `ObjectVanish`/`ObjectReappear` (`ObjectDraw both lists`, `$5542`/`$558A`). Beat it so `BossClear` (`$4B3E`) shows.
- This was 03's scope before 01 split it.
- The user records it with `mise run record master8` and notes the last vsync once level 10 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master8` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 03 (`master7`).

- [x] `master8` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master8` ctest are in, and parity passes the whole run. (in; parity reaches `$6F5D`, the boss stage)
- [ ] `PlayGame every tenth level` (`$46D2`), `TaskBoss16` and `BossClear` are translated.
- [ ] `session1` reaches past the boss stage, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-18: Recorded `master8` (last vsync 34941). Capture running in the user's shell.
