# Musashi differential harness

Status: resolved
Blocked by: 01, 02, 04

Spec: [Port loop and verification harness](../spec.md), § Musashi differential harness, user stories 55–62. ADR 0005.

## What to build

- **Musashi** through FetchContent, pinned to an exact tag, linked only into test and parity targets.
- **A harness API for test files:**
  - load `out/main.bin` at `$100` (or a chip dump) into both RAMs, and set registers
  - run the original until `rts` to a sentinel, or for task code until the next `Yield`
  - run the C translation on the core's RAM
  - compare with ticket 04's mask and report
  - for audio routines, also compare the Paula write logs from ticket 02's sink
- **Hardware on the Musashi side:** custom-chip and CIA accesses go through the same seams as the core (Paula writes to a sink instance, `INTENA` no-op, `DMACONR` `BBUSY` reads 0). Any other hardware access fails the test and names the address.
- **Self-tests:**
  - `RandomNext` (`$4A5E`), translated here, run against the original over several seeds
  - one scheduler routine, run from `Yield` to `Yield`

## Acceptance

- Both self-tests pass with `out/main.bin` present, and skip without it.
- A deliberately wrong `RandomNext` translation fails with a report that names `RandomSeed`.
- Musashi doesn't appear in any shipping target's link.

## Comments

From 02: `src/paula.h` defines the custom-chip offsets unprefixed (`DMACON`, `INTENA`, `INTREQ`, `AUD0*`, `DMAF_*`). If the Musashi glue or any header it pulls in defines the same names, prefix the sink's with `PAULA_`.

From 07: Musashi has no upstream tags, so CMakeLists.txt pins commit `313ebf1` by archive SHA256 (PLAN.md updated). The harness is `tests/diff.{h,c}` (library `rodland_diff`, test-only); self-tests in `tests/test_diff.c`. CIA has no seam yet, so any CIA access fails naming the address. `orig_call` pushes its sentinel at `SUPER_SP_TOP` (now in `parity.h`), inside the supervisor-stack mask. No clash with `paula.h` names, so no `PAULA_` prefix was needed. The `WaitTicks` self-test also covers the exit once the tick reaches its target (`orig_run_task` stops at `ORIG_SENTINEL` too). Not done: a chip-dump load test (same code path as `main.bin`) and a CIA seam (add when a translated routine first touches the CIA; until then the harness fails naming the address).
