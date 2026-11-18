# 02: Budget test and default build

Status: ready-for-agent

Spec: [Keep the EXTRA bonus within the frame budget](../spec.md). Planned from [01](01-frame-cost-replay.md)'s numbers.

**What to build:** a ctest that fails when the worst **Frame** inside the EXTRA bonus exceeds a fixed budget, and skips when the capture isn't present, as the parity tests do. Set the budget from 01's timings, with headroom over 20 ms for a slower CI host, and record the number and why. If an optimised build alone fits the budget, make it the default build and record that in an ADR.

**Blocked by:** 01 (Frame-cost replay and baseline).

- [ ] The budget test exists, skips without the capture, and its budget is recorded with its reason.
- [ ] The default build matches the build the budget was measured on, and an ADR records the choice.
- [ ] If the test fails on the default build, that is written under `## Comments` and 03 is the next step. If it passes, 03 is closed as not needed.
- [ ] `mise run test` passes, every parity ctest included.

## Comments
