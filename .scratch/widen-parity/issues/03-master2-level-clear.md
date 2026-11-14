# 03: Parity covers clearing level 0 (`master2`)

Status: ready-for-agent

Spec: [Widen parity to a whole one-player game](../spec.md).

**What to build:** a one-player master run that clears level 0, goes through the transition, reaches level 1's `InGame` and plays it for about 10 s. Parity passes the whole run, so the level clear and level 1's setup (its record, map pack, map and enemies) match the original.

- The user records it with `mise run record master2` and notes the last vsync. Then capture it. Hand the user the exact commands and wait.
- Measure the run's anchors (`InGame` for level 0 and level 1, last frame, settled frames, tier 2 dumps) and add them here.
- Commit the fixture log, refreshed from the capture. Add a `parity_master2` ctest next to `parity_master1` that skips when the capture isn't present.
- Run the port-routines loop until parity passes. That includes `LevelPlay`'s setup branches that only other levels take, and any other branch the run reaches. Each translated routine gets a Musashi differential test.
- Log one line per translated routine under `## Comments`. This ticket can span several sessions.

**Blocked by:** 01 (Start every master run without a floppy overlay).

- [x] `master2` is recorded and captured without an overlay, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master2` ctest are in.
- [ ] `parity_master2` passes the whole run.
- [ ] `mise run test` passes, every parity ctest included.

## Comments

### Anchors

Measured from `work/ref/master2` (`mise run capture work/rec/master2.rec master2 <last vsync>`):

| What | Frame |
|---|---|
| Frame 0 | settled, `TaskHud` at `$AEDE` (after `HudDrawLives`, a stale sp: `TaskHudResume` now takes every post-draw return); parity starts from 0 |
| Level 0 `InGame` set | `$4FA` (`S 4E2 48F4`) |
| Level 0 clear: `InGame` clear / `LevelIndex` 1 | `$C78` / `$C87` |
| Level 1 `InGame` set | `$CD2` |
| Last frame | `$102B` (4140 frames) |
| Settled frames / tier 2 dumps | 1955 / 69 |

### Session 1 (2026-11-14)

- `TaskHudResume` takes the return after each draw (`$AED6`, `$AEDE`, `$AEEE`, `$AEF6`, `$AEFE`), not only `$AEE6`: master2's frame 0 caught it at `$AEDE`.
- ADR 0012: `TaskHud` synced to the trace's site (`hud_site`, `HudTargetHook`, `YieldHud`), in the port and the oracle. Frame 1 and `$262` were HUD timing, not translation (the oracle failed `$262` too). master1 and demo1 still pass in full; the oracle matches every master1 dump and master2's to `$4DE`.
- Where it stops: `$4E3`, tier 2, 16 bytes, the oracle the same. Blocks the port allocates at `$4E0` (`$190` records at `$3FF88`, `$6DB68`, `$6DCF8`; `$118` task blocks at `$58250`, `$6E018`) hold `EnemyEpoch` at `+8`; the original's still hold `ObjectEpoch` at `$4E3` and `EnemyEpoch` by `$516`. The level setup's spawns run early in the port: CPU time, likely another sync point (ADR 0009) after `$48F4`. Next session starts there.
- `tests/fixtures/master2.log` is the capture's `input.log`. The `parity_master2` ctest goes in once it passes, so `mise run test` stays green.
