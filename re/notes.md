# RE notes

Addresses are absolute. `a6` is always `Vars` (`$1F488`) in game code, so `$1408(a6)` = `TickCount` (`$20890`).

## Frame loop, tasks and waits

Source: `.scratch/runtime-model/issues/01-frame-loop-and-waits.md`.

### Boot path

- `$100: bra.w Start` (`$3A6E`): `HardwareInit` (all DMA/interrupts off, then DMA on, `INTENA $C000`), clear `Vars`, then falls into `Copylock`.
- `Copylock` (`$3A92`): Rob Northen trace-vector decryptor (`VEC_TRACE` + trace bit). `$3B06`..`$43B9` is ciphertext; Ghidra can't follow it statically. Plain code resumes at `MainInit` (`$43BA`), which resets `sp` to `$3632(a6)`. Before `jmp $100`, the bootblock stub at `$C0` writes `jsr $CC.w` into `$43AA`, just before `MainInit` and inside the ciphertext range, so the decrypted code calls back into the stub. The stub at `$CC` saves `a0` at `$FC`, puts `move.l d0,$3A6A.w` back at `$43AA` (the original instruction), stores `d0` (the key) at `$3A6A`, and writes 10 bytes back into the ciphertext at `$43AE - $542` = `$3E6C`. In the clean state those 10 bytes make `TaskCodeSum`'s sum 0.
- `MainInit`: allocator, task lists, display/input/sound init, `InstallVblHandler`, spawns the first tasks, then `MainLoop` (`$440C`): `bsr RunTaskListMain; bra MainLoop`, forever.
- `InstallVblHandler` (`$BD98`) also copies vector `$60` to `SavedVec60` (`$20922`). `$60` is where Copylock leaves its key, so this is probably the protection key.
- **`$C0` is written by the cracktro.** The bootblock's last stub (copied to `$7FF00`) copies the image to `$100` and `jmp $C0`. The cracktro's hunk (`$D6800` on the disk, loaded to `$50000`) is a ByteKiller-style cruncher: its code decrunches `$3EB4` bytes to `$68000` (eor.l sum 0) and jumps to `$6B6E4`. The `$C0` stub is at `$6BD0E` in there. Its 10 bytes are Copylock's plaintext, so the port hard-codes them in `frame.c` (ADR 0013) and no longer decrunches the cracktro.

### Cooperative task scheduler

The game is built on a tiny coroutine scheduler. Each task is a `$116`-byte block holding a circular-list link (`+0` next, `+4` prev), its saved `sp` (`+$E`), its own stack (top at `+$112`), a priority word (`+$112`, list kept sorted) and its block size (`+$114`).

| Routine | Address | What it does |
|---|---|---|
| `Yield` | `$5122` | save `sp` in `$E(a5)`, `a5 = next`, restore its `sp`, `rts`. The list head is the caller of `RunTaskList*`, so one pass runs every task once, up to its next yield. |
| `RunTaskListMain` | `$510A` | one pass over `TaskListMain` (`$20548`). Called from `MainLoop`. |
| `RunTaskListVbl` | `$5112` | one pass over `TaskListVbl` (`$2065E`). Called from `VblHandler`. |
| `WaitTicks` | `$515A` | yield until `TickCount` ≥ entry value + `d0`. `WaitFrame` (`$5158`) = `WaitTicks(1)`. |
| `WaitTicksAbortable` | `$49F2` | same, but bails out of the demo/attract flow on input. |
| `SpawnTaskMain` / `SpawnTaskVbl` | `$51BE` / `$51E2` | allocate a task block, insert by priority `d0`, entry `a0`, size `d1`. `SpawnTaskVblRetry` (`$51C4`) yields until the allocation succeeds. |
| `TaskExit` | `$512E` | unlink, free the block, switch to the next task. |

`TaskList3` (`$20774`) is initialised but no pass over it has been found yet.

Lists run in ascending signed priority (`$8001` first, `$7FFF` last); `SpawnTask` (`$520A`) walks back from the tail, with the head's priority set to `$8000` as a sentinel, so equal priorities run in spawn order. `TaskCount` (`$2088A`) counts live tasks.

Allocator (`$4F56`..`$50D8`): free blocks sorted by address, nodes `+0` next, `+4` size, 8-byte granules. `AllocMem` is first fit from `FreeListChip` (`$80(a6)`) only; `FreeMem` picks `FreeListHigh` (`$78(a6)`) for addresses ≥ `$80000` and merges with both neighbours (`MemMerge`). `MemInit` frees `$25368`..`$80000`. `AllocMemWait` never fails: on failure it turns `COLOR00` red, calls `BankFreeAll` and `BankLoadPending`, and retries, so `SpawnTaskVblRetry`'s retry path is dead.

Interrupt nesting: code that touches the lists does `INTENA $0024` (VBL + SOFT off), `addq #1,IntsOffNest`, and re-enables (`INTENA $8020`) when the counter returns to 0.

### What runs where

**Inside the VBL interrupt, once per frame** (`VblHandler`, `$BD08`, installed at `$6C`):

1. Ack VERTB, mask VBL+SOFT, lower IPL to 0 (CIA/keyboard can nest), save regs at `$1458(a6)`.
2. `VblKeyCommands` (`$BDBE`): handles the key in `LastKeyCode`: `$19` P toggles `Paused` (`$20D13`), plus `$46`/`$37`/`$45`. In demo mode (`$351A(a6)`), fire ends the demo. While paused, Help (`$5F`) counts up `$1889(a6)`; unpausing after exactly 5 sets `$1888(a6)`, which makes Space (`$40`) bump `$1412(a6)` and set `$3522(a6)`.
3. Unless `Paused`: `VblTick` (`$BD8E`) = `ReadJoysticks` (`$B828`), then `TickCount++`. Input is sampled once per frame: port 1 joystick + fire into `JoyPort1` (`$1F4FA`), port 0 joystick + fire + keyboard direction bits into `JoyPort0` (`$1F4FC`). **Pause freezes the tick, so every `WaitTicks` freezes too.**
   - Both sticks decode the same way: `JOYxDAT & $303`, bits 9/8 moved down to 3/2 and ORed with bits 1/0, indexes `JoyDirTable` (`$B8A2`, 16 bytes) for the direction bits (0 up, 1 left, 2 down, 3 right). Fire (bit 7) is `CIAA_PRA` bit 7 (`/FIR1`) for port 1, bit 6 (`/FIR0`) for port 0, active low.
   - **Player 2's keys:** port 0 only, after the stick, the keyboard is `bset` on top of it (OR, whatever the stick says and whether one is in or not). `KeyMatrix+9`: `$4C` cursor up → bit 0, `$4D` cursor down → bit 2, `$4E` cursor right → bit 3, `$4F` cursor left → bit 1. Any key down in `KeyMatrix+$C` (`$60`..`$67`: Left/Right Shift, Caps Lock, Ctrl, Left/Right Alt, Left/Right Amiga) → fire. Port 1 reads no keys, so player 1 is stick only.
   - Nothing filters opposite keys: up+down or left+right can both be set, which no stick gives.
   - Caps Lock sends its down code when the lock goes on and its up code when it goes off, so a locked Caps Lock holds player 2's fire.
   - Port 0 is the mouse port: a mouse there feeds its counters through the same decode, and its left button is `/FIR0`, player 2's fire.
