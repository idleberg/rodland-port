# 02: `--no-hiscores` switch for test plays

**What to build:** A command-line switch, `--no-hiscores`, for test plays that need the disk's default table. With it, live play neither reads `hiscores.sdf` nor writes it. The game boots with the table on the disk, and its saves go nowhere, as they did before ticket 01. The usage line and the playable frontend's header comment list the switch, along with where the file lives and that `--log` replays skip it too.

**Blocked by:** 01 (High scores saved to a file during live play)

**Status:** ready-for-agent

- [ ] `--no-hiscores` boots with the default table even when `hiscores.sdf` holds other scores
- [ ] Getting on the table with `--no-hiscores` leaves `hiscores.sdf` unchanged (or not created)
- [x] An unknown switch still prints the usage line, which now lists `--no-hiscores`
- [x] The frontend's header comment describes the file, the switch, and that `--log` skips it
