# 03: How one player kills the other

Status: done

Spec: [Two-player play](../spec.md).

**What to build:** the answer to how one player's rod, or an enemy that player smashed, kills the other player in the original. Find the routine or routines (a rod tip on a player, a carried or thrown enemy landing on one, or both), whether they're translated, and what a master run has to do to set each one off.

- AFK: the disassembly and the C translation, no recording.
- Name what's found, export it to `re/symbols.txt`, and add a note to `re/notes.md`.
- If a case can't happen in the original (no such path), say what in the code rules it out.

**Blocked by:** None (can start immediately).

- [x] Each way one player kills the other is named, with its address, whether it's translated, and how to set it off in a run, under `## Comments` here and in `re/notes.md`.
- [x] 05's plan for its kills is updated if the findings change it.

## Comments

One way, not three. Full write-up in `re/notes.md` under "Kills between players"; names added to `re/symbols.txt`.

- **Smashed enemy** (`EnemySmashed`, `$8738`, translated). After a smash that leaves the enemy alive (smash 1 or 2 of its 3) and lands on screen over a floor or ladder, the enemy is in state 5 for 7 frames and calls `EnemyTouch` (`$8EBC`) each frame. That kills any player within 13 px across and 11 px up or down, whoever smashed it. It lands 42 px (`$2A`) behind the smasher on its row (`SmashSwingLeft` `$ABF8` / `SmashSwingRight` `$AC08`), so the smasher is never hit. In a run: A faces away from B, catches an enemy in front and smashes it once, with B 29 to 55 px behind A on the same floor and done blinking in. Or B walks into the landed enemy within the 7 frames.
- **Rod tip on a player: no such path.** `TaskRodTip` (`$9B82`) has no collision check. `P_HOLD` is read only by `PlayerHolding` (`$8D90`), whose callers are all enemy, boss or bonus tasks.
- **Carried, swung, dropped or knocked enemy: no such path.** States 4, 3 and `$A` make no touch check. The swing (`PlayerSwinging`, `$8DD2`) only knocks other enemies (`EnemyHitSwung`, `$8C72`). Boss-stage minions can't be caught, so there's no kill between players on a boss stage.

Every `P_DYING` write in the image (16 `st ($7,a4)`) follows `PlayerTouching` (`$8EF0`) in an enemy, shot, boss or bobber task; none is in player code.

05 updated: its kills are smash kills, on a normal level.
