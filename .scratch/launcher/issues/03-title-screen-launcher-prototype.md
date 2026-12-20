# 03: Prototype the launch screen in Rodland's own look

**What to build:** A throwaway prototype that answers one question: does a launch screen drawn in Rodland's own look, with a menu in steps, carry what the launcher needs? 01 ruled out SDL3's native UI and 02 ruled out Nuklear. This ticket builds no launcher.

- The game's window shows the high-score screen's plain backdrop: ScreenFill's colour 15, $234 in palette $4B06. Everything is read from the ADF at run time, so no game bytes go in the repo (ADR 0002).
- The menu is stacked in the middle, from row 12 (its middle line on row 14), at the high-score table's pitch of two rows a line (HiScoreText, $CAE6). It uses the game's second font ($1B04 + $3E0), drawn the way BigGlyph ($C61A) draws it, shadow included, in the high-score table's colours (palette $4B06). The picked line is in its top entry's pattern ($CEC2, yellow) and the other lines in the rest's ($CEE2, green). Errors use its heading's ($CEA2, red).
- The steps:
  - first: PLAY, NETPLAY, QUIT. PLAY is one action;
  - after NETPLAY: HOST A GAME, JOIN A GAME, BACK;
  - host: the port and the delay (AUTO, or 1 to 30 steps), then START or BACK;
  - join: the host's address and the port, then START or BACK. The font has no brackets, so the port has a field of its own. A pasted host:port or [ipv6]:port fills both fields.
- A bad port or address shows its error in red where the title's copyright lines stand (row 22). A hint for the step stands there otherwise.
- The arrows or a joystick move, Return, Space or fire picks, and Escape (or B) goes back. The mouse points and clicks. Left and right change the delay.
- START prints the equivalent command line to stderr and shows it at the bottom, but doesn't quit, so every path can be tried in one run.

The prototype is a separate executable that links SDL3 and the disk reader only, with no core. It reads the ADF from `$RODLAND_ADF`, else `rom/rodland.adf`. One mise task builds and runs it. It's clearly marked as throwaway.

The plain backdrop is there so the launcher doesn't just copy the game's title screen. These were tried or considered first, and dropped:
- the title picture in its own colours, as the game shows it;
- the whole title picture in grey, at 75% of its brightness;
- the title's logo alone on the plain backdrop (the logo is part of the picture, cut out by colour);
- the scenes' and boss stages' backdrops, which carry the level's platform blocks;
- the story images, which at 192×96 are smaller than the screen.

Left out: the high-score opt-out (`--no-hiscores` is for test plays and stays on the command line), the HUD panel beside the screen (the screen is centred instead), and cursor movement inside a field (only typing at the end and Backspace).

Naming: as in 01, "Join" in the glossary means a player entering the game on fire. The labels are among the things to judge.

Once you've tried it, record below the verdict and the name of the throwaway branch that holds the prototype (it doesn't go to main).

**Blocked by:** 02 (done)

**Status:** done

- [x] One mise task builds and runs the prototype
- [ ] Each path ends in the right command line: Play, Host with the defaults, Host with a port and a delay, Join with a typed address, Join with a pasted host:port and [ipv6]:port
- [ ] A bad port or address shows its error and starts nothing
- [ ] Escape and BACK step back; QUIT, Escape on the first step and closing the window end it
- [x] Seen on macOS; Windows and Linux tried with the cross builds, or noted as not tried
- [x] Verdict, and the throwaway branch name, recorded below

## Comments

**2026-12-20, verdict: worth it.** The question is settled: the launcher is drawn in Rodland's own look, with a menu in steps, as this prototype draws it. Trying it brought two changes: the high-score table's pitch of two rows a line (the first try's lines were closer), and the plain backdrop instead of the title picture (the list above). 04 builds the launch screen with PLAY and QUIT, and 05 adds NETPLAY. The path, error and back boxes above weren't played one by one. 04 and 05 carry them as acceptance criteria. Windows and Linux weren't tried. The prototype is on the throwaway branch `prototype/launcher-rodland-look`, not on main.
