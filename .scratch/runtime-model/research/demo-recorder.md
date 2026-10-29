# Demo recorder

Ticket: `.scratch/runtime-model/issues/03-demo-recorder.md`. Static analysis only (Ghidra 12.2 listing of `out/main.bin` at `$100`); nothing here has been run in an emulator. `a6` = `Vars` (`$1F488`).

## Answer

**What the strings are.** `DEMO` (`$AF74`) and ` RECORD` (`$AFF0`) are HUD text, not a menu. `$AF04` draws `DEMO` in place of the level number while `DemoMode` (`$351A(a6)`) is set. `$AF8C` (one call per player) draws ` RECORD` in place of a player's score while that player is recording (`$C(player)`).

**What is stored (confirmed).** Each player has a run-length stream of `(input byte, frame count)` pairs. Nothing else is stored: no RNG seed, no level number, no header, no terminator.

- Input byte = the low byte of the player's `JoyPort` word: bit 0 up, bit 1 left, bit 2 down, bit 3 right, bit 7 fire (decode table at `$B8A2`, built by `ReadJoysticks` `$B828`).
- Count = number of frames (ticks) the byte is held. 0 means 256, and playback treats it that way. Recording just does `addq.b #1`, so a run longer than 256 frames wraps and loses multiples of 256. That's a latent bug; the shipped data never needs it.
- `PlayerReadInput` (`$B38C`) is called once per tick by the player task (`$B306`..`$B314`, `WaitFrame` loop on the VBL list). It returns the live byte, the playback byte (`$B(player)` set), or the live byte while also appending it to the stream (`$C(player)` set): a new pair when the byte differs from the previous frame's (`$E(player)`), otherwise count+1.
- Stream cursor `$4A(player)`, playback countdown `$4F(player)`, stream base `$46(player)`.

**Where it lives (confirmed).** In the main image, not in a pack. `PlayersInit` (`$B19E`) sets the bases: player 1 `$22E0C`, player 2 `$2320C`. Each has 4 slots of `$100` bytes (128 pairs), one per demo, so the whole area is `$22E0C`..`$2360B`. The boot-time `Vars` clear (`$4B26`: `$1CC2` words from `$1F488`) stops exactly at `$22E0C`, so `Vars` is `$3984` bytes and the demo data sits right after it and survives the clear. Slot = `DemoIndex` (`$3530(a6)`, 0..3, advanced mod 4 after each demo at `$4572`). The level per slot comes from `DemoLevels` (`$459A`): `4, 11, 23, 25` (0-based, so levels 5, 12, 24, 26).

Shipped data (all 8 slots start with byte `$04`, held down, which is the record trigger below):

| Slot | P1 pairs / frames | P2 pairs / frames |
|---|---|---|
| 0 (level 5) | 84 / 1575 (31.5 s) | 122 / 1854 |
| 1 (level 12) | 106 / 1598 | 115 / 2289 |
| 2 (level 24) | 127 / 2328 | 128 / 2020 |
| 3 (level 26) | 128 / 2625 | 128 / 1702 (52.5 s max) |

Unused pairs are `00 00`, which plays back as "no input" in 256-frame runs, forever.

**How a demo runs (confirmed).** `RunDemo` (`$4536`), called from the attract loop when no player is active:
1. clears `RandomSeed` (`$453C`, `clr.l $3528(a6)`);
2. saves a few player fields and `LevelIndex` (`$352C`);
3. sets `DemoMode`;
4. waits for a player to be active, then runs `PlayGame` (`$45A2`), which in demo mode plays exactly one level, `DemoLevels[DemoIndex]`;
5. restores the saved fields and advances `DemoIndex`.

Both player tasks (`TaskPlayer` `$B23E`) join without waiting for fire when `DemoMode` is set, so **every demo is a 2-player game** with one stream per player. Several game routines skip score, RNG and other work in demo mode (`$8BBC` skips a `RandomNext` call, `$8372`, `$9AEA`, `$A852`, `$DC38`, `$4930`, `$49BC`, `$4D00`).

