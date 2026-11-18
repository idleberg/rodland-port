# 01: Frame-cost replay and baseline

Status: ready-for-agent

Spec: [Keep the EXTRA bonus within the frame budget](../spec.md).

**What to build:** a headless replay of master5, which includes the EXTRA bonus, that records the host time of every **Frame**. It drives the same step the player uses and needs no SDL. Each Frame's cost is split between the game step and rendering the display model to pixels. The report names the worst Frames with their frame numbers, so the EXTRA circling can be found in it. It can also be run under a sampling profiler.

Use it to take a baseline before anything is changed, in the unoptimised build and in an optimised one, and say which routine dominates the circling Frames. If the developer has a session log of the slow play, replay that too.

**Blocked by:** None (can start immediately).

- [x] The replay runs headless over master5 and reaches the same last Frame as the parity run.
- [x] The report lists the worst Frames, with step and render cost separate.
- [x] Baseline numbers for the unoptimised and the optimised build are recorded under `## Comments`.
- [x] The dominant cost during the EXTRA circling is named, with how it was found.
- [ ] `mise run test` passes.

## Comments

### 2026-11-18: baseline

The replay is `parity --cost`, in front of any parity mode: `build/parity --cost --from 2 tests/fixtures/master5.log work/ref/master5`, or `--cost --session <log>`. Each step is timed by `RunnerStepHook` (`src/runner.h`) or the session replay, and `DisplayRender` is timed after it, as the player pays them. The parity compares aren't counted. It prints the mean step and render cost, how many frames went over 20 ms, and the 12 worst steps per frame run. master5 still ends with the parity run's coverage (3119/6542, 5021 steps).

Apple Silicon, three runs each:

| build | mean step | mean render | worst step + render | over 20 ms |
|---|---|---|---|---|
| unoptimised (`build/`, no `CMAKE_BUILD_TYPE`, which is what `mise play` builds) | 0.15 ms | 1.72 ms | 2.8 to 9.2 ms | 0 |
| Release (`-O3 -DNDEBUG`) | 0.022 ms | 0.47 ms | 0.6 to 2.8 ms | 0 |

The EXTRA bonus (around `$1240`..`$1300`) costs no more than the rest: about 1.8 ms per frame unoptimised. `$1264` and `$1272` each run 2 frames (`BlitQueueWait`) and take their 2 periods. The worst frame differs from run to run, so those spikes are host noise, not the game.

Session logs from the prefs dir:

- `last-session.log`: unoptimised worst is 9.1 ms, Release worst is 2.0 ms, 0 over budget.
- `stop-20261117-081001.log` (`$1B699` frames): unoptimised has 5 steps over budget out of 111340, all render spikes of 34 to 92 ms where the mean is 1.76 ms, so preemption. Release worst is 2.9 ms.

Dominant cost: display rendering, about 92% of a frame. macOS `sample` over the unoptimised master5 replay puts `Line` (`src/display.c`) on top of the stack with 3710 samples, then `rd16` with 1013 and `Rgb` with 290, all inside `DisplayRender`. The blitter's `minterm` has 197. `residue_mask` and `parity_diff` (1123 samples between them) are the parity harness, which the player doesn't run.

Conclusion: headless, neither build comes near 20 ms, even in the EXTRA bonus. The blitter suspect is wrong. The visible slowdown has to come from what this replay doesn't cover, which is the SDL side of `src/main.c`: vsync present, texture upload and the 50 Hz-on-60/120 Hz pacing. Or it came from a slow host moment. 02's budget test would pass on both builds as they are. The next step is to time the player loop itself, not to speed up the core.

### 2026-11-18: test run

`mise run test` passes 22 of 24. The two failures come from the master8 work, not from this ticket. `frame` fails at `test_step_at_a_split_draw` (`tests/test_frame.c:142`). It links only `rodland_core`, which this ticket doesn't touch, and it came in with `e07adcc`. `parity_master8` stops at an untranslated `EnemyAttack kind 2 shot at $882E` (untranslated-stops ticket 05). `runner`, `blit`, `parity_master1`..`7` and `session1` pass with `--cost` in place. This box stays unchecked until master8's work is green.
