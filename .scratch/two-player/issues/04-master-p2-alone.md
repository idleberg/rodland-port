# 04: Player 2 alone (`master16`)

Status: done

Spec: [Two-player play](../spec.md).

**What to build:** a master run with one player on port 0, from boot with no floppy overlay. The game starts with player 2's fire and includes a load, so player 2's loading figure shows. Player 2 dies down to game over and enters a name with player 2's stick. Parity passes the whole run, and live play as player 2 alone gets from boot to the high-score table with no stop.

- The FS-UAE config for the run puts a joystick on port 0.
- The user records it with `mise run record master16` and notes the last vsync once the high-score table shows. Then capture it. Give the user the exact commands and wait.
- Measure the run's anchors (each `InGame`, each level clear, last frame, settled frames, tier 2 dumps) and add them here. Use `--from` if the game starts later than frame 0.
- Commit the fixture log, refreshed from the capture. Add a `parity_master16` ctest that skips when the capture isn't present.
- Run the port loop until parity passes, and translate any branch the run reaches. Each translated routine or branch gets a Musashi differential test. Close any CPU-time gap with a sync point or the `TaskHud` rules (ADRs 0009, 0012, 0016), checked against every other run.
- Log one line per translated routine under `## Comments`.

**Blocked by:** 02 (Player 2's controls in `rodland`).

- [x] `master16` is recorded and captured, and its anchors are recorded here.
- [x] Its fixture log and `parity_master16` ctest are in, and parity passes the whole run.
- [x] The user plays live as player 2 alone from boot to the high-score table with no stop.
- [x] `mise run test` passes, every parity ctest included.

## Comments

2026-11-22: port 0's joystick comes from `emu/master16.fs-uae-args` (the 8BitDo on port 0 in joystick mode, port 1 none). `mise run record` and `rodland-capture` both pass a run's `emu/<run>.fs-uae-args` after `rodland.fs-uae`, so the replay sets port 0 the same way: in mouse mode `JOY0DAT` wouldn't read the replayed stick. The shared config stays as it was, since older runs have non-zero `joy0` from port 0's mouse mode.

2026-11-22: the first recording (last vsync 12666, played on the keyboard) is unusable. `joystick_port_0` didn't match: SDL names the pad `8BitDo Ultimate 2 Wireless Controller`, the controller config only `8BitDo Ultimate 2 Wireless`. With nothing in port 0, the click that grabbed input autoswitched port 0 to mouse mode (`[ Port 0 ] Switched to mouse mode` in `fs-uae.log.txt`). From then on `JOY0DAT` held mouse counters, which `JoyDirTable` decodes as directions ORed with the cursor keys, so in the last level player 2 walked left and couldn't steer back. The args file now has the full name and `joystick_port_0_autoswitch=0`. Re-recorded as master16.

- 2026-11-22: the second recording (last vsync 14759), played on the 8BitDo on port 0, with no keyboard: `fs-uae.log.txt` matched the pad to port 0 and shows no mode switch. Capture: 13295 frames (last `$33EE`), 6941 settled, 46 loads, 233 tier 2 dumps. `joy0` is set on 6404 frames, `joy1` on none, and no frame has a key. The game starts at `S 3 BC68`. Frame 0 is unsettled but parity starts there (no `--from`). Fixture log `tests/fixtures/master16.log` and the `parity_master16` ctest added. Before any change, parity matched every frame up to `$29EA`.
- `$29EA` (the end of the EXTRA bonus after `LevelIndex` 3): CPU time. `PrintDelay` is 0 for the name and `$DB14` ("Bonus  =  10000 pts", column 6 row `$16`), and the VBL at `$2986` caught the original in `PrintString`'s loop (`$C74A`) at that string's NUL, column `$19` row `$16`. So the +10000 and `WaitTicksAbortable($64)` started a frame later than the port's, and the port bumped `ObjectEpoch` and gave the life a frame early. `trace_print_late` now also takes a pc in `PrintString`'s loop (`$C748..$C76B`), and the port's `PrintString` waits at its loop top (`PrintLateWait`) as well as before each glyph. The oracle does the same at `$C748`. Checked in `test_reflog`. No routine was translated.
- 2026-11-22: `parity_master16` passes the whole run (6941 settled frames). The oracle passes from `$2616` and from `$2968` to the end; from `$106` it stops at `$194` in the attract path (`$44EA` out of step), before player 2 joins. master1..15, 8-2, demo1, boot and session1 pass unchanged. `mise run test`: 34 of 34.

2026-11-22: the user played live as player 2 alone in `rodland` from boot to the high-score table with no stop.

### Anchors

| What | Frame |
|---|---|
| Game start (`S 3 BC68`) / parity's start | `3` / `0` |
| Player 2's fire (port 0) / player 2 in, 3 lives | `$1A8` / `$1A9` |
| `LoadingScreen` (`$4E18`) | `$2C2`, `$1534`, `$29FB` |
| `LevelIndex` 0 `InGame` set / clear | `$482` / `$ADB` |
| `LevelIndex` 1 / set / clear | `$AEA` / `$B35` / `$10AF` |
| EXTRA bonus (`$CF78` / `$CFD0` / `$CFF2`) | `$10CB` / `$128D` / `$1292` |
| `LevelIndex` 2 / set / clear | `$1532` / `$16E5` / `$1E58` |
| `LevelIndex` 3 / set / clear | `$1E67` / `$1EAA` / `$2663` |
| EXTRA bonus (`$CF78` / `$CFD0` / `$CFF2`) / the life | `$2680` / `$2842` / `$2847` / `$29EB` |
| `LevelIndex` 4 / set | `$29F8` / `$2B88` |
| Player 2 out (last life, on `LevelIndex` 4: no clear) / `InGame` clear | `$30A6` / `$30C4` |
| Name entry on the stick (`ScreenClear` to `ScreenClear`) | `$30D4`..`$319C` |
| High-score table (`$CA74`) | `$31A4` |
| `DiskIo` sector `$6DF`, count 1 | `$32DD` |
| Attract (`$44EA`) after the title loads | `$33B8` |
| Last frame | `$33EE` (13295 frames) |
| Settled frames / tier 2 dumps / loads | 6941 / 233 / 46 |
