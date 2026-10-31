# Parity compare, mask and report

Status: ready-for-agent
Blocked by: 01, 03

Spec: [Port loop and verification harness](../spec.md), § Parity runner, user stories 44–52. Ticket [13](../../runtime-model/issues/13-parity-comparison-granularity.md).

## What to build

The comparison engine `parity` and the Musashi tests share. It compares one RAM state against one reference frame, without stepping anything:

- **Mask,** computed from the port's RAM at each compare:
  - `+$E..+$111` of every live task block, found by walking `TaskListMain`, `TaskListVbl` and `TaskList3`
  - the supervisor stack below `$3632(a6)`, down to a constant for the lowest supervisor `sp` (a placeholder until it's measured; mark it `ponytail:`)
  - the track buffer, given as a range the caller passes in
- **Compare:** tier 1 (`Vars` slice) or tier 2 (full chip) minus the mask, with no tolerances.
- **Report:**
  - the frame, the tier and the last good tier-2 frame
  - the differing bytes merged into runs, named by the nearest preceding `re/symbols.txt` symbol plus offset, with expected and actual bytes
- **Coverage:** frames compared out of total and the longest unsettled gap, with a warning above 500 frames.
- **Exit codes:** 0 parity, 1 difference or untranslated stop, 2 harness error.

## Acceptance

Synthetic fixtures only (zeroed RAM plus planted values, a hand-built trace dir):
- a difference inside a live task block's `+$E..+$111` is ignored, while one at `+$D` or `+$112` is reported
- a dead (unlinked) block isn't masked
- adjacent differing bytes merge into one named run
- unsettled frames aren't compared but are counted in coverage
- the 500-frame gap warning fires
- each exit code comes out for its case