The demo ends when:
- fire is pressed on either port while nobody is recording (`VblKeyCommands` `$BDBE` → `$BE38`: sets `$351C`, clears both players' lives `$44(player)`);
- or both players are out of lives;
- or the level ends: `$9AC8` sets `$3521` straight away in demo mode once `$15D4` reaches 0. That `$15D4` = 0 means "level cleared" is inferred.

**Can a player start RECORD? Yes, no cheat needed (confirmed in code, not tested).** `DemoStreamStart` (`$B34E`) runs at every spawn of a life. In demo mode it points the stream at the slot start, then reads that player's live port:
- exactly `$04` (down, nothing else, no fire) → record mode;
- anything else → playback.

So holding the joystick **down** while an attract demo's level starts makes that player record. P1 reads `JoyPort1` (`$72(a6)`, the joystick port). P2 reads `JoyPort0` (`$74(a6)`, port 0 joystick, or the keyboard direction bit from `$63(a6)` bit 5; which key that is was not checked). While recording:
- fire no longer aborts the demo (`$BDC4` checks `$17AC|$17FC`);
- the HUD shows ` RECORD`.

The recording overwrites that slot in RAM. It plays back the next time the demo cycle reaches that slot (4 demos later), until reset. Nothing writes it to disk: the only references to `$22E0C`/`$2320C` are in `$B19E`. The developers presumably saved it with a RAM monitor (inferred). The record path has no bounds check: more than 128 changes runs into the next slot (P1 slot 3 into P2 slot 0, P2 slot 3 past `$2360C`).

**Does playback reproduce a whole level deterministically? Within one life, yes by design (mostly confirmed). Across a death, no.**

For it:
- the seed is forced to 0 right before every demo;
- input is fed once per tick from a VBL-list task;
- every `RandomNext` caller found is enemy/object code or `$B3E4`, plus the main-list task `$9838`, which is paced by `WaitTicks`;
- the shipped streams are exactly what the record path produces (first pair `$04`, i.e. down held at the start).

Breaks:
- **The stream rewinds to the slot start on every respawn** (`$B34E` runs per life). Record and playback both restart from the start, so a death mid-demo replays the level-start input against a different world. Only demos recorded without dying are faithful. Whether the shipped demos die or clear their level can't be told statically.
- In a session where only one player records, the other player plays back the old stream. Replaying the new recording plays back the same old stream for that player, so the pair stays consistent.

Not checked (open): whether any main-list task advances `RandomSeed` at a CPU-time-dependent rate during a level; `$78D8` also reads `RandomSeed` directly.

Correction to `re/notes.md`: `RandomSeed` is cleared only at `$453C`, which is inside `RunDemo` and runs **at the start of each demo, not each game**. No other write clears it, so a real game starts from whatever value the last demo and attract screens left.

## Notes section

```markdown
## Demo recorder

Source: `.scratch/runtime-model/issues/03-demo-recorder.md`.

Attract mode plays 2-player demos from run-length input streams stored in the main image. Holding **down** while a demo level starts records over the stream instead; no cheat needed. The HUD shows `DEMO` (`$AF74`, in place of the level number) and ` RECORD` (`$AFF0`, in place of the recording player's score).

| Routine | Address | What it does |
|---|---|---|
| `RunDemo` | `$4536` | skip if a player is active; `clr.l RandomSeed`; save player fields + `LevelIndex`; set `DemoMode`; wait for players; `PlayGame`; `DemoIndex = (DemoIndex+1)&3`; restore. |
| `PlayGame` | `$45A2` | level loop. Demo: `LevelIndex = DemoLevels[DemoIndex]`, one level only. Game: up to level `$28`. |
| `AnyPlayerActive` | `$463A` | `Player1.active | Player2.active` → flags. |
| `PlayersInit` / `PlayerInit` | `$B19E` / `$B1EA` | per player: input port ptr `+$16`, stream base `+$46`, HUD pos; spawn `TaskPlayer`. |
| `TaskPlayer` | `$B23E` | VBL-list task. Joins on fire, or at once in demo mode (so both players play every demo). |
| `PlayerLife` | `$B2BC` | per life: `DemoStreamStart`, then each tick `+$E = +$D; +$D = PlayerReadInput; WaitFrame` until dead. |
| `DemoStreamStart` | `$B34E` | clear `+$B`/`+$C`. Demo only: cursor `+$4A = base + DemoIndex*$100 - 2`, `+$4E.w = 1`, `+$D = $FF`; live port byte `== $04` (down only) → record `+$C`, else playback `+$B`. Runs every respawn, so the stream rewinds on death. |
| `PlayerReadInput` | `$B38C` | live byte from `(+$16)`. Playback: `--+$4F == 0` → next pair, reload count; return pair byte. Record: byte ≠ `+$E` → new pair `(byte, 0)`; count++; return live byte. |

Stream: `(input, count)` byte pairs, input = `JoyPort` low byte (bit 0 up, 1 left, 2 down, 3 right, 7 fire; table `$B8A2`), count in ticks with 0 = 256 (recording wraps silently past 256). No seed, header or terminator; `00 00` = idle.

| Data | Address | |
|---|---|---|
| `DemoLevels` | `$459A` | 4 words: `4, 11, 23, 25` (0-based levels per slot) |
| `DemoInputP1` | `$22E0C` | 4 slots × `$100` (128 pairs), first byte after `Vars` (boot clear `$4B26` is `$3984` bytes) |
| `DemoInputP2` | `$2320C` | same; ends `$2360B`. No bounds check on record. |
| `Player1` / `Player2` | `$20C28` / `$20C78` | `$17A0(a6)` / `$17F0(a6)`, `$50` bytes. `+0` active, `+$A` EXTRA letters, `+$B` playback, `+$C` record, `+$D` input, `+$E` prev input, `+$16` port ptr, `+$28` score, `+$44` lives, `+$46` stream base, `+$4A` cursor, `+$4F` count |
| `DemoMode` | `$229A2` | `$351A(a6)` |
| `LevelIndex` | `$229B4` | `$352C(a6)`, 0-based |
| `DemoIndex` | `$229B8` | `$3530(a6)`, 0..3 |

Demo ends on fire from either port unless a player is recording (`VblKeyCommands` `$BDC4` → `$BE38`: sets `$351C`, zeroes both players' lives), when both players are out of lives, or at level end (`$9AC8` sets `$3521` immediately in demo mode).

`RandomSeed` is cleared only by `RunDemo` (`$453C`), not at game start. Playback is deterministic for a death-free demo: seed 0, one input byte per tick from a VBL-list task. A death rewinds the stream and desyncs.
```

## Symbols

```
00004536 RunDemo code
0000459A DemoLevels data
000045A2 PlayGame code
0000463A AnyPlayerActive code
0000B19E PlayersInit code
0000B1EA PlayerInit code
0000B23E TaskPlayer code
0000B2BC PlayerLife code
0000B34E DemoStreamStart code
0000B38C PlayerReadInput code
00020C28 Player1 data
00020C78 Player2 data
000229A2 DemoMode data
000229B4 LevelIndex data
000229B8 DemoIndex data
00022E0C DemoInputP1 data
0002320C DemoInputP2 data
```

## Consequences

For [05 reference emulator and log](../issues/05-reference-emulator-and-log.md):

- **The game's demo format is not a usable general input log.** It covers only demo mode, the 4 fixed levels and slot sizes (128 changes per player), with no title screens, level select, keys (pause, ESC) or overrun bit. A death rewinds it, and runs longer than 256 frames are corrupted. The emulator's native recording or a per-frame log stays the answer for general runs.
- **The per-frame log should use the game's own input byte.** One byte per port per frame in `JoyPort` layout (bit 0 up, 1 left, 2 down, 3 right, 7 fire), plus `LastKeyCode` and the overrun bit. The demo RLE expands to it trivially, so the shipped demos become log fixtures for free.
- **The shipped demos are a free first parity target that needs no input injection.** Boot, leave the attract loop alone, and the original plays 4 two-player levels from seed 0 with fixed input. That works in FS-UAE without `record=` and in the port without any log. It tests enemy AI, the RNG, collisions and level loading before the input path is wired up. The frame where each demo starts still depends on boot and load timing, so align on `RunDemo` entry (`$4536`) or `DemoMode` going high, not on the absolute frame number.
- The record path itself (hold down at demo start) is a cheap way to make extra deterministic fixtures in the emulator: dump `$22E0C`..`$2360B` afterwards. Only for death-free runs on the 4 demo levels.

Open questions:
- Do the shipped demos clear their level, run out of lives, or idle until something else ends them? Run them once in the emulator and watch `$3521`, `$15D4` and lives (`$20C6C`/`$20CBC`).
- Is `$15D4` = 0 really "level cleared", and what is `$3520` (set by `$633C`, ends the per-life loop)?
- Does any main-list task (paced by bare `Yield`, so CPU-time dependent) call `RandomNext` during a level? Every caller found looks like a VBL-list object or a `WaitTicks`-paced task, but the list membership of each object was not traced.
- What follows `$2360B` (overflow target of a long P2 slot-3 recording)?
- Which key sets `$63(a6)` bit 5 (P2 keyboard down, i.e. the P2 record trigger)?
- `re/notes.md` says `RandomSeed` is cleared "at the start of each game"; that's wrong (see Answer). The seed at real game start is whatever the attract mode left.
