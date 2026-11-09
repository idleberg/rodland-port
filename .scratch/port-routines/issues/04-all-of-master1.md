# Parity passes all of master1

Status: ready-for-agent
Blocked by: 03

Spec: [Port routines until parity covers master1](../spec.md).

## What to build

Run the loop to the end of master1 (frame `$6A9`). Parity then exits 0 on the whole run. At that point the `parity_master1` test can become a gate: it should require exit 0, not just a coverage line.

## Acceptance

- [ ] `build/parity tests/fixtures/master1.log work/ref/master1` exits 0, and its coverage line shows 454/1706 frames compared.
- [ ] All 32 tier 2 dumps are compared.
- [ ] `parity_master1` in `CMakeLists.txt` fails on any parity difference (still skipped when `work/ref/master1` is missing).
- [ ] Every translated routine has a Musashi differential test, and `mise run test` passes.
- [ ] `## Comments` lists each routine in order, with the parity stop after it.
