# 01: Mark netplay traffic as interactive voice

**What to build:** both peers mark their netplay packets as latency-critical:
- **macOS:** Apple's "interactive voice" network service type, which Universal Control also uses.
- **Linux:** DSCP EF.
- **Windows:** nothing, because Windows ignores the marking without its QoS API.

This sends the packets through Wi-Fi's voice queue (WMM). It might also make macOS keep AWDL's off-channel trips short, but Apple doesn't document that. If marking fails, netplay carries on unmarked. Leave a `ponytail:` note saying the effect on AWDL is undocumented.

The ticket is also an experiment. Run two Macs on Wi-Fi with AWDL **on** at a fixed `--delay 3`, for about a minute each, once with the marking and once without. Compare the stall lines netplay prints on quit (Steps, stalls, ms stalled, longest). Keep the marking only if it cuts the stalls.

**Blocked by:** None (can start immediately).

**Status:** ready-for-agent

- [x] Netplay sockets carry the voice service type on macOS and DSCP EF on Linux. The Windows build is unchanged and still builds.
- [x] Netplay still works if setting the marking fails.
- [ ] Stall lines from both Macs, with and without the marking (AWDL on, `--delay 3`), are recorded in this ticket.
- [ ] The marking is kept or reverted according to those numbers, and the decision is noted here.
- [x] `mise run test` passes.
