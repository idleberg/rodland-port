# 01: Player 2's port-0 keys

Status: done

Spec: [Two-player play](../spec.md).

**What to build:** the answer to which Amiga keys the original reads as player 2's controls. `ReadJoysticks` (`$B828`) puts keyboard direction bits into `JoyPort0` alongside the port-0 stick, through its table at `$B8A2`. Find which key codes set which bits, how they combine with the stick (OR, override, or only while no stick is in), and whether fire has a key too.

- AFK: the disassembly and the C translation, no recording.
- Name what's found, export it to `re/symbols.txt`, and add a note to `re/notes.md` next to the VBL interrupt's input step.
- List any clash with player 1's keys in `rodland`'s host key table, and with the keys the port already handles (pause, the cheat, quit).

**Blocked by:** None (can start immediately).

- [x] The port-0 key codes, their `JoyPort0` bits and how they combine with the stick are in `re/notes.md`, and the table is named in `re/symbols.txt`.
- [x] Any clash with player 1's keys or the port's other keys is listed under `## Comments` here.

## Comments

Found (details in `re/notes.md`, VBL step 3): player 2's keys are the cursor keys (`$4C`..`$4F`) for directions and any qualifier (`$60`..`$67`: Shift, Caps Lock, Ctrl, Alt, Amiga) for fire. They are ORed onto the port-0 stick, with no override and no "only without a stick". `$B8A2` is the stick decode table that both ports share (`JoyDirTable`), not a key table: the keys are separate `bset`s.

Clashes:

- **Player 1's keyboard is entirely player 2's keys.** `read_joy` (`src/main.c`) takes the arrows (= Amiga cursor keys) and RCtrl/LAlt for fire (= Amiga Ctrl `$63` and Left Alt `$64`, both qualifiers). Ticket 02 has to move all of player 1's keys, fire included. Player 1 had no keys on the original at all (port 1 reads none).
- **Port's game keys** (`Keys[]`: P, M, Space, Esc, Del, F1/Help): no clash, none of them is a cursor key or a qualifier.
- **Host-only keys:** Ctrl+Q (quit) and Alt+Enter (fullscreen) both start with a qualifier, so holding player 2's fire and pressing Q quits, and Alt+Enter fires for player 2 too. F11 is clean. On macOS Cmd+Q also quits, and Cmd stands in for an Amiga key, which is player 2's fire as well.
- **Caps Lock:** on the Amiga a locked Caps Lock holds fire. Host lock behaviour varies by OS, so 02 may want to leave it out.
- The spec's "through its table at `$B8A2`" is slightly off: the table decodes `JOYxDAT` only.
