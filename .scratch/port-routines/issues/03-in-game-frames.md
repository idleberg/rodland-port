# Parity gets into the game

Status: ready-for-agent
Blocked by: 02

Spec: [Port routines until parity covers master1](../spec.md). Concerns [ticket 11 of port-loop-and-harness](../../port-loop-and-harness/issues/11-main-loop-wait-settled.md).

## What to build

Run the loop past `$46E`: players (`PlayersInit`, `TaskPlayer`), `TaskHud` and its `HudDraw*` routines, objects and level logic, until parity compares at least the first 100 in-game settled frames clean.

Settle the open question from ticket 11 first. `TaskHud` yields at a different site on every pass and never waits, so `MainLoop` in `src/frame.c` may never see two passes yield at the same sites, and may return `STEP_CAPPED`. Which HUD draw ran last is also set by CPU time in the original, and it shows in tier 1 (`$18BC`..`$18C4(a6)`, the `$350E(a6)` text buffer). If parity reports differences there:

- check the step end rule against the settled frames' interrupted PCs in `trace.txt` (which HUD step the original stopped at),
- and decide between changing the rule and masking those bytes. Record the decision in an ADR (see `docs/agents/domain.md`).

## Acceptance

- [ ] Parity compares at least the first 100 settled frames from `$46E` on without a difference.
- [ ] The `TaskHud` step question is answered under `## Answer`, with an ADR if the rule or the mask changed.
- [ ] Every translated routine has a Musashi differential test, and `mise run test` passes.
- [ ] `## Comments` lists each routine in order, with the parity stop after it.
