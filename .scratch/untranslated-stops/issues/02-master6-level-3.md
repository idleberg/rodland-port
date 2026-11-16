# 02: Parity covers level 3 (`master6`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md).

**What to build:** a master run that plays from boot through levels 0..2, then through level 3 and into the start of level 4. Parity passes the whole run, and live play gets through level 3 with no stop.

- The two known stops are both on `LevelIndex` 3: `LevelPlay scrolled in` (`$C050`, frame `$16A6` of `stop-20261116-123909.log`) and `btst past a word` (`$8C6A`, frame `$1B1D` of `stop-20261116-132454.log`). Both logs are in the rodland prefs dir, and `parity --session` reproduces them headless. Look at them first to see what the run has to do to hit them.
- 01's survey puts more stops on level 3: its path-1 and path-3 enemies leave bonuses the port doesn't have yet (`TaskBonus1` `$9E9C`, with sound effect 7, and `TaskBonus3` `$A31E`), so smash one of each to death before every flower is picked. If it's easy, also catch an enemy and pick the last flower while holding it (`EnemyAppear held`, `$A7B8`), and put a ladder where one already stands (`TaskLadder taken`, `$A794`).
- The user records it with `mise run record master6` and notes the last vsync once level 4 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0, as demo1 and master5 do.
- Commit the fixture log, refreshed from the capture. Add a `parity_master6` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- The user then plays live through level 3. Cut the session log a little after level 4 starts and make it `session1`, as ticket 08 of playable-level-1 did for level 2.
- Log one line per translated routine under `## Comments`.

**Blocked by:** None (can start immediately).

- [ ] `master6` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master6` ctest are in.
- [ ] `parity_master6` passes the whole run, with both known stops translated.
- [ ] `TaskBonus1` (`$9E9C`, with sound effect 7) and `TaskBonus3` (`$A31E`) are translated.
- [ ] Both 2026-11-16 stop logs replay through `parity --session` with no stop.
- [ ] `session1` reaches level 4, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.
