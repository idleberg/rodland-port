# Set the supervisor stack mask from master1

Status: ready-for-agent
Blocked by: 

Spec: [Port loop and verification harness](../spec.md), § Parity runner (mask). Measured in ticket [09](09-record-master-run.md).

## What to build

The parity mask covers the supervisor stack from its top (`$3632(a6)`, `$22ABA`) down to the measured lowest supervisor `sp`, `$22A90`, instead of the placeholder at the end of `DemoIndex` (`$229BC`). Record where the value comes from (master1, ticket 09) next to it, so the placeholder note goes away.

If a later run goes deeper, parity reports the stack bytes below `$22A90` by name. That is the signal to lower the bound again, so no margin is added.

## Acceptance

- [ ] The mask covers `$22A90`..`$22AB9` and not `$22A8F`; a unit test checks both edges.
- [ ] Nothing between `DemoIndex`'s end and `$22A90` is masked any more.
- [ ] `re/notes.md` (§ Parity runner) and ticket 06's wording no longer say the value is still to measure.
- [ ] `mise run test` passes.
