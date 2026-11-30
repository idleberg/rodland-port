# Known issues

## Wi-Fi between Macs

On Wi-Fi, a Mac's AirDrop and Handoff radio (AWDL) holds back network traffic for up to a quarter of a second, several times a second. The game stutters on both machines, even on a fast home network. To check, run `ping <other machine's address>`: times that jump above 50 ms and then shrink over the next few pings point to AWDL. When AWDL is on, the port says so as the network game starts: `rodland: netplay: AWDL (AirDrop/Handoff) is on: on Wi-Fi it adds lag spikes, see "Wi-Fi between Macs" in KNOWN_ISSUES.md`. Each Mac checks only itself.

To keep AirDrop and Handoff working, set your router's Wi-Fi to one of the channels AWDL uses itself, so the radio doesn't have to hop away: 44 or 149 on 5 GHz (44 is common in Europe, 149 in the US), or 6 on 2.4 GHz.

If that doesn't help, or you can't change the router, turn AWDL off. Run this on both Macs:

```sh
sudo ifconfig awdl0 down
```

macOS turns it back on whenever a feature asks for it. In System Settings, turn off Handoff, set AirDrop to "No One", turn off AirPlay Receiver and turn off Universal Control. If it still comes back, keep it off while you play:

```sh
sudo -v && while true; do sudo ifconfig awdl0 down; sleep 1; done
```

AirDrop and AirPlay work again after `sudo ifconfig awdl0 up` or a restart. With AWDL on, the host picks a longer delay by itself. If the game still stutters, start the host with a higher `--delay`, or connect one machine with a cable.
