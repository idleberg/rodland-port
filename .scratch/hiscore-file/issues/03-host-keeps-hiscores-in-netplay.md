# 03: The netplay host keeps its high scores

**What to build:** A netplay host treats the high-score table the way live play does. For the host it makes no difference whether player 2 sits at the same screen or joins remotely. The host boots with the table from its `hiscores.sdf` (else the disk's), and the game's saves of the table go to that file. Today `--host` and `--join` neither read nor write the file. That default is reversed. `--no-hiscores` stays the opt-out, and it now applies to `--host` as well as live play.

Lockstep needs both peers to boot with identical RAM, so the joiner can't use its own table. The host sends the sector it boots with to the joiner in the handshake (READY), and the joiner boots with it. The joiner's own `hiscores.sdf` is never read or written. `--no-hiscores` with `--join` is accepted and changes nothing. This changes the wire format, so the netplay version goes up and a joiner on the old version is turned away with the version reason.

Both peers mirror the game's write of the table's sector into their in-memory ADF, not only the peer that saves the file. Without that, Del at boot (the table is reset, saved, then read back) would give the two peers different tables and desync them. The ADF hashes in HELLO and in the session log are still taken from the ADF as it came from disk, before any table goes over it.

Known limit, as in 01: `--log` replays boot with the disk's table, and that now includes `net-host.log` and `net-join.log`. A replay can drift after a game over where the two tables would rank the score differently.

**Blocked by:** None (can start immediately)

**Status:** done

- [ ] With a non-default `hiscores.sdf`, a host and a joiner on one machine both show the host's table, and no desync stop comes
- [ ] Getting on the table in netplay, quitting and launching single player shows the score
- [ ] Del at boot in netplay resets the table on both peers without a desync
- [ ] The joiner's `hiscores.sdf` is untouched after a netplay session (its hash is the same before and after)
- [ ] `--host --no-hiscores` boots with the disk's table and leaves `hiscores.sdf` untouched
- [x] A joiner on the old netplay version is rejected with the version reason
- [x] The netplay test checks the new READY byte for byte, and that the joiner gets the host's table over loopback
- [x] The usage line lists `--no-hiscores` for `--host`; the frontend's header comment and the HiScoreWrite comment describe the new behaviour
- [x] `mise run test` still passes

## Comments

2026-12-20: implemented. The first five boxes need two peers played by hand; they're left open until someone plays them. Peers on one machine share the prefs dir, so the joiner-untouched box needs two machines, or a `--host --no-hiscores` on the same one. The old-version rejection is checked in `test_net` (a version-3 HELLO gets "the host has netplay version 4, this rodland 3").
