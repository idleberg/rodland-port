# 04: Player 2 alone (`master16`)

Status: ready-for-agent

Spec: [Two-player play](../spec.md).

**What to build:** a master run with one player on port 0, from boot with no floppy overlay. The game starts with player 2's fire and includes a load, so player 2's loading figure shows. Player 2 dies down to game over and enters a name with player 2's stick. Parity passes the whole run, and live play as player 2 alone gets from boot to the high-score table with no stop.

- The FS-UAE config for the run puts a joystick on port 0.
- The user records it with `mise run record master16` and notes the last vsync once the high-score table shows. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master16` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012, 0016), checked against every other run.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 02 (Player 2's controls in `rodland`).

- [ ] `master16` is recorded and captured, and its anchors are recorded here.
- [ ] Its fixture log and `parity_master16` ctest are in, and parity passes the whole run.
- [ ] The user plays live as player 2 alone from boot to the high-score table with no stop.
- [ ] `mise run test` passes, every parity ctest included.
