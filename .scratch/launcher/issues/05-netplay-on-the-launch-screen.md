# 05: NETPLAY on the launch screen

**What to build:** The launch screen gets NETPLAY between PLAY and QUIT, so a bundle started from the Finder can host or join a netplay game. Today that takes `--host` or `--join` on the command line. The steps, fields and labels are the ones 03 prototyped and judged (`prototype/launcher-rodland-look`):

- **After NETPLAY:** HOST A GAME, JOIN A GAME, BACK.
- **Host:**
  - PORT (7777);
  - DELAY: AUTO, or 1 to 30 Steps. Left and right change it, and picking it steps it on;
  - START and BACK, on one line.

  The hint reads AUTO DELAY: PICKED FROM THE PING.
- **Join:**
  - HOST: the host's name or address;
  - PORT (7777);
  - START and BACK.

  The hint reads THE HOST'S NAME OR IP ADDRESS. The font has no brackets, so the port has a field of its own. A pasted host:port, [ipv6]:port or [ipv6] fills both fields, while a bare IPv6 address stays whole. A long address shows its end.
- **Fields:**
  - Each field takes typing, pasting (Cmd+V, Ctrl+V) and Backspace, but only characters it can hold: digits for the port, and letters, digits and `.-:%` for the host. There's no cursor movement inside a field.
  - Text input is on only while a field is picked, and the picked field shows a blinking cursor in colour 8.
  - A form's lines start at one column so their labels line up, and nothing moves as you type.
- **Hints and errors** stand on row 22, where the title's copyright lines stand. Errors are in the high-score heading's pattern ($CEA2, red). One longer than a line wraps onto row 24.

START checks the fields first. An empty or malformed host, or a port outside 1–65535, shows its error and starts nothing. Otherwise START does what `--host <port> --delay <steps>` or `--join <host>:<port>` does, with the same defaults: the host keeps its high-score file unless `--no-hiscores` is given, and the joiner boots with the host's table.

Netplay errors before the game boots go back to the step with the reason in red and the fields as they were, instead of showing a message box and quitting. That covers:
- a host name that can't be found;
- a port that can't be bound;
- a handshake that ends: no answer from the host, another netplay version, or another disk.

Started with the flags, these errors stay message boxes, as today.

Waiting for the peer becomes a step too, instead of today's black window: WAITING FOR A PLAYER on the host and CONNECTING TO THE HOST on the joiner, each with BACK. BACK or Escape closes the connection and goes back to the step. Closing the window quits, as now.

One parser: the paste splits host:port and [ipv6]:port with net_join's own code, moved into a function net.h exports, not with a second copy.

**Blocked by:** 04

**Status:** done

- [x] Each path starts the right game, with a host and a joiner on one machine as in the README: Host with the defaults, Host with a port and a delay, Join with a typed address, Join with a pasted host:port and [ipv6]:port
- [x] A bad port or host shows its error and starts nothing
- [x] Joining a host that isn't there comes back to the join step with NO ANSWER FROM THE HOST; hosting on a port that's taken comes back to the host step with the reason
- [x] BACK and Escape step back, from the waiting step too; closing the window quits
- [x] A test covers the field checks and the paste split: host:port, [ipv6]:port, [ipv6], a bare IPv6 address, a name, an empty host, and ports 0 and 65536
- [x] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [x] The README's Netplay section starts with the launch screen, and still documents the flags
- [x] `mise run test` still passes

## Comments

**2026-12-20, built.** Seen on macOS from `build/rodland`, with a host and a joiner on one machine. Every path booted both: the host's defaults (auto delay picked from the ping), port 7800 with delay 3 joined by a pasted `127.0.0.1:7800`, a typed `127.0.0.1`, and a pasted `[::1]:7777`. These were seen: an empty host, `rod%land`, a port of 0, a name that can't be found, no host on the port (NO ANSWER FROM THE HOST after 5 s), and a taken port (its reason wraps onto row 24). Escape and BACK out of the waiting step rebound the same port on the next START. A quit event while waiting (the close button's path) exited and left `last-session.log` as it was. The flags still pair, and `--join nohost.invalid` is still a message box. Not tried: a gamepad, the mouse on the new steps, and the bundle. After review, a paste into HOST replaces what was there, but that wasn't run again. Windows and Linux weren't tried: MinGW isn't installed, and Docker wasn't running.

Unlike 04's note, `hiscores.sdf` is now read before the launch screen, since the host sends its table in the handshake. A joiner picked there drops that table for the host's and never writes the file. `--join` still doesn't read it. The AWDL warning now prints once the peers connect, on both paths.

**2026-12-20, BACK dropped.** Your call after the build: no step has a BACK item, since Escape or B goes back. The waiting step's message is now its one line, in the middle, and picking it does nothing. With the mouse, the only way back is to close the window.