4. Unless `Paused` (the same branch at `$BD36` skips both): `RunTaskListVbl`, one pass over the VBL task list. Pause freezes every VBL task, the music included.
5. If `InGame` (`$351E(a6)`) is set: VERTB already pending again (overrun) sets `FrameSkip` (`$20920`); otherwise `FrameSkip` toggles every frame when `$188D(a6)` is set, or is cleared. Render tasks skip work when `FrameSkip` is set.

`VblHandler` saves `d0`-`a5` of whatever it interrupted at `VblRegSave` (`$1458(a6)`, `$208E0`..`$20917`), inside tier 1. The port has no such registers to save, so parity needs this range masked.

### Keyboard

The level-2 handler is `KeyboardInt` (`$B8F2`, vector `$68`, installed by `$B8B2`). It reads `CIAA_SDR`, `not.b`, `ror.b #1`, then at `$B908` stores the code sign-extended as a word in `LastKeyCode` (`$76(a6)`) and sets (key down) or clears (bit 7, key up) its bit in `KeyMatrix` (`$5A(a6)`, 16 bytes). `ReadJoysticks` reads `KeyMatrix+9` (cursor keys) and `KeyMatrix+$C` (`$60`..`$67`, the qualifiers, as fire) into `JoyPort0` (bit by bit under the VBL's step 3).

**Key capture point for the input log:** `KeyDecoded` (`$B908`, `move.w d0,$76(a0)`), the low byte of `d0`. By then `KeyboardInt` has done `move.b CIAA_SDR,d0; not.b d0; ror.b #1,d0; ext.w d0`, so the byte is the raw key code with bit 7 = released. The log holds that byte, and the port's `KeyboardInt` starts from it. The capture driver breaks there and reads `d0` from the register dump FS-UAE prints with the hit.

### Capture driver (FS-UAE 3.2.35 debugger)

Source: `.scratch/port-loop-and-harness/issues/08-capture-driver.md`. Code: `tools/capture.c`, `src/capture.c`.

- **Overrun:** the debugger can't read custom registers (`m dff01e` prints `****`), so the driver breaks at `$BD4A`, the instruction after `$BD44`'s `move.w INTREQR,d0`, and takes VERTB from `d0` bit 5. `$BD44` is only reached when `InGame` is set, so outside a game every frame's overrun bit is 0.
- **JoyPort bytes:** `JoyPort1`/`JoyPort0` are words with the high byte 0; the log holds the low bytes. At `VblHandler` entry they still hold what the previous frame's `ReadJoysticks` wrote, so hit k+1 closes frame k, and the last hit only closes the frame before it.
- **Key codes:** frame k's log line carries the codes decoded at `KeyDecoded` between hits k-1 and k; frame 0 has none, since the key breakpoint is set at hit 0. The dump at hit k already has them in `KeyMatrix`, so the port delivers them to `KeyboardInt` before running `VblHandler` for frame k.
- **Tier 2:** `chip_0.bin` is always taken, settled or not, because parity starts from it; the other tier 2 dumps are at settled frames only.
- **`DiskIo` return:** `DiskIo` has several exits and never yields, so the driver reads the return address at `(sp)` on entry and toggles a breakpoint there (`f <addr>` adds, the same command again removes it). At the return `sp` must be the entry `sp` + 4. A return address that already has a permanent breakpoint is refused, since the toggle would remove it. The VBL count is the number of `VblHandler` hits in between.
- **Debugger output:** each hit prints `Breakpoint at <addr>` and the register dump, so no `r` is needed. The prompt is a `>` at the start of a line, and command output follows it on the same line. While a recording plays back, FS-UAE prints `<vsync>/<line> (...)` lines and ends each vsync with `- <checksum>`; they stop at the recording's end. A stop in vsync V makes the log on quit say `amiga vsync counter = V+1`.
- **Frame 0:** the first `$BD08` hit with vector `$6C` = `$BD08` (the cracktro could run code at those addresses first). A recording whose vector already points at `$BD08` at debugger entry is refused.
- `--record` needs an absolute path; with a relative one FS-UAE never reaches the recorded debugger entry.

VBL tasks spawned in `MainInit`: `TaskRender` (`$4A74`, prio `$8001`: restores BOB backgrounds, waits 1), `TaskCopperSwap` (`$4AA8`, prio `$7FFF`: swaps the double-buffered copper lists, writes `COP1LC`, waits 1), `TaskMusic` (`$F45A`, prio 0: the music driver, after a one-shot anti-tamper checksum of code added into `$149E(a6)` = `BankPtrs[0]`; see Audio and Runtime loader), and more from `$4764`, `$48DC`, `$48EA`, `$99D0`, `$C05E`, `$CFC0`, `$B99A`, `$BC24`. Object tasks come through `SpawnTaskVblRetry` (`$B234`, `$C986`, `$C994`, `$CA82`).

**In the main loop, in whatever time is left** (`TaskListMain`): `TaskGameFlow` (`$4412`, the attract → game → level flow; its top loop at `$44B4` ends in a bare `Yield`), plus tasks spawned at `$446E` (`TaskHud`, `$AED0`), `$46BA` (`$52C2`) and `$4BB2` (`$9838`). The last two pace themselves with `WaitTicks`.

`TaskHud` (`$AED0`) never waits: its loop is `bsr Yield` before each of six draws, then `bra` back. In order the draws are `HudDrawLevel` (`$AF04`: level number, or `DEMO`), `HudDrawLives` (`$AFF8`), `HudDrawScores` (`$AF82`: 6-digit score, or ` RECORD`), `HudDrawExtras` (`$B070`: the collected letters of `EXTRA`), `HudDrawPaused` (`$B0F0`: ` PAUSED` while `$188B(a6)`) and `HudDrawCheat` (`$B14C`: ` #` while `$1888(a6)`). The three per-player draws (`HudDrawScore` `$AF8C`, `HudDrawLivesOne` `$B002`, `HudDrawExtra` `$B07A`) run for `Player1` (`$17A0(a6)`), then fall through for `Player2` (`$17F0(a6)`). Every draw brackets itself with `IntsOffNest` (VERTB masked) and blits text through `$C434`/`$C41A`, which is slow. So in game almost every vblank is held back to the end of a draw and is taken on the unmask, and the interrupted PC is that draw's return address. Master1 shows 438 frames at the loop's own `bsr`s (`$AED6`..`$AF02`) and 290 between the player 1 and player 2 halves (`$AF88`, `$AFFE`, `$B076`).

**Does game logic run once per frame?** For VBL-list tasks, yes: one pass per VBL, and a task that calls `WaitFrame` runs exactly once per tick. Main-list tasks run as often as CPU time allows. The 39 bare `Yield` calls mean a polling task can run several times between two VBLs, but anything paced by `WaitTicks` runs at most once per tick. Which list the player and enemy logic lives on still needs tracing (the object tasks via `$51C4` point to the VBL list).

`RandomNext` (`$4A5E`): 32-bit shift/XOR generator in `RandomSeed` (`$229B0`), cleared only at the start of each demo (`$453C`, in `RunDemo`), not at game start; see Demo recorder.

### Hardware busy-waits (complete list for the main image)

No `VPOSR`/`VHPOSR` polling anywhere: nothing waits on the raster.

| Site | Spins on | Context |
|---|---|---|
| `BlitStart` `$C3A4` | `DMACONR` BBUSY | before every blit (about 30 callers in `$BA6A`..`$C24E`) |
| `LoaderBlitWait` `$EEEC` | `DMACONR` BBUSY | trackloader MFM decode |
| `$EBFC` | `INTREQR` DSKBLK (`$1(a4)` bit 1), timeout via `CiaTimerPoll` | trackloader DMA done |
| `$EA44`, `$EB20`, `$F09A` | `CIAA_PRA` bits 2/3/4 (disk change, ready, track 0) | trackloader |
| `CiaDelay` `$F134` / `CiaTimerPoll` `$F148` | `CIAA_CRA` START bit; one-shot timer A, `$02CC` ≈ 1 ms | trackloader step and settle delays |
| `$B94E`/`$B96C` | `CIAA_CRA` (SP output handshake) | keyboard level-2 handler, vector `$68` installed at `$B8C2`/`$B92C`/`$B962` |
| `VblHandler` `$BD44` | `INTREQR` VERTB, read once (not a loop) | overrun check |

Every other "wait" is a scheduler yield: `WaitTicks`, `WaitFrame`, or a `Yield` loop on a flag (for example `$C998` spins on `$34D1(a6)`).

No other vectors are set: there's no audio interrupt (`$70`) and no level 6 (`$78`). The trackloader entry is `DiskRead` `$E914` / `DiskReadRetry` `$E900`; see Runtime loader.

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

Stream: `(input, count)` byte pairs, input = `JoyPort` low byte (bit 0 up, 1 left, 2 down, 3 right, 7 fire; `JoyDirTable`, `$B8A2`), count in ticks with 0 = 256 (recording wraps silently past 256). No seed, header or terminator; `00 00` = idle.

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

## Display

Source: `.scratch/playable-level-1/issues/01-display-model.md`. Code: `src/display.c`, `tools/render.c`.

Found by walking the list `CopperList + 8` in every tier 2 dump of master1, master2, master3 and demo1 (363 frames). Every frame shows one of the two lists (`$1F510`, `$1F91A`), and both always have the same 106 instructions. Instruction n is at list + 8 + 4n:

| n | Instructions | Values |
| --- | --- | --- |
| 0..8 | `BPLCON0`, `BPLCON1`, `BPLCON2`, `BPL1MOD`, `BPL2MOD`, `DIWSTRT`, `DIWSTOP`, `DDFSTRT`, `DDFSTOP` | `$4200`, 0, `$000F`, 2, 2, `$3681`, `$16C1`, `$38`, `$B0`, always |
| 9..16 | `BPL1PT`..`BPL4PT`, low word first | the list's bitplanes (struct +0), 4 planes `$1DC0` apart |
| 17..32 | `COLOR00`..`COLOR15` | the playfield palette |
| 33 | `WAIT` line `$30` | |
| 34..49 | `SPR0POS`/`SPR0CTL` .. `SPR7POS`/`SPR7CTL` | `$36C0`/`$1602`, `$36C0`/`$1682`, then H +`$10` per pair, always |
| 50..65 | `SPR0PT`..`SPR7PT` | `TextBitmap` (`$20D50`) + n × `$380` (`TextPlanesSet` `$BAFE`) |
| 66 | `DMACON` `$8120` | sprite and bitplane DMA on |
| 67..82 | `COLOR16`..`COLOR31` | the HUD palette (`TextInit` `$C474`) |
| 83, 95, 98, 102 | `WAIT` lines `$90`, `$A0`, `$B0`, `$E0` | |
| 84..94, 96..97, 99..101, 103..104 | 11, 2, 3 and 2 slots | `CopperWrite`'s mid-screen palette changes, or `CopperClear`'s `DMACON` `$0000` no-ops |
| 105 | `$FFFF $FFFE` | end |

So the display is fixed: low resolution, 4 planes, no scroll, a 320 × 224 window at (`$81`, `$36`)..(`$1C1`, `$116`). The bitplane fetch is 16 words, so the playfield is the left 256 pixels, rows 32 bytes plus a modulo of 2 (the 34-byte rows of `Screen`). The right 64 pixels are the HUD: hardware sprites in 4 attached pairs (15 colours, `COLOR16`..`COLOR31`), each 16 pixels wide at HSTART `$180`, `$190`, `$1A0`, `$1B0`, lines `$36`..`$115`, so 224 lines of 4 bytes per sprite, `$380`. `BPLCON2` = `$F`: with one playfield, Denise takes sprite priority from PF2P (bits 5..3, FS-UAE's `denise_sprite_colour`), here 1, so only pair 0 is in front of the playfield. The two never overlap, so it doesn't show.

- Sprite data starts at `SPRxPT` itself, with no control words: the list sets `SPRxPT` at line `$30`, after sprite DMA's control-word fetch at the end of vertical blank, and writes `POS`/`CTL` itself. `TextGlyph` (`$C4CA`) puts HUD row 0 at offset 0, which agrees.
- At `VSTOP` (`$116`) sprite DMA would fetch new control words from the HUD's next long, but `$116` is the window's last line and sprites don't show in the border, so nothing more can show.
- No register outside that set is written: no copper jumps, `COP2LC`, `SKIP`s, mid-line `WAIT`s or sprite data writes. The display model stops on any of them, and on a `BPLCON0` asking for hires, HAM, dual playfield, interlace or more than 4 planes, or a nonzero `BPLCON1`.
- A dump's `COP1LC` is `CopperList` + 8: the dump is taken at `VblHandler`'s entry, and `TaskCopperSwap` writes `COP1LC` from `CopperList` (see Runtime loader, `CopperList`).
- Colour widening: FS-UAE's `alloc_colors64k` (`gfxutil.cpp`) takes each 4-bit component n to `n << 4 | n` (n × `$11`), then through its gamma table, which is the identity at default settings. Ticket 02's screenshots check that.
- Screenshots (FS-UAE 3.2.35 source, `libfsemu/src/emu/render.c` `update_texture`): the hotkey is Cmd+S on macOS (`MOD` + S, `src/fs-uae/keyboard.c`). It's a host action, never written to the recording, so a capture replay takes none. `screenshots_output_mask` picks the files: 1 "full", the emulator's buffer as it is, before scaling, shaders or crop, as 24-bit PNG; 2 "crop", the autoscale rectangle; 4 "real", the window. `emu/rodland.fs-uae` sets mask 1 with `low_resolution = 1` (`gfx_lores`) and `line_doubling = 0` (`gfx_linemode none`), so the buffer holds one pixel per lores pixel and line. The buffer is always 752 × 572 (`src/od-fs/video.cpp`), with the picture in its top left. The frame's crop in it (`SHOT_X`, `SHOT_Y` in `tools/render.c`) is (37, 18), measured from the `shots1` title: the window's top left (`$81`, `$36`) is at (37, 28), and the HUD starts at x 293, 256 pixels in. Above and left of the window the buffer is `COLOR00` (black here), and colours are n × `$11` (`$851` is `885511`).

## Audio

Source: `.scratch/runtime-model/research/replayer-and-music-data.md`.

Custom in-house driver. Everything (code, songs, samples) is in the main image; no pack holds audio. Driven only by the VBL: no audio interrupt (`AudioInit` disables them), no CIA timer, no `ADKCON` modulation. The audio filter is forced off: `BSET #1,CIAA_PRA` at `$4F4C` and `$DBCE`, never cleared.

| Part | Address | What it does |
|---|---|---|
| `TaskMusic` | `$F45A` | VBL task, prio 0 (was `TaskChecksum`). One-shot code checksum into `$149E(a6)`, then forever: song change/fade, `Yield`, `MusicTick`. |
| `MusicSetSong` | `$F4E4` | `d0` song → 4 track pointers from `SongTable` (`$F518`, 10 × 16 bytes), `MusicInitVoices` (`$F5B8`). |
| `MusicTick` | `$10E56` | `acc -= MusicTempo`; per underflow one step of all 4 voices, `acc += 12`. Default tempo 12 = 1 step/frame. |
| `PlaySfx` | `$DC38` | `d1` id 0..13 from `SfxTable` (`$DC00`). Off in demo mode. Spawns a VBL coroutine (prio `$7F`, size `$122`) that pokes its channel every frame. |
| `ChannelAlloc` | `$E866` | `d0` prio, `d1` owner, `d2` side (0 L, 1 R, 2 L→R, 3 R→L). Takes the lower-priority channel of the pair if `d0 ≥` its prio. |
| `ChannelStop` | `$E84C` | vol 0, DMA off, clear owner/prio. |

- Song control: write `SongRequest` (`$397C(a6)`); the music task fades `MusicVolume` (`$3980`, 0..100) by 2/frame, then switches. Level music `SongLevel` = `[1,2,4,1][level/10]` (`$49A2`). Key M toggles `MusicOff` (`$3982`), which silences songs 1,2,3,4,8. Pause zeroes `AUDxVOL`.
- Track byte stream per voice: `nn dd` note (`nn` < `$80`, pitch = `nn<<8`, 0 = rest; `dd` steps) or `cc pp` command (`$11424` table): `$80` loop n, `$81` loop end, `$82` end, `$83` vibrato, `$88` vol, `$89` prio, `$8A` owner id, `$8B` side, `$8C`-`$8E` vibrato, `$8F`/`$90` release, `$91` transpose, `$92` tempo, `$93` instrument.
- Instruments (`$115E8`, 4): linked zone lists, `$E` bytes: sample ptr, len, loop len (tail), lowest pitch, pitch offset, next. One sample per octave, samples at `$11708`..`$1E807`. Period = `PeriodTable` (`$11024`, 16 steps/semitone) `<< octave`.
- Sharing: music voices prio `$32`, ids 1..4, voices 0/1 left, 2/3 right; SFX prio `$64`, id `SfxSerial|$8000`. SFX always win. A music voice that loses its channel goes quiet until its next note; an SFX that loses its channel exits.
- RAM: channel records `$3636(a6)` (4 × `$E`), voices `$3672(a6)` (4 × `$C2`), tempo `$366E`/`$3670`, all inside the cleared Vars block.

## Runtime loader

Source: `.scratch/runtime-model/issues/09-runtime-loader.md`, `.scratch/runtime-model/research/runtime-loader.md`.

- `DiskIo` (`$E934`): MFM sector reader/writer for AmigaDOS-format tracks. `d1` = absolute sector (track = `d1/11`, so ADF offset `d1*512`), `d2` = count, `a0` = dest, `a1` = track buffer, `d3` = flags (low byte 1 = write, bit 15 = motor off after). Its first instruction is `moveq #0,d0`, so the drive is always 0. Returns 0 or `$18..$1E`. Blitter MFM decode. Never yields; masks interrupts only around its blitter setup (`IntsOffNest` up and back down).
- `DiskIo`'s RAM side effects (read from `$E934`..`$F134`), for the port's seam:
  - `d2*512` bytes at `a0` (read only).
  - `DiskHeadPos` (`$6A(a6)`, one word per drive): the track the head was last sought to, set at `$F084` after each seek, so after a read it's the last track read, `(d1+d2-1)/11`. A negative value forces a recalibration to track 0 first (`$F094`, which clears it). Bit 0 picks the head side (`$F11E`).
  - The track buffer at `a1`: `$AAAAAAAA 4489` sync words at `+$400` plus raw MFM, and for a write the whole buffer is re-encoded. Parity masks it.
  - Its frame on the caller's stack (`link a3,#-$24`, 13 saved registers): inside the task block, masked.
  - `IntsOffNest` is bumped and restored in `$EDCE` and `$EE1E`.
  - `d2 = 0` (the `DiskMotorOff` call) and `d1+d2 > $6E0` return `$1E` before any seek. Neither touches RAM.
- `DiskRead` (`$E914`) allocates the `$3300` track buffer (`$1562(a6)`) on first use; `DiskReadRetry` (`$E900`) loops until success, forever (no prompt). `DiskMotorOff` (`$E8D8`) stops the motor and frees the track buffer.
- `PackLookup` (`$F2DA`): pack index → `d1` sector, `d2` count, `d0` unpacked size, from `PackTable` (`$F2EE`, 45 × `word sector, word count, long size`). Index n = nth runtime pack (`$25800`..`$83000`); all 45 match the ADF headers (15 sizes are 2 less than the header: rounded to even).
- `Unpack` (`$F170`/`$F17C`): byte-identical to the bootblock unpacker at `$16C`. In place: needs `size+$110`, clears the `$10C` bytes after the data.
- No fixed load addresses: every pack goes into an `AllocMemWait` block. Pointers: banks `BankPtrs` (`$149E(a6)`, 32 longs, ref counts at `$151E(a6)`), map pack `$1570(a6)`, pictures `$34E0`/`$34EC`/`$34F4(a6)`.
- Who loads what: packs 0..27 are sprite banks (`BankLoad` `$B4D6`, read to `+$80`, frame table at `+0`; boot 0/1/17/18/26, attract 2, every level 15/16/19/20/21, level record `+$10/$11` 2..14, extra stages 22..25/27). 28..32 level map packs by level group, 33..36 extra-stage map packs (`MapPackLoad` `$5EF4`). 37..44 full-screen pictures (37 attract title, 38..43 via `PictureLoad` `$D440` table `$D5BE`, 44 via `$D20A`).
- Loads only happen in `TaskGameFlow` between screens; VBL tasks and `TickCount` keep running during them.
- High scores: sector `$6DF` (ADF `$DBE00`), 10 × 16 bytes. `HiScoreLoad` (`$C8E6`) reads it; `HiScoreSave` (`$C872`) **writes** it back.
- `TaskMusic` adds its code sum to `$149E(a6)` = `BankPtrs[0]`, which `BankLoad` overwrites when bank 0 finishes loading.
- `CopylockKeyCheck` (`$4F10`): adds `(SavedVec60 XOR $51C4631C) + 1` to `BankPtrs[0]`, which is 0 for the real key `$AE3B9CE3` (= `NOT $51C4631C`). The key is also stored at `$3A6A`, the long before `Start`.
- `TaskCodeSum` (`$4EE4`): a VBL task (prio 0, spawned by `TaskGameFlow` at `$447C`). It sums `$100`..`$BD04` (`rol.w #1` + `add.w`) one word per `YieldN(3)`, so after about `$5E03` × 3 ≈ 72,000 frames (24 minutes) it adds the 16-bit sum to `CopperList` (`$2053C`, `$10B4(a6)`), then exits through `TaskExit`. On a genuine boot's RAM the sum is 0: master1's `chip_0` gives `$0000`, with the key at `$3A6A` and the 10 Copylock ciphertext bytes at `$3E6C`..`$3E75` inside the range. On the clean `out/main.bin` it is `$3C32`, which would knock the copper list pointer off.
- `CopperList` / `CopperListOther` (`$10B4` / `$10B0(a6)`): the two copper lists at `Vars+$492` (`$1F91A`) and `Vars+$88` (`$1F510`), set at `$BB26`. `TaskCopperSwap` swaps them every tick and writes `CopperList + 8` to `COP1LC`, which is why `$2053C` alternates between `$1F91A` and `$1F510` at every frame boundary. Readers at `$5576`, `$55A4`, `$C0E8` and `$C17C` edit the list through `CopperList`.

## Parity runner

Source: `.scratch/port-loop-and-harness/issues/06-parity-runner.md`. Code: `src/runner.c`, `tools/parity.c`, resume points in `src/sched.c`.

### Resuming tasks from the frame-0 dump

The dump holds every task's state in RAM except its native stack. `TasksResume` (`CoreSeedRam` runs it) walks `TaskListMain`, `TaskListVbl` and `TaskList3` and gives each linked block a fresh coroutine that starts at `Resume(sp)`, where `sp` is the original value saved at `+$E`.

- `Yield` is `move.l sp,$E(a5); movea.l (a5),a5; movea.l $E(a5),sp; rts`, so the long at the saved `sp` is where that task's `rts` would go.
- A task that never ran: `SpawnTask` pushed its entry at `+$10E` and saved that as `sp`, so the long is the entry address.
- A task inside `WaitTicks` (`$515A`: `ext.l d0; add.l TickCount,d0; move.l d0,-(sp); bsr Yield; ...; addq.w #4,sp; rts`): `(sp)` = `$5164`, `4(sp)` = the target tick, `8(sp)` = the return into its caller.

`ResumePoints` in `sched.c` maps such an address to C that "carries on from that return". Each resume function reads its own frame from the old stack, which is still in the block because the port never writes it, finishes its routine, then calls `Resume` one frame up (`WaitTicksResume` ends with `Resume(sp + 8)`). Lookups happen when the task first runs, not at seed time. An address that's not in the table stops the core with `untranslated: resume point at $addr`. Translating a task means adding its entry address plus the return address after each call in it that can yield.

Known limit: a frame-0 dump taken mid-computation (unsettled) has stale `+$E` for the interrupted task, which then resumes from its last yield. Parity reports the difference that follows.

### Loads and the original's CPU time

The port does no CPU time: `Unpack`, the bank setup after a load (`FrameInit`'s masks, `MirrorPlane`) and `TaskHud`'s text are instant. In master1 those keep the main list busy for many frames: the first load is entered in frame 3 where the port gets there in frame 2, and frames `$EF`..`$104` are all spent in `Unpack` and `MirrorPlane` after the fifth load. So `DiskIo` stands in for that time too (`input_load_vbls`): entered early, it first runs VBLs up to the logged entry frame, then the logged `vbls`, then `busy`, the VBLs from the return to the next settled frame (capture derives it from the settled flags, `capture_busy`). The loading task's work then happens at once, just before the settled frame the reference compares.

Checked with `tools/oracle.c` (`mise run oracle`), a Musashi run of the original from `chip_0` under the port's frame model (VBL only between steps or inside `DiskIo`, up to 64 main passes): it reached `chip_105` with no unmasked difference once both rules were in.

**Sync points between loads** (ADR 0009, port-routines ticket 07). Without them the oracle drifts from master1 wherever the original spends frames of CPU time outside a load: the title's text takes frames `$1C7`..`$1CA` (so `ColorCycle`'s counter `$34F8(a6)`, cleared at `$D302`, is 3 frames out from `$1CC` on), a fade is mid-way at `$241`, a queued blit hasn't run at `$28A`, and the level setup sets `InGame` at `$46A` instead of `$46E`. Settledness can't place that time: running the VBLs of unsettled frames before a step's passes breaks frames 0..3, where the main list's work itself waits on VBLs (`BlitQueueWait`). So capture logs the frame the main list reached each of six addresses in (`S` lines), and the port (`SyncPoint`) and the oracle wait there. What each one stands in for, in master1:

| Point | Where | Time it stands for |
|---|---|---|
| `$BA5A` | `PictureBlit`, `bra BlitQueueAdd` | the four plane blits, which spin on `BBUSY` (master1's PC at `$288` is in the helper at `$BA5E`), and `then()`, the title text (`$1CA`) |
| `$BBE4` | `ScreenClear` and `ScreenFill`, after their first `BlitQueueWait`, before the blit | whatever the main list did before the clear, so the full-screen blit is queued in the frame the original queued it: `PictureShow`'s page set-up (master3's `$27A`, which reached `$D4FC` at the very end of `$279`) and `PaletteSet` before `GameOverScreen`'s fill (`$140F`). It replaced `$D4FC` (`PictureShow`, `bsr ScreenClear`) and `$4684` (`PictureScreen`, `bsr FadeOut`), which it makes redundant: master1, master2 and demo1 pass without them (widen-parity ticket 04) |
| `$52E2` | `TaskImageSum`, `add.l d0,4(a5)`, after its loop | the frame the tamper check ends in: it sums 25,435 words, one a main-list pass, over thousands of frames (master3: `$DE0`..`$19AA`). The main list doesn't wait there (`SYNC_BACKGROUND`): `input_sync_vbls` skips its lines, capture's `busy` ignores them, the port's task sums at once and yields until the logged frame, and the oracle runs a word a pass until then and the rest at once |
| `$4E18` | `LoadingScreen`, spawning `TaskLoading` | "Loading" printed (`$2AD`); the figure's animation phase depends on it |
| `$48BA` | `LevelSetup`, `bsr LevelCellPairs` | `MapDraw` (`$453`..`$455`) and the floors, flowers and ladders, before the spawns. It replaced `$48F4` (`LevelPlay`, `bsr FadeOut`), which let the port spawn the enemies frames early (master2's `$4E3`), and which levels that slide in never pass |
| `$BC68` | `FadeIn`, `bsr WaitFrame` | `PaletteRefresh`, once a step: one of level 1's steps takes 2 frames (`$462`..`$464`) |

Candidates that turned out not to be needed: `$D302` (`$BA5A` already lands the title's clear in `$1CA`), `$4896` and the `BankMirror` calls, `$4904`, and the `$D54A`/`$D55A` page points. With these the oracle matches master1's tier 1 at every settled frame through `$46E`, and its dumps up to `$28A`. At `$452` and `$458` what's left is MFM in the two freed track buffers (`$3FF88`, live `$1F5`..`$214`, and `$550D0`, `$2AE`..`$44A`): a block allocated over one leaves bytes unwritten, so the original's MFM shows through where the port has zeros. The residue mask (ADR 0010) covers them, and the oracle compares clean through `$46E`.

Capture breakpoints: FS-UAE 3.2.35 has 20 slots (`BREAKPOINT_TOTAL`, `debug.h`), and their count doesn't break the replay. What does is a host input event: in playback `fs_uae_record_input_event` (`src/fs-uae/recording.c`) truncates the recording and records from there (`WARNING: Truncating recording` in `fs-uae.log.txt`). The failed ten-point captures of master1 (and demo1's first capture) were that; with ten sync points master1 reproduced its fixture byte for byte (playable-level-1 ticket 10). Capture stops on FS-UAE's `record input event` line.

**Oracle as reference.** `mise run oracle <log> <refdir> <last> - <out dir>` writes the oracle's own run as a reference dir: every step boundary settled, `vars.bin` every frame, chip dumps at `<refdir>`'s dump frames. Parity against it checks the translations alone, with the CPU time taken out; master1's ticket 02 frames compared clean that way up to `$46A` before the sync points. The oracle steps under ADR 0012's rule, with `TaskHud` synced to `<refdir>`'s trace, and its own trace holds `TaskHud`'s site as the pc, so parity against it syncs the same way.

### Masks and checks the runner adds

- Track buffer: masked from the first `DiskRead` through it (`DiskReadHook`), or from a compare that finds `DiskTrackBuf` (`$1562(a6)`) set, until `AllocHook` sees `AllocMem` hand out a block that overlaps it. `DiskMotorOff` (`$E8D8`) frees it and clears the pointer, leaving its MFM behind. At that allocation `residue_take` records the port's bytes in the buffer, and each stays masked while the port still holds it: the new owner leaves some unwritten (ADR 0010). The oracle applies the same rule.
- `VblRegSave` (`$208E0`..`$20917`): always masked, in `parity_mask`.
- Slow RAM: `slow_first.bin` and `slow_last.bin` in the reference dir must be equal when present; otherwise it's a harness error (exit 2).
- Lowest supervisor `sp`: `$22A90` (`$3608(a6)`), measured in master1 (ticket 09). `SUPER_SP_LOW` in `parity.c` masks `$22A90`..`$22AB9` with no margin; if a later run goes deeper, parity names stack bytes below `$22A90`, and that's the signal to lower it.
- Text routines' scratch (ADR 0008): `TextState` (`$18BC`..`$18C7(a6)`) and `TextBuf` (`$350E`..`$3519(a6)`) say which HUD draw ran last, which is CPU time in the original. Always masked.
- Freed task blocks: a task that ends through `TaskExit` leaves the original's stack bytes in its freed block, which the port never wrote. Parity keeps them masked while the port holds what it had when the task ended (ADR 0011). Master1's first case is a sound effect task freed before `$4D4`.
- Boot-path check (`parity --boot <refdir>`): `CoreBoot` from cleared RAM, with TaskHud synced to the reference's frame-0 site (ADR 0012), compared under the parity mask plus the boot residue (ADR 0013): below `$100` but `$60` and `$68`..`$6F`, the heap's free block bodies, and both copper lists' bitplanes. `$3E6C`..`$3E75` is not residue: the crack's stub writes it, and the port does too.

## Game structure

Source: `.scratch/untranslated-stops/issues/01-stop-site-survey.md`. Level numbers are `LevelIndex` (0-based).

- **40 levels**, 0..39. `PlayGame` (`$45A2`) runs, per level: `LevelPlay` (`$481E`), `ExtraCheck` (`$49BC`), `LevelPictures` (`$464A`), then `LevelAfter` (`$46A2`: spawns `TaskImageSum`, and the boss stage when `LevelIndex + 1` is a multiple of 10). It stops when no player is left or `LevelIndex` reaches `$28`.
- **Level records**: `LevelRecords` (`$267A`), 40 × `$74`, then `BossRecords` (`$389A`), 4 more. Enemy entries at `+$12` are (column, row, kind, path); the path byte picks the bonus the enemy leaves when smashed to death (`EnemyDie` `$870A`), from `BonusPaths` (`$266C`): 0 `TaskBonusBeam` `$9DF0`, 1 `$9E9C`, 2 `TaskBonusBlast` `$9D72`, 3 `$A31E`, 4 `$A0B6`, 5 `$A20E`, 6 `$9F94`. While `HurryPaused` (`$1885(a6)`, every flower picked) it's the EXTRA letter (`$A4AC`) instead.
- **Enemy kinds by first level**: 2 (L0), 3 and 4 (L2), 5 (L6), 6 and 7 (L10), 8 (L14), 9 and `$A` (L15), `$B` and `$E` (L20), `$C` and `$D` (L25). Kind 2 attacks only from L2 on, and only with fewer than 6 enemies (`$90A4`). Kind 2 is on L0, L1, L9, L30, L32, L33, L35, L38 and L39, none on L2..L8, so L9 first. Lifts on L4, 6, 10, 12, 19, 30, 37; bobbers on L27, 30, 31; cell pairs (record `+8`/`+$C`) on L17, 19, 22, 30.
- **Map packs**: `$1C` for L0..1, `$1D` L2..9, `$1E` L10..19, `$1F` L20..29, `$20` L30..39 (`LevelMapPack` `$5F82`); boss stages `$21 + LevelIndex/10` (`ExtraStageMapPack` `$5F72`, which is the boss stages' pack).
- **Songs**: level song `[1, 2, 4, 1][LevelIndex/10]` (`LevelSong` `$49A2`), 7 for pictures, 8 for a boss stage, 9 for EXTRA.
- **Story pictures**: 1 at the game's start (`$45D0`), 2 after L1, 3 after L13, 4 after L39 (`LevelPictures`), 5 after the game is won (`$4626`).
- **Boss stages** (`BossStage`, `$46D2`, the "every tenth level" flow): after L9, L19, L29 and L39 (after picture 4). `BossRecordSet` (`$5D06`) picks record `BossRecords + LevelIndex/10 × $74`. The stage sets `InGame` and `BossStageOn` (`$351F(a6)`, `$229A7`; `ObjectDraw` then clips at `$D0`), spawns only `TaskLevelEnd`, plays song 8 and waits for `LevelOver` or no player. On `LevelOver` it shows `BossClear` (`$4B3E`: "BOSS CLEAR", "BONUS 10000 POINTS", +10000 to each player in, `$122` ticks).

| Stage | After | Enemies | Banks | Task |
|---|---|---|---|---|
| 0 | L9 | six of kind `$16` | `$16` | `TaskBoss16` `$7B3A` |
| 1 | L19 | one `$17` | `$17` | `TaskBoss17` `$76CC` |
| 2 | L29 | one `$18` | `$18` | `TaskBoss18` `$70AC` |
| 3 | L39 | one `$19` | `$19`, `$1B` | `TaskBoss19` `$6106` |

`TaskEnemy` (`$82BE`) branches to these four on kinds `$16`..`$19`. `ObjectVanish` (`$5CB8`) and `ObjectReappear` (`$5CD8`) set `OBJ_FLAGS` bits 5 and 6 for a frame each; only `TaskBoss16`, `TaskBoss17` and `TaskBoss19` call them.

- **`TaskBoss17`** (`$76CC`): after `$96` ticks it rises from y `$118` at x `$E0`, a pixel a frame. Later rises come at another of x `$20`/`$60`/`$A0`/`$E0` (`Boss17Move`, `$7852`), `$60`..`$90` high by a count at `$1898(a6)` (4..0). It faces the middle; at `$60`/`$A0` it's in the middle one time in 8 (`$1891(a6)`), with a part each side. Risen, it spawns its part(s) (`TaskBossPart`, `$792A`, beside it at ±`$30`, or ±`$29` in the middle, from its x and y at `$1894(a6)`) and a spout (`TaskBossSpout`, `$7A28`, `$57` above, a minion every 16 ticks while fewer than 8 are out). It stays still for `$32` frames, then each frame sinks one time in `$80` (`$90` frames down, its part and spout end past `$E0`). A rod tip on a part (`BossPartCheck`, `$7B12`, `$20`×`$10`) flashes and plays `$C`, with no points; `$14` hits beat it (`$1893(a6)`), and it shakes and sinks for `$12C` frames. Kind `$17` minions fall from the spout with a random dx, hop from `$C8` and walk with anim `$8032`.
- **Cell pairs** (`LevelCellPairs`, `$5D6C`): each of the record's longs at `+8`/`+$C` is two (column, row) words, the low one first. Each end goes into `CellPairs` (`$1580(a6)`) as x, y = (column + 1, row + 1) × 16, the middle of a 2×2 block of tiles `$15`..`$18` drawn at it. Up at one end (not at a ladder, `$A902`) warps the player to the other.

- **The ending**: `Boss19Beaten` (`$633C`) sets `GameWon` (`$3520(a6)`, `$229A8`). `TaskPlayer` stops respawning once it's set (`$B2A8`), so the level loop ends, and `$4626` shows picture 5 before `GameOverScreen` and the high-score entry. `GameOverScreen` skips "Please Try Again" only at `LevelIndex` `$28`, which the loop reaches only if level 39's boss stage ends with a player still in; which way the real ending goes is for the run that plays it to show.
- **Dead code**: `ObjectLinkChild` (`$52EC`) is the only writer of `OBJ_PARENT`/`OBJ_CHILDREN`, and its only callers `ObjectSpawnLinked`/`ObjectAllocLinked` (`$53BE`/`$53C4`) have no caller: no `bsr`/`bra`/`jsr`/`lea` or absolute long in the image points at them. Sound effects 9 (`$E71E`) and `$C` (`$E648`) are in `SfxTable` but nothing plays them. Every track command the 10 songs use is one the port translates.

## Kills between players

Source: `.scratch/two-player/issues/03-rod-kill-research.md`.

A player dies only through its record's `P_DYING` (`+7`): `PlayerControl` (`$A8D4`) then runs `PlayerDie` (`$A946`). Every `st ($7,a4)` in the image (16 writes, behind 15 calls) follows a `bsr PlayerTouching` (`$8EF0`: the first player, `Player1` first, with `P_HIT` set and within dx, dy). The callers are enemies in states 0, 1, 2, 5, 7 and 8 (`EnemyTouch`, `$8EBC`), kind 3's throw, kind `$A`'s shot, kind `$D`'s boomerang and the reaches (`$95B2`, `$960A`, `$96AA`, `$9772`, `$97EE`), the boss stages (`$6492`, `$67D0`, `$6C44`, `$6F8E`, `$7076`, `$76C6`, `$7EB4`, `$822A`) and the bobber (`$9D44`). All of them are below `$9D48`; the player code starts at `$A67C`.

- **A rod tip on a player: no such path.** `TaskRodTip` (`$9B82`) is only drawn. The rod's reach is `P_HOLD` (`+$20`), and only `PlayerHolding` (`$8D90`) reads it, called from enemy, boss and bonus tasks. Nothing compares a player's `P_X`/`P_Y` with the other player's `P_HOLD`.
- **A carried, swung, dropped or knocked enemy: no such path.** While caught (state 4, `EnemyCaught` `$8670`), dropped (3, `$85BC`) or knocked (`$A`, `$8616`) an enemy makes no touch check (`EnemyTouch` has a state-4 branch, `$8ECC`, but nothing calls it in state 4). The swing (`P_FLAG2`) is read only by `PlayerSwinging` (`$8DD2`), whose one caller, `EnemyHitSwung` (`$8C72`), knocks other enemies away. Players can't throw.
- **A smashed enemy: the one kill.** A smash (`PlayerSmash`, `$AB54`) puts the enemy in state 5 (`EnemySmashed`, `$8738`) when it still has hits left after this one (`E_HITS` starts at 3, so smashes 1 and 2), lands on screen (x 2..`$FE`) and lands over a floor or ladder (`FloorLadderNear(0, $14)`). For the next 7 frames `EnemySmashed` calls `EnemyTouch` first, which sets `P_DYING` on any player within 13 pixels across and 11 up or down, whoever smashed it. In state 5 `EnemyTouch` returns before taking the player as its own (`$15C`) and going to state 6, so the enemy goes back to being caught by its smasher. The third smash goes to `EnemyDie` (`$870A`) instead and can't kill.
- **Where it lands:** the last entry of `SmashSwingLeft` (`$ABF8`, the smasher facing left) or `SmashSwingRight` (`$AC08`, facing right) is (±`$2A`, 0): 42 pixels behind the smasher, on its row. The smasher can't be hit. It's 42 pixels away, and any direction ends the hold (`PlayerRod`'s loop), at a pixel a frame.
- **Boss stages: no kill.** A rod tip knocks a minion up (`MinionCaught` `$8230`, state 9, no touch check) and hits a boss part, but neither can be caught, so neither is smashed.
- **Translated:** `PlayerRod`, `PlayerSmash`, `EnemyCaught`, `EnemySmashed`, `EnemyTouch` and `PlayerTouching` are all in `player.c` and `enemy.c`, with no `Untranslated` stop on the smash's path.
- **To set it off:** both players on one floor, no longer blinking in. A faces away from B and catches an enemy in front, with B 29 to 55 pixels behind A on the same row. A smashes a fresh enemy once (or twice). B dies on the next frame, or walks into the landed enemy within its 7 frames.
- **Seen in master17** (two-player ticket 05): player 1's smash kills player 2 at `$D75` (`LevelIndex` 1, 54 px behind) and player 2's kills player 1 at `$14B5` (`LevelIndex` 2, 34 px behind), each 2 frames after the smash.

## Joining and the two name entries

Source: `.scratch/two-player/issues/05-master-2p.md` (master17).

- **Joining:** each `TaskPlayer` (`$B23E`) joins on its own fire whenever `JoinBlocked` (`$3524(a6)`) is clear, and starts with 3 lives. `GameFlowMain` clears it before each attract; `PlayGame` sets it after the first level's `LevelPictures`. So either player joins on the menu or at any time during the game's first level, and after that no one can. The last player out ends the game.
- **Rejoining:** a player out of lives on the first level gets back in on fire, with 3 new lives (its `TaskPlayerWait` loops back to waiting). From the second level on, a player who's out stays out: in master17 player 2 went out at `$3B7C` on `LevelIndex` 6 and pressed fire 17 times while player 1 played on, with no effect.
- **The two name entries:** `GameOver` (`$C93A`) enters both bests (player 1 first; `HiScoreSort` puts an entry above any it ties, so on a tie player 2 is above), ranks both, and if either ranks shows the table and spawns `TaskNameEntry1` and `TaskNameEntry2` together (`EntryRunning` = 2). Each reads its own stick (`P_JOY`) and edits its own line (row `P_RANK` × 2 + 8); they run side by side, each closing on its own end character or 8 characters, and the table is saved (`HiScoreSave`) when the second closes. A player that didn't rank gets a task too, which closes at once. In master17 both ranked (player 2's 42000 at rank 7, player 1's 31400 at rank 9), both names were being edited at once from `$416E`, player 2's closed at `$41EB` and player 1's at `$4317`, with the save's `DiskIo` (sector `$6DF`) logged at `$4316`.
