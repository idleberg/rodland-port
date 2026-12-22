# Rodland

A native port of the Amiga game *Rodland* (1991) to macOS, Windows and Linux. The game code is reimplemented in C from the reverse-engineered 68000 original, and it runs on SDL3.

> [!NOTE]
> This is an unofficial fan project. It isn't affiliated with or endorsed by Jaleco, The Sales Curve or any other rights holder of *Rodland*, and it doesn't include or distribute any of the game's code or data.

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

## Development

`mise run test` builds and runs the tests. Tests that need the game data read `rom/rodland.adf` (or `$RODLAND_ADF`) and skip without it. The parity tests replay the input logs in `tests/fixtures/`, which name the exact ADF they were recorded on by its SHA-256.

Reverse engineering needs a few more tools. Set their paths in a `mise.local.toml` (gitignored):

```toml
[env]
FSUAE_BIN = "/path/to/fs-uae"     # reference runs: mise run emu, record, capture
GHIDRA_HOME = "/path/to/ghidra"   # mise run ghidra, import, symbols-export
RODLAND_ADF = "rom/rodland.adf"
KICKSTART_ROM = "/path/to/kick13.rom"
```

FS-UAE also needs a Kickstart 1.3 ROM, at `$KICKSTART_ROM`, else as `Kickstarts/amiga-os-130.rom` in its base folder (see `emu/rodland.fs-uae`). [Amiga Forever](https://www.amigaforever.com) sells the original ROMs.

- [GLOSSARY.md](GLOSSARY.md): the project's terms
- [docs/adr/](docs/adr/): the decisions that are hard to reverse
- [re/](re/): symbol names (`symbols.txt`, the single source of truth) and notes
- [AGENTS.md](AGENTS.md): conventions, for people and coding agents

The repo is set up for code-review-graph (`.mcp.json`), an MCP server that gives coding agents a graph of the code. It's optional: nothing in the build or tests needs it.

## Launch screen

The game opens on a launch screen: PLAY starts the game, NETPLAY hosts or joins a [network game](#netplay), OPTIONS picks the [controls](#controls), QUIT ends it. Pick with the arrow keys, a gamepad's D-pad or the mouse, then press Return, Space, the gamepad's south button (A) or Start, or click. Escape or the gamepad's east button (B) goes back a step, and on the first one quits.

OPTIONS shows which player has the gamepad and which the keyboard. Left, right or picking a line swaps the two players. The choice is remembered for the next run.

`--host` and `--join` (see [Netplay](#netplay)) and `--log` skip the launch screen and start right away.

## Controls

- **Player 1:** the first gamepad (D-pad or left stick, south button to fire).
- **Player 2:** the arrow keys, with Shift or Alt to fire, or the second gamepad.
- **F11** or **Alt+Enter** toggles fullscreen, and so does FULLSCREEN in the launch screen's OPTIONS. **Ctrl+Q** quits.

Without a gamepad, swap the players in the launch screen's OPTIONS: then the keyboard and the second gamepad play player 1, and the first gamepad plays player 2. The swap is remembered, and it's kept in `options.txt` in the game's settings folder as `player1=keyboard` or `player1=gamepad`. In a network game it doesn't apply: every device on a machine plays that machine's player.

The window opens as it was left: fullscreen if you quit in fullscreen, otherwise in a window at 3×. That's kept in `options.txt` as `fullscreen=1` or `fullscreen=0`.

## Netplay

Two players can play one game over the network, one on each machine. The host is player 1 and the joiner is player 2. In a network game, every keyboard and gamepad on a machine controls that machine's player.

On the launch screen, pick NETPLAY:

- **HOST A GAME** on the first machine. START waits for a player on port 7777. Change PORT to use another one. DELAY is AUTO, or 1 to 30 Steps set by hand: left and right change it.
- **JOIN A GAME** on the second machine. Type or paste the host's name or address into HOST, and START. A pasted `192.168.1.20:7800` or `[2001:db8::20]:7800` fills HOST and PORT.

Escape goes back a step, and on the waiting screen stops waiting. If something goes wrong before the game starts, such as a port that's taken or no answer from the host, the launch screen shows why in red.

The same works from the command line, without the launch screen. On the first machine:

```sh
build/rodland --host
```

On the second machine, give the host's address:

```sh
build/rodland --join 192.168.1.20
```

An IPv6 address works too, bare or in brackets with a port:

```sh
build/rodland --join 2001:db8::20
build/rodland --join '[2001:db8::20]:7800'
```

Both wait for each other. The host measures the connection for 2 seconds and picks the input delay, then the game starts on both at the same time. Both print the delay, for example `rodland: netplay: ping 7 ms (95%: 140 ms), delay 5 Steps (100 ms)`.

- Both players need the same game data and the same version of the port. Otherwise the host rejects the joiner.
- The default port is UDP 7777. To use another one, pass it to both: `--host 7800` and `--join 192.168.1.20:7800`.
- `--delay <steps>` on the host skips the measurement and sets the input delay by hand (one Step is 20 ms). Raise it if the game still stutters.
- On the internet over IPv4, the host must forward the UDP port on their router, or both players can use a VPN such as Tailscale.
- Over IPv6 there's no NAT to forward through, but the host's router or firewall must still allow inbound UDP 7777 (or the port given).
- The game stops on both machines if a player quits, if the connection is silent for 5 seconds, or if the two games drift apart.

To test on one machine, start the game twice, then host on one and join `127.0.0.1` on the other. Or run `build/rodland --host` and `build/rodland --join 127.0.0.1` in two terminals.

When you quit a network game, the port prints how often it had to wait for the other player, for example `rodland: netplay: 6289 Steps, 471 stalls, 34866 ms stalled, longest 453 ms`. On a good connection, stalls are close to zero.

On Wi-Fi between two Macs the game can stutter: see [Known issues](KNOWN_ISSUES.md#wi-fi-between-macs).
