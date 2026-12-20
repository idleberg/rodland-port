# 02: Prototype the launch screen in Nuklear

**What to build:** A throwaway prototype that answers two questions. Does a launch screen drawn with Nuklear, in the game's window, give the launcher what 01 found missing: a dropdown, a checkbox, and text fields that check their input? And which control should switch the netplay controls on? This ticket builds no launcher.

The layout follows the Apple HIG's defaults, which hold on the other platforms too:

- One window, the game's own (black, integer-scaled), drawn by Nuklear in the debug font the stop message uses.
- One Launch button for every mode. It's the default button (Return), the last one in the row. Quit is to its left (Escape).
- The mode is a set of mutually exclusive choices (the HIG: "Prefer a set of radio buttons to present mutually exclusive options"). The controls that only apply to one mode are indented under it ("By using alignment … and indentation, you can show dependencies"). F1 cycles three ways to pick it:
  - radio buttons: Play on this machine, Host a netplay game, Join a netplay game;
  - a "Play over the network" checkbox, with Host and Join radio buttons under it;
  - a segmented control: Play, Host, Join.
- F2 switches the controls a mode doesn't use between dimmed and hidden.
- Host: a port that only takes digits (1 to 65535), and a delay dropdown (Auto, or 1 to 30 steps).
- Join: an address (host, host:port, [ipv6]:port), which you can type or paste. It's checked when you leave the field or launch, as the HIG has it for text fields, and the error shows under it.
- Keep high scores: for Play and Host. The joiner plays the host's table.
- Launch prints the equivalent command line to stderr and shows it under the buttons, but doesn't quit, so every path can be tried in one run.

The prototype is a separate executable that links SDL3 and Nuklear only (FetchContent, v4.13.4, with its upstream SDL3 renderer), with no core and no ADF. One mise task builds and runs it. It's clearly marked as throwaway.

Naming: as in 01, "Join" in the glossary means a player entering the game on fire. The labels are among the things to judge.

Once you've tried it, record below the verdict (the toolkit, the mode control, dimmed or hidden) and the name of the throwaway branch that holds the prototype (it doesn't go to main).

**Blocked by:** 01 (done)

**Status:** done

- [x] One mise task builds and runs the prototype
- [ ] Each path ends in the right command line: Play with Keep, Host with a port, a delay and Don't keep, Join with a typed address, Join with a pasted address
- [ ] A bad port or address shows its error and launches nothing
- [ ] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [x] Verdict, and the throwaway branch name, recorded below

## Comments

**2026-12-20, verdict: not worth it.** Nuklear in the debug font looks neither native nor like Rodland, and its widgets have no keyboard navigation between them. The settled question: a launcher that isn't native has to be drawn in Rodland's own style, with the game's font, palette and title picture. 03 prototypes that.

The mode-control question goes away with it. Single player becomes one action, and netplay opens its own steps (host, or join, then their details), so there are no netplay controls to switch on. The path boxes above were left unchecked once the verdict made them moot. No throwaway branch: the prototype was replaced in place by 03's, on the same target and mise task. Its source can be rebuilt from this ticket and Nuklear v4.13.4.
