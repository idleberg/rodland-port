# 02: Budget test and default build

Status: ready-for-agent

Spec: [Keep the EXTRA bonus within the frame budget](../spec.md). Planned from [01](01-frame-cost-replay.md)'s numbers.

**What to build:** a ctest that fails when the worst **Frame** inside the EXTRA bonus exceeds a fixed budget, and skips when the capture isn't present, as the parity tests do. Set the budget from 01's timings, with headroom over 20 ms for a slower CI host, and record the number and why. If an optimised build alone fits the budget, make it the default build and record that in an ADR.

**Blocked by:** 01 (Frame-cost replay and baseline).

- [x] The budget test exists, skips without the capture, and its budget is recorded with its reason.
- [x] The default build matches the build the budget was measured on, and an ADR records the choice.
- [x] If the test fails on the default build, that is written under `## Comments` and 03 is the next step. If it passes, 03 is closed as not needed.
- [ ] `mise run test` passes, every parity ctest included.

## Comments

### 2026-11-18: budget test and Release default

`budget_extra` runs `parity --budget 40 1240-1300 --from 2` over master5. `--budget <ms> <first>-<last>` is `--cost` plus a check: parity exits 1 if any frame from `$1240` to `$1300` costs more than `<ms>` (step and render, per frame the step ran), or if the replay never reaches that window. Like the parity tests, it skips when it can't open the capture.

The budget is 40 ms, two 50 Hz frames. On Apple Silicon the worst frame in that window is 2.5 to 2.7 ms unoptimised (`$1271`) and under 1 ms in Release. So a CI host 10x slower still passes, and a regression that drops frames there still fails. With 1 ms the test fails (exit 1), with 40 ms it passes, and an unreached window fails.

Release is now the default build (`CMakeLists.txt`, ADR 0014). It fits the budget, and so does the unoptimised build. An existing `build/` with an empty `CMAKE_BUILD_TYPE` switches to Release when it's reconfigured.

The test passes on the default build, so 03 is closed as not needed.

`mise run test` passes 23 of 25. `frame` fails at `tests/test_frame.c:194` (`test_step_after_a_split_laps_by_the_hud`) in both Release and Debug, so the cause is the uncommitted `src/frame.c` work, not the build type. `parity_master8` still stops at `EnemyAttack kind 2 shot at $882E`. This box stays unchecked until both are green.
