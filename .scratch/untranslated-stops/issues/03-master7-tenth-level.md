# 03: Parity covers the first tenth-level transition (`master7`)

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md).

**What to build:** a master run that plays from boot through the rest of the first block of levels and across the first tenth-level transition (`PlayGame every tenth level`, `$46D2`) into the next block's first level. That includes the boss and any story picture on the way, if the survey puts them there. Parity passes the whole run, and live play gets across the transition with no stop.

- Ticket 01 fixes the exact stretch: which levels, whether a boss or picture 5 (`$4626`) falls in it, and whether it should be split. Update this ticket from 01's plan before recording.
- Record, capture, measure anchors, commit the fixture and add `parity_master7`, as in 02.
- Run the port loop until parity passes, with a Musashi test per translated routine and sync points checked against every other run.
- Extend `session1` from a live play across the transition.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 01 (Stop-site survey and run plan), 02 (`master6`).

- [ ] The stretch is confirmed against 01's plan.
- [ ] `master7` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master7` ctest are in, and parity passes the whole run.
- [ ] `PlayGame every tenth level` (`$46D2`) is translated.
- [ ] `session1` reaches past the transition, and its replay ctest passes.
- [ ] `mise run test` passes, every parity ctest included.
