# 02: The host measures the ping and picks the delay

**What to build:** without `--delay`, the host doesn't use a fixed delay of 3 Steps. It times the link during the handshake and picks the delay from the measurements.

The handshake:
1. After the first valid HELLO, the host pings the joiner every 20 ms for about 2 s. That's several AWDL cycles. The joiner answers each ping as soon as it arrives.
2. From the round trips, the host takes the 95th percentile and sets the delay to half of it, in Steps, rounded up, plus 1. The delay is clamped to 2..NET_MAX_DELAY.
3. Lockstep then begins as today: READY carries the delay to the joiner.

`--delay N` skips the measurement and works as before.

Both peers print the delay they play with. The host also prints the measured ping, for example `ping 7 ms (95%: 140 ms), delay 7 Steps (140 ms)`.

The delay stays fixed for the session (ADR 0017). Changing it mid-game (Age of Empires style: the host announces "delay D from Step S") is a later upgrade. Leave a `ponytail:` note for it.

The protocol changes, so the netplay version goes up. A joiner running the old version gets the existing REJECT for a version mismatch.

**Blocked by:** None (can start immediately).

**Status:** ready-for-agent

- [x] Without `--delay`, the host measures the round trip during the handshake and picks the delay with the formula above. The joiner plays with the same delay.
- [x] `--delay N` skips the measurement and behaves as today.
- [x] Both peers print the delay. The host also prints the median and 95th-percentile ping.
- [x] The tests cover the delay formula: flat 8 ms samples give 2, the 80–280 ms AWDL pattern gives about 7–8, and huge samples clamp to the maximum.
- [x] The tests cover the auto handshake: on the fake clock, READY comes after the probe, and both peers agree on the delay. The wire-format test is updated for the new version and packets.
- [x] On loopback, the game picks 2 and has 0 stalls.
- [ ] Two Macs on Wi-Fi with AWDL on: the delay chosen and the stall line from both peers are recorded here. The stalls should be far fewer than 471 in 6289 Steps.
- [x] The README's Netplay section says the delay is measured and that `--delay` overrides it.
- [x] ADR 0017 says the delay is chosen by the host from the measured ping and stays fixed for the session.
- [x] Delay is in `GLOSSARY.md`.
- [x] `mise run test` passes.

## Comments

Loopback on one Mac, 15 s each: without `--delay` the host printed `ping 1 ms (95%: 3 ms), delay 2 Steps (40 ms)`, the joiner `delay 2 Steps (40 ms)`, and both `275 Steps, 0 stalls`. With `--delay 2`: no ping line, `349 Steps, 0 stalls` on both.

The ticket's example line (`95%: 140 ms`, `delay 7 Steps`) doesn't follow the formula: a 140 ms 95th percentile gives 5 Steps. The README uses a consistent example.

While waiting, the window used to present a frame every loop, and with vsync that made the joiner answer PINGs only once per refresh (loopback measured 16 ms). It now clears the window once and polls every 1 ms.
