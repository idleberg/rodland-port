# 01: High scores saved to a file during live play

**What to build:** In live play (`mise run play`, or the built binary run directly), the high-score table lasts across launches, the way FS-UAE's `.sdf` floppy overlay keeps it for the original. When the game saves the table (its write of sector $6DF), the frontend keeps that sector's 512 bytes in `hiscores.sdf` in the prefs dir, next to `adf.txt` and the session logs. At boot, if that file exists and is exactly 512 bytes, the game reads its table from it. Otherwise it gets the table that's on the disk. A file of any other size is ignored, with a warning on stderr.

The ADF stays read-only. Today the port's DiskIo reports a write as done and stores it nowhere. That stays true in the core, which gets a write hook in the same pattern as DiskReadHook. Only the playable frontend sets the hook, so the parity suite and tools behave as before. A write later in the same session is visible to the session's later reads of that sector, as it is on FS-UAE.

The session log's ADF hash is taken from the ADF as it came from disk, before the saved sector goes over it, so `last-session.log` and `stop-*.log` still pass the ADF check against the original disk. `--log` replays neither read nor write the file. A replay boots with the disk's table.

Known limit: a replay of a session that started from a saved table boots with the disk's table instead. It can drift after a game over where the two tables would rank the score differently. Fix it if it ever matters by storing the starting sector in the session log.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] Getting on the table, quitting with Ctrl+Q and launching again shows the score
- [x] With no `hiscores.sdf`, the table is the disk's default (100000 down to 10000)
- [x] `hiscores.sdf` is 512 bytes, in the prefs dir
- [x] A `hiscores.sdf` of the wrong size is ignored, with a warning on stderr
- [ ] Del on the title screen (HiScoreReset) resets the table and the file with it
- [x] A failed save prints to stderr and the game carries on
- [x] `last-session.log` from a session that booted with a saved table still replays with `--log` against the original ADF (the ADF check passes)
- [x] `--log` replays leave `hiscores.sdf` untouched
- [x] The comment on HiScoreWrite saying writes are dropped is updated
- [x] `mise run test` still passes
