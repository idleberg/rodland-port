# 03: Warn about AWDL at netplay start, and the router-channel tip

**What to build:** on macOS, when a netplay session starts and this Mac's `awdl0` interface is up, the peer prints one line to stderr. The line says AWDL (AirDrop/Handoff) is on, that on Wi-Fi it adds lag spikes, and to see the README. Each peer checks only its own machine. Other platforms print nothing.

The README's "Wi-Fi between Macs" section gains a fix that keeps AirDrop and Handoff working: set the router to one of AWDL's own "social" channels, so the radio doesn't need to hop. That's 44 or 149 on 5 GHz (44 is common in the EU, 149 in the US), or 6 on 2.4 GHz. The section also mentions the warning line.

Background: Apple offers no public API to calm AWDL. Game-streaming apps leave it to helper apps that turn `awdl0` off as root. The game won't do that itself.

**Blocked by:** None (can start immediately).

**Status:** ready-for-agent

- [x] On macOS with `awdl0` up, starting `--host` or `--join` prints the AWDL warning once.
- [x] With `awdl0` down, and on Linux and Windows, no warning prints.
- [x] The README's Wi-Fi section has the router-channel tip and mentions the warning line.
- [x] `mise run test` passes, and the Windows build still builds.
