# 03: Parity covers levels 4 to 6 (`master7`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md). Planned in [01](01-stop-site-survey.md); levels are `LevelIndex`.

**What to build:** a master run that plays from boot through levels 0..3, then levels 4, 5 and 6, and into the start of level 7. Parity passes the whole run, and live play gets through it with no stop.

- Level 4 has the first lifts: shoot one with the rod (held on it) for sound effect `$D` and the lift's score popup. That popup is the one `ScorePopup record past chip RAM` (`$A674`) is about; 01 says it lands in Kickstart ROM, and this run confirms it.
- Level 5 has the first path-4 enemies (`TaskBonus4`, `$A0B6`, with sound effect `$B`): smash one to death before every flower is picked, so it leaves that bonus rather than an EXTRA letter.
- Level 6 has kind 5 and lifts again.
- The user records it with `mise run record master7` and notes the last vsync once level 7 has started. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master7` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012), checked against every other run.
- Extend `session1` from a live play through the stretch.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 01 (Stop-site survey and run plan), 02 (`master6`).

- [ ] `master7` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master7` ctest are in, and parity passes the whole run.
- [ ] `$A0B6`'s bonus, sound effects `$B` and `$D` and the lift shot are translated.
- [ ] `session1` reaches level 7, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-17 (from ticket 02's live play): sound effect `$D` (`$E7A0`, the lift shot) is already translated as `TaskSfxLiftShot` and checked in `test_sfx`. Its RAM effects still need master7's parity. The live log ends at that stop, so what comes after it on level 4 is still unseen.
