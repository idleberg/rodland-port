# 01: Stop-site survey and run plan

Status: ready-for-agent

Spec: [Close the untranslated stops](../spec.md).

**What to build:** a list of every remaining `Untranslated` site, each with what reaches it in a one-player game (a level, a flow such as a block transition, picture or ending, or an input) or, for an unreachable one, the reason. The game's structure, read from the code: how many levels there are, where the every-tenth-level flow (`$46D2`) and picture 5 (`$4626`) come, where each boss is and how the game ends. From that, a plan of master runs, one per stretch, sized so one sitting can record it, and a ticket file for each run after 03.

- AFK: Ghidra and the C translation, no recording. Name what's found, export it to `re/symbols.txt`, and put notes in `re/notes.md`.
- The list goes under `## Comments` here, one line per site: name, address, what reaches it, and which planned run covers it.
- For each site marked unreachable (spec: the high-score save retry, `ObjectAlloc` failing, a score popup record past chip RAM, the demo recorder), say what in the code rules it out. Leave its `Untranslated` call in place.
- The new run tickets follow 02 and 03: what the run plays, the stops it should reach, the record/capture/parity steps, blocked by the run before it. If the structure changes 03's scope, re-scope or split 03 too.

**Blocked by:** None (can start immediately).

- [x] Every `Untranslated` site in the code is listed with what reaches it, or why nothing does.
- [x] The game's level count, block transitions, story pictures, bosses and ending are in `re/notes.md`, with addresses.
- [x] A ticket file exists for each planned master run after 03, with its blocking edge.
- [x] `re/symbols.txt` round-trips (import, then export, gives no diff).

## Comments

Levels are `LevelIndex` (0-based). Structure, addresses and how each fact was read are in `re/notes.md`, "Game structure". In short: 40 levels; a boss stage (`$46D2`) after L9, L19, L29 and L39; pictures 2, 3 and 4 after L1, L13 and L39; beating the last boss (`$19`) sets `GameWon` and shows picture 5, then game over and the high-score entry.

### Stop sites (30)

