# 03: Close the remaining gap, parity intact

Status: ready-for-human

Spec: [Keep the EXTRA bonus within the frame budget](../spec.md). Only needed if [02](02-budget-test-default-build.md)'s test still fails on the default build.

**What to build:** speed up whatever 01 named as the dominant cost in the EXTRA circling, until 02's budget test passes. The likely target is the blitter: evaluate the minterm without the per-word eight-step loop, and give the plain copy blit (source to destination, no shift, no masks) a straight word-copy path, keeping the general path for everything else. If 01 names another cost, such as display rendering or palette setting, work on that instead. No CPU-time model and no change to game behaviour (ADRs 0001, 0009).

**Blocked by:** 02 (Budget test and default build).

- [ ] The budget test passes on the default build.
- [ ] Parity passes for master1 to master7, unchanged.
- [ ] Blitter tests cover the blit shapes the EXTRA screen uses, and a fast path matches the general path on them.
- [ ] Before and after numbers are recorded under `## Comments`.
- [ ] `mise run test` passes.

## Comments

### 2026-11-18: not needed

02's `budget_extra` passes on the default (Release) build. 01 found display rendering, not the blitter, to be the dominant cost, and it is far under budget. The visible slowdown has to be on the SDL side of `src/main.c`, which this spec doesn't time.

### 2026-11-18: reopened, the slowdown is a load

The blitter checkboxes above no longer apply: the cost was never per frame. `ExtraBonus` loads picture 44 (`PackLoad(0x2C)`, sector `$418` count `$12`) while the letters circle. master5 logs it at `$12D7` with `$24` load VBLs and `$38` busy ones. Live, `NominalVbls` makes it about 25 frames. `DiskIo` runs those frames inside one `CoreStep`, and on the original `TaskRender` and the letters are VBL tasks, so its screen kept moving through the load. The player rendered only the step's last frame and then waited the load's time. So the window froze for the whole load and then jumped. The headless `--cost` replay can't see this, because the step itself is cheap.

Fix: `WaitedFrameHook` (`src/core.h`) is called after each frame the main list waits through (`DiskIo`, `SyncPoint`, `SlideInWait`, `EnemySpawnWait`, now all through `WaitedFrame` in `src/frame.c`). The player (`src/main.c`) renders each one into a queue of up to 128 frames and shows one per period while `acc` pays back the load's time, then the step's own frame. The hook is NULL in parity and the tools, so nothing the core computes changes.

- [x] `test_frame`'s `test_disk_io_runs_logged_vbls` checks the hook runs once per waited frame, after its VBL. It passes when run without `test_step_after_a_split_laps_by_the_hud`, the known failure at `:194`, which aborts the binary first.
- [x] Parity master1 to master7 and `budget_extra` pass, unchanged.
- [ ] Seen in play: the EXTRA letters keep circling through the picture load (`mise play`, collect EXTRA, or `--log` a session that does).
- [ ] `mise run test`: 23 of 25, with the same two failures as 02 (`frame` at `:194`, `parity_master8` at `$882E`).

### 2026-11-18: audio dropout at loads, from the fix above

Replaying the same session log showed a short sound dropout going from the interlude into the loading screen in `87cf712`, but not in the player built from `2f4f921`. Rendering the waited frames inside the step (about 0.5 ms each, so tens of ms for a level load) held back `queue_audio`, which ran only after the step, and the device ran dry. Now `waited_frame` puts each frame's PCM before rendering it, and `queue_audio` puts only the step's frames that haven't gone yet (`PcmQueued`). The cap and lead checks run once, at the step's first frame, so a load's frames aren't trimmed as they arrive.

- [ ] Heard in play: no dropout at that transition (`build/rodland --log` of the same session).
