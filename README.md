# Rodland

A native port of the Amiga game *Rodland* (1991) to macOS, Windows and Linux. The game code is reimplemented in C from the reverse-engineered 68000 original, and it runs on SDL3.

## Game data

The game data isn't included. You need your own Rodland Amiga disk image (`.adf`), and the port reads all graphics, sound and levels from it. The image is only ever read, never changed.

The port finds the disk image in this order:

1. the path given on the command line
2. `rodland.adf` next to the binary
3. the path it remembered from the last run
4. a file dialog that asks you for it

## Building

You need [mise](https://mise.jdx.dev) and a C compiler. mise provides CMake and Ninja, and SDL3 is downloaded during the build.

```sh
mise run build      # builds build/rodland
mise run play       # builds and starts the game
```

On macOS, `mise run bundle` also wraps the binary in `build/Rodland.app`, so the window opens in front with focus.

## Controls

- **Player 1:** the first gamepad (D-pad or left stick, south button to fire).
- **Player 2:** the arrow keys, with Shift or Alt to fire, or the second gamepad.
- **F11** or **Alt+Enter** toggles fullscreen. **Ctrl+Q** quits.

## Netplay

Two players can play one game over the network, one on each machine. The host is player 1 and the joiner is player 2. In a network game, every keyboard and gamepad on a machine controls that machine's player.

On the first machine:

```sh
build/rodland --host
```

On the second machine, give the host's address:

```sh
build/rodland --join 192.168.1.20
```

Both wait for each other. The host measures the connection for 2 seconds and picks the input delay, then the game starts on both at the same time. Both print the delay, for example `rodland: netplay: ping 7 ms (95%: 140 ms), delay 5 Steps (100 ms)`.

- Both players need the same game data and the same version of the port. Otherwise the host rejects the joiner.
- The default port is UDP 7777. To use another one, pass it to both: `--host 7800` and `--join 192.168.1.20:7800`.
- `--delay <steps>` on the host skips the measurement and sets the input delay by hand (one Step is 20 ms). Raise it if the game still stutters.
- On the internet, the host must forward the UDP port on their router, or both players can use a VPN such as Tailscale.
- The game stops on both machines if a player quits, if the connection is silent for 5 seconds, or if the two games drift apart.

To test on one machine, run `build/rodland --host` and `build/rodland --join 127.0.0.1` in two terminals.

When you quit a network game, the port prints how often it had to wait for the other player, for example `rodland: netplay: 6289 Steps, 471 stalls, 34866 ms stalled, longest 453 ms`. On a good connection, stalls are close to zero.

### Wi-Fi between Macs

On Wi-Fi, a Mac's AirDrop and Handoff radio (AWDL) holds back network traffic for up to a quarter of a second, several times a second. The game stutters on both machines, even on a fast home network. To check, run `ping <other machine's address>`: times that jump above 50 ms and then shrink over the next few pings point to AWDL. When AWDL is on, the port says so as the network game starts: `rodland: netplay: AWDL (AirDrop/Handoff) is on: on Wi-Fi it adds lag spikes, see "Wi-Fi between Macs" in the README`. Each Mac checks only itself.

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
