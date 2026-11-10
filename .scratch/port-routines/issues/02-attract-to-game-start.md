# Parity covers master1's attract and menu frames

Status: ready-for-agent
Blocked by: 01

Spec: [Port routines until parity covers master1](../spec.md).

## What to build

Run the loop until every settled frame before `$46E` (where `InGame` is first set) compares clean. This is the `TaskGameFlow` path through the title and attract screens: picture loads (`PictureLoad` `$D440`), the later `L` loads in the log up to frame `$449`, and whatever master1's key presses reach.

## Acceptance

- [ ] Parity's first difference or stop is at or after frame `$46E`.
- [ ] Every translated routine has a Musashi differential test, and `mise run test` passes.
- [ ] `## Comments` lists each routine in order, with the parity stop after it.

## Comments

- From ticket 01: parity stops at frame `$106` with "untranslated: HiScoreInit at $C7B8". `GameFlowLoad` and `GameFlowHiScoreResume` in `src/flow.c` both stop there. `tools/oracle.c` runs the original under the port's frame model, and `tools/dis68k.c` disassembles with symbols (`mise run oracle`, `mise run dis`). Run the oracle first to check that a correct translation can reach parity before translating.