- `LevelPlay scrolled in`, `$C050`: every level from L2 on that slides in (not after a picture, a boss stage, EXTRA or the game's start). First at L3. **master6**.
- `btst past a word`, `$8C6A`/`$8C6E` (`CellsNear`), and `$AC44` (player): an object off the left or right edge (enemy x < -6 or ≥ `$106`). Seen on L3. **master6**.
- `bonus` (`BonusTask`): an enemy smashed to death leaves the bonus its path byte picks. Path 1 `$9E9C` (L2, L3) and path 3 `$A31E` (L3) **master6**; path 4 `$A0B6` (L5) **master7**; path 5 `$A20E` (L11) **master9**; path 6 `$9F94` (L16) **master10**. Kills after every flower is picked leave an EXTRA letter instead.
- `bonus floor bit past column 15`, `$A42E`/`$A440`/`$A512`/`$A60C`: a bonus left past an edge, by an enemy killed off-screen as in `$8C6A`. Not aimed at; parity names it in whichever run gets there, likely **master6**.
- `sound effect`: 7 (`TaskBonus1`'s, L3, **master6**), `$B` (`TaskBonus4`'s, L5, **master7**), `$D` (a lift shot with the rod, L4, **master7**). 9 and `$C`: **unreachable**, nothing in the image plays them (no `moveq #n,d1` before a call, no other reference to `$E71E`/`$E648` but `SfxTable`).
- `music command`: **unreachable** by the song data: every track command the 10 songs in `SongTable` use is translated.
- `EnemyAttack kind 2 shot`, `$882E`: kind 2 attacks only from L2 with fewer than 6 enemies left (`$90A4`), and no level from L2 to L8 has a kind 2 (it's on L0, L1, L9, L30, L32, L33, L35, L38, L39), so first on L9 (two of them). **master8**.
- `EnemyAttack kind 8 swoop`, `$887A`: L14. **master10**.
- `EnemyAttack kind $A shot`, `$894E`: L15. **master10**.
- `EnemyAttack kind $D shot`, `$88CE`: L25. **master13**.
- `PlayGame every tenth level`, `$46D2`: after L9 first. **master8**, then **master11**, **master13**, **master15**.
- `TaskEnemy type`, `$6106` (kinds `$16`..`$19`): the four bosses, `$16` after L9 (**master8**), `$17` after L19 (**master11**), `$18` after L29 (**master13**), `$19` after L39 (**master15**).
- `ObjectDraw short screen`, `$551E`: `BossStageOn`, set for every boss stage. **master8**.
- `ObjectDraw both lists`, `$5542`/`$558A`: `ObjectVanish`/`ObjectReappear`, called only by bosses `$16`, `$17` and `$19`. **master8** first.
- `PlayGame picture 5`, `$4626`: `GameWon`, set when boss `$19` is beaten (`$633C`). **master15**.
- `LevelCellPair`, `$5D84`: L17, L19, L22, L30. **master11**.
- `EnemyAppear held`, `$A7B8`: an enemy caught (state 4) during the puff `EnemyLook` plays when its look changes (the hurry freezing it, or the last flower picked). Any level; **master6** tries it (catch an enemy, then pick the last flower while holding it).
- `TaskLadder taken`, `$A794`: a ladder piece (`$A6F8`) put where `LadderMap` already has a ladder; the piece ends at once. Any level with ladders; **master6** tries it.
- `PlayerRod past column 15` (`$AA76`), `PlayerTerrain on a lift past column 15` (`$AD84`), `PlayerTerrain floor bit in d3's leftovers` (`$AD36`): the player at x < 0 or ≥ `$100`. `PlayerTerrain`'s wall checks (`$AD3A`) keep a walking player inside, and lifts rise in columns 5..`$B`. No trigger known; not aimed at. Parity names it if a run gets there.
- `resume point` (`sched.c`): not a game site. Each new run's frame-0 dump may park a task at a return the table lacks; translated per run, as the spec says.
- `Walk key`, `$CE70`: **unreachable** in practice (ticket 04). `VblKeyCommands` clears the key before the VBL tasks run, so Space counts only if its interrupt lands mid-handler on the one frame walker 2 arrives; the port's input log can't place a key there. Translated anyway and checked in `test_hiscore_show`; no `masterW`.
- `HiScoreSave retry`, `$C8AC`: **unreachable**. The original retries only on a failed write to sector `$6DF` (a write-protected disk, say); the port's `DiskIo` write always returns 0.
- `ObjectAlloc fails`, `$5464`: **unreachable**. `SpawnTask` (`$520A`) allocates through `AllocMemWait` (`$4F8C`), which loops until it gets a block and never returns 0.
- `BankFreeAll`, `$B43E`: **unreachable** in practice, memory running out. The heap is `$25368..$80000` (`$5AC98`). Summing `PackTable` sizes, the most a level holds at once (boot banks, the five common level banks, two level banks, a map pack, the track buffer, two mirrored banks) is about `$27A00`; a boss stage holds less. No master run has turned `COLOR00` red.
- `ScorePopup record past chip RAM`, `$A674`: **unreachable**. Every object that pops a score sets `OBJ_RECORD` to the player that hit it (the 22 `move.l a4,$15C(a5)` sites), except a lift shot (`LiftShot`). A lift keeps what `ObjectAlloc` copied from its spawner, the main-list task running `LevelSetup`: the long `$15C` into that task's `$116` block, past its end. In every tier 2 dump of master1..5 the two main-list blocks hold `$07F80FFC` there (`$3B990`, so `+$28` lands at `$F81024`, Kickstart ROM, which the port already skips) or 0 (`$3C350`, chip). Neither is past chip RAM. master7's first lift shot confirms which.
- `ObjectExit children` (`$5350`) and `ObjectExit parent` (`$530E`): **unreachable**. `OBJ_PARENT`/`OBJ_CHILDREN` are written only by `ObjectLinkChild` (`$52EC`), whose callers `$53BE`/`$53C4` nothing calls (byte scan of every `bsr`/`bra`/`jsr`/`lea` and absolute long in `main.bin`).
- `PlayerReadInput record`, `$B3BC`: **unreachable** in a one-player game: the demo recorder, set only in demo mode (`DemoStreamStart`, down held as a demo level starts). Out of scope.

### Run plan

Each run plays from boot. Splitting keeps each run's new ground to about three levels, or a boss stage and the levels before it.

| Ticket | Run | Plays (new ground) | Stops it should reach |
|---|---|---|---|
| 02 | `master6` | L3, into L4 | scrolled in, `btst` past a word, bonus paths 1 and 3, sound 7; tries held puff and ladder taken |
| 03 | `master7` | L4..L6, into L7 | lift shot (sound `$D`), bonus path 4 (sound `$B`), kind 5 |
| 05 | `master8` | L7..L9, boss stage 0, into L10 | kind 2 shot, `$46D2`, boss `$16`, short screen, both lists, boss clear |
| 06 | `master9` | L10..L13, picture 3, into L14 | kinds 6 and 7, bonus path 5, picture 3 |
| 07 | `master10` | L14..L16, into L17 | kind 8 swoop, kind `$A` shot, bonus path 6 |
| 08 | `master11` | L17..L19, boss stage 1, into L20 | `LevelCellPair`, boss `$17` |
| 09 | `master12` | L20..L24, into L25 | kinds `$B` and `$E` |
| 10 | `master13` | L25..L29, boss stage 2, into L30 | kind `$D` shot, kind `$C`, bobbers, boss `$18` |
| 11 | `master14` | L30..L34, into L35 | L30's lifts, bobbers and cell pairs together |
| 12 | `master15` | L35..L39, picture 4, boss stage 3, the ending | boss `$19`, picture 5, game over and high-score entry after a win |

03 is re-scoped to L4..L6, and the first boss stage moved to 05.
