# Spec: two-player play

Status: ready-for-agent

Follows [Close the untranslated stops](../untranslated-stops/spec.md), which made a one-player game playable from boot to the ending and left two-player play out of scope ("its own run later"), as [Playable level 1](../playable-level-1/spec.md) and [Widen parity](../widen-parity/spec.md) did. The unit of work is the same port loop: run parity, translate what it names, add a Musashi differential test, then run the tests and parity again.

## Problem Statement

`rodland` only plays one player. Live input feeds the port-1 stick alone, so `JoyPort0` is always 0: player 2 can't join, move or enter a name. Every attract demo is a two-player game, so most of the two-player code is already translated and checked by parity: `PlayersInit` and both `TaskPlayer`s, both HUD halves, `PlayerPick` and `PlayerOther`, and `GameOver` with its two name entries. What no run has reached is:

- player 2's controls in live play: the original's `ReadJoysticks` (`$B828`) also puts keyboard direction keys into port 0, and which keys those are isn't known yet
- one player killing the other with a rod or a smashed enemy
- the two-player menu path, player 2 alone, one player out while the other plays on, and two name entries at once

Any of these may end in an `Untranslated` stop, and none is checked against the original.

## Solution

Player 2 gets the original's port-0 keys and a second gamepad. Two research tickets settle the open questions first: which keys `ReadJoysticks` reads for port 0, and how one player's rod or smash kills the other. Then two master runs drive the port loop: player 2 alone from boot to the high-score table, then a two-player game that covers kills between players, one player out while the other plays on, and both name entries at once.

At the end of this effort, the developer can play a two-player game, or player 2 alone, from boot to the high-score table in `rodland` with no stop.

## User Stories

1. As a player, I want player 2 on the keys the original used for port 0, so that two players can share one keyboard as on the Amiga.
2. As a player, I want player 2 on a second gamepad, so that two players don't have to share a keyboard.
3. As a player, I want player 1's keyboard mapping moved if it clashes with player 2's keys, so that neither player's keys steal the other's.
4. As a player, I want to start a game as player 2 alone, so that either port can play a one-player game, as in the original.
5. As two players, I want to join from the menu and play together, with each able to kill the other, so that the two-player game plays as in the original.
6. As two players, I want one of us to go to game over while the other plays on, so that the game doesn't end until both are out.
7. As two players, I want to enter both names at once at the high-score entry, each on our own controls, so that both scores go into the table.
8. As the developer, I want a session log of a live two-player game to keep player 2's input (`joy0`), so that `parity --session` replays it.
9. As the developer, I want each two-player stretch checked by a master run under parity, so that the two-player branches are checked against the original like the rest of the game.

## Out of Scope

- Network or online play.
- Remapping controls in the UI. The mapping is fixed in code.
- More than one gamepad per player, or player 1 on the second gamepad.
- Two-player branches no run in this effort reaches. Each stays `Untranslated` until a run reaches it.

## Further Notes

Facts from the code that answer questions asked before this spec:

- **Loading figure.** `TaskLoading` picks a player by bit 0 of `TickCount`, and takes the other one if that player isn't in. Player 2 alone always gets player 2's figure. With two players it's a coin flip on each load, not strict alternation.
- **High score.** Each player's best (`P_HISCORE`, their top score over the game) goes in separately, through `HiScoreEnter` and `HiScoreRank` once per player. If either ranks, both `TaskNameEntry` tasks run at once, each on its own stick (`P_JOY`). The table is saved after both finish (`GameOver`, `$C93A`).
- **Player 2's keys.** The user's decision: player 2 uses the original's port-0 keys. If they clash with player 1's arrow keys, player 1's keyboard mapping moves.
