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

- [x] `master7` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master7` ctest are in, and parity passes the whole run.
- [ ] `$A0B6`'s bonus, sound effects `$B` and `$D` and the lift shot are translated.
- [ ] `session1` reaches level 7, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.

## Comments

- 2026-11-17 (from ticket 02's live play): sound effect `$D` (`$E7A0`, the lift shot) is already translated as `TaskSfxLiftShot` and checked in `test_sfx`. Its RAM effects still need master7's parity. The live log ends at that stop, so what comes after it on level 4 is still unseen.
- 2026-11-17: Recorded `master7` (last vsync 20944; the first try ended in a game over on level 6 and is kept as `work/rec/master7-short.rec`). Three captures from Claude Code's shell stalled at FS-UAE's startup or pass 2's; the user's own capture was clean: 19983 frames, 11296 settled, 44 loads, 378 tier 2 dumps. The game starts a frame late (`S 3 BC68`), so parity starts `--from 4`, the first settled frame with a dump, as master5 does.
- `$228C` (level 3): HUD timing. Settled at `$AEEE` two frames running, and the full round "a step that stays at the same site" took (ADR 0012) redrew a score the original drew only later (`TaskHud`'s `$AEF2` draw is the first after that yield). Same-site steps now go the short way too: `TaskHud` held at the site (`HudHold`), and a round more only while `HudLapHook` says the HUD differs. Oracle the same. master1..6, demo1 and boot pass.
- `EnemyRide` (`$848A`, from `EnemyWalk`'s `$840A`): an enemy in state 0 standing on a lift, its target not above it (`$94FA`'s y − `$10` ≤ its y), rides: kind `$F` walks on the spot (`$84C3`), the rest stand at frame 3; 1 in 128 (`RandomNext() & $7F`) it turns round. Lifts first come on level 4, so it was never reached before. Checked in `test_enemy_think` (kinds, three seeds, player above or not).
- `LadderRun`'s taken branch (`$A794`): a ladder piece whose cell below is a ladder already goes at once (`ObjectExit`). Checked in `test_player_ladder_build`.
- `$471A` (level 6's start): CPU time. The VBL at `$4718` caught the original still in `MapDraw` (`$BEBA`), so after the `$48BA` sync it was still in `SpawnTask` (`$5216`) at `$4719`. `TaskLevelEnd`, `TaskHurry` and `TaskScrollIn` are VBL tasks: their first step was `$471A`'s VBL, after its dump, where the port's was `$4719`'s (the scroll-in's first blits at `$2CA72`, `TaskLevelEnd`'s stack at `$58CB8`). Sync point `$48E0` (back from the `SpawnTaskVbl` for `TaskLevelEnd`, after `LevelSetup`) added to `SyncPoints`, and to the port before that spawn: 15 points plus capture's 4, 5 during a load: 20 of 20 slots, none left. A first try at `$48DC`, the `bsr` itself, logged `S 4718 48DC`: the VBL comes during the spawn's allocation (`$4F8C`), so only a PC after it sees the frame the task is linked in. Every run re-captured: master7 logs `S 4719 48E0`, master5 moved from `$1875` to `$1876`, the rest are unchanged. The oracle waits at `$48DC` for the `48E0` line, as the port does.
- `$4CC2` (level 7's slide-in): CPU time, oracle too. Level 7's spawn is on time (`S 4C9E 48E0`), but the VBL at `$4C9F` caught the original in `PaletteSet`'s `ColorScaleNibble` (`$BC9C`), short of the scroll-in's spawn at `$C05E`. No breakpoint slot left, so a trace rule: `trace_slide_in_late` (the VBL caught an unsettled main list in `$BA94..$BCAD` or `$C04A..$C05E`), and `LevelSlideIn` waits a frame for each (`SlideInWait`, through `SlideInLateHook`); the oracle waits the same at `$C05E`. Checked in `test_reflog`. master7 passes in full; every other parity run and the oracle on all eight are clean.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 3 BC68`) / first settled dump (`--from`) | `3` / `4` |
| Level 0 `InGame` set / clear | `$38A` / `$89E` |
| `LevelIndex` 1 / level 1 `InGame` set / clear | `$8AD` / `$8F8` / `$12EA` |
| `LevelIndex` 2 / level 2 `InGame` set / clear | `$157A` / `$172A` / `$1D9F` |
| `LevelIndex` 3 / level 3 `InGame` set / clear | `$1DAE` / `$1DF1` / `$24CC` |
| `LevelIndex` 4 / level 4 `InGame` set / clear | `$26E8` / `$2882` / `$3A32` |
| `LevelIndex` 5 / level 5 `InGame` set / clear | `$3A41` / `$3A84` / `$46CD` |
| `LevelIndex` 6 / level 6 `InGame` set / clear | `$46DC` / `$4758` / `$4C71` |
| `LevelIndex` 7 / level 7 `InGame` set | `$4C7F` / `$4CDE` |
| Last frame | `$4E0E` (19983 frames) |
| Settled frames / tier 2 dumps | 11296 / 378 |
