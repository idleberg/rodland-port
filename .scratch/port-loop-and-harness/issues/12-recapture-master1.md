# Re-capture master1 and check coverage

Status: done
Blocked by: 11

Spec: [Port loop and verification harness](../spec.md), user story 51 (coverage line).

## What to do

Skip this ticket (set `wontfix`) if ticket 11 left the settled rule unchanged.

The settled flags are written at capture time, so the existing `work/ref/master1/` still has the old rule. Re-run the capture from the repo root, hands off the mouse and keyboard as in ticket 09, using the same last vsync `N` as before:

```sh
mise run build
mise run capture work/rec/master1.rec master1 N
mise run capture work/rec/master1.rec master1b N
diff -r work/ref/master1 work/ref/master1b && echo identical
cmp work/ref/master1/input.log tests/fixtures/master1.log && echo fixture-same
```

The input log must not change: the rule only affects the trace and which frames get tier 2 dumps.

## Acceptance

- [x] The two runs are byte-identical, and the fixture is unchanged.
- [x] The settled count is higher than 16, and the new count, the longest unsettled gap and the number of tier 2 dumps are recorded under `## Answer`.

## Answer

Re-captured on 2026-11-09 with the ticket 11 rule (`TaskHud` loop settled), last vsync 2621. `diff -r work/ref/master1 work/ref/master1b` says identical, and `input.log` is byte-equal to `tests/fixtures/master1.log`.

- **Settled:** 454/1706 frames (was 16).
- **Longest unsettled gap:** 421 frames (was 471).
- **Tier 2 dumps:** 32 (was 13), `chip_0` .. `chip_6A5`.
