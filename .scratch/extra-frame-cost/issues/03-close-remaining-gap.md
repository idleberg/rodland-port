# 03: Close the remaining gap, parity intact

Status: wontfix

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
