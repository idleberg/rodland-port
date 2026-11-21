# Rodland (Amiga) → native C/SDL3 port: plan

## Context
The goal is a native macOS/Windows build of Rodland, reimplemented in C from the reversed 68000 code, using data read from the user's own ADF (kept in the gitignored `rom/`). Vocabulary is in [GLOSSARY.md](GLOSSARY.md) and the hard-to-reverse decisions are in [docs/adr/](docs/adr/):

| ADR | Decision |
|---|---|
| 0001 | Parity with the original first. Changes beyond it only afterwards, behind a flag. |
| 0002 | No game bytes in the repo. They live in the gitignored `rom/`, `out/` and `work/`. |
| 0003 | Game state lives in a flat 512 KB emulated RAM array at the original addresses. |
| 0004 | Drawing goes through a minimal display hardware model: bitplanes, the blitter modes used, sprites, copper palette changes. |
| 0005 | Per-routine differential tests on Musashi (test harness only). FS-UAE replay is the end-to-end check. |

Other decisions, which are easy to reverse:
- **Stack:** C99, CMake, SDL3. SDL3 and Musashi come in through FetchContent, pinned to exact tags (Musashi has none, so a commit hash), when they're first needed. mise provides cmake, ninja and the Java/Ghidra env. There's no Python.
- **Scope:** the full Amiga game: attract mode, 1–2 players, all levels, endings, high-score table. Nothing more until parity. Keyboard and gamepad map onto the joystick bits.
- **Supported releases:** a disk is accepted when its unpacked main image matches a known hash. Four releases match today: CSL, Storm v1.3, Goonies and Carlos Ace. All four unpack to the same game data, so any release that does is accepted. Parity fixtures are pinned to the CSL image.
- **Finding the ADF:** the port looks for it in this order: command-line argument, then the remembered path in the SDL prefs dir, then the SDL3 open-file dialog. There's no extracted cache.
- **Names:** `re/symbols.txt` (address, name, kind) is the single source of truth. It round-trips with Ghidra, and `src/ram.h` will be generated from it once the port needs it.
- **Platforms:** development happens on macOS. Windows/MSVC builds come from GitHub Actions, starting at the first playable milestone.

## Disk facts (established in Phase 1)
- **No AmigaDOS filesystem.** The bootblock is a custom trackloader.
- **Boot sequence (CSL image):** it loads the CSL cracktro from `$D6800` to `$50000` and calls it. Then it reads `$16245` bytes from disk `$2C00`, unpacks them with the routine at bootblock `$16C`, copies the result to `$100` and runs `jmp $C0`.
- **The pack format is not RNC ProPack.** Each pack has a 12-byte header (`RNC\1`, unpacked size, packed size, all big-endian) and no CRCs. It is a backward LZ stream:
  - read from the end of the data, with a sentinel-bit byte buffer
  - literal runs and matches each coded with small fixed tables
  - match lengths of 2..1033
  - three classes of match offset, plus a special case for length-2 matches

  `src/disk.c` is a 1:1 translation of the bootblock routine. Because there's no checksum, a successful unpack has to consume the stream exactly to its start and fill the output exactly.
- **46 packs** sit at sector-aligned offsets `$2C00`–`$83000`:
  - the **main image** at `$2C00`: 90,681 bytes packed, 152,164 unpacked, starting with `bra.w $3A6E` at `$100`
  - 45 **runtime packs**, loaded later by the game's own loader
- **The `$C0` entry is not inside the main image** (that starts at `$100`). Something installs code at `$C0` before the jump, most likely the cracktro. The reference dump at `$C0` will show what's there. Treat the cracktro as out of scope unless it patches game code.

## Duration estimates
These are focused working days for one developer who reads 68000 assembly, working with Claude. Calendar time runs about 2–3× longer part-time.

| Phase | Estimate | Main uncertainty |
|---|---|---|
| 0: Tooling | done | |
| 1: Unpack | done, except the reference dump check | Where the runtime packs land in memory |
| 2: Disassemble | 4–8 weeks | Code/data ratio of the 152 KB main image; self-modifying code; copper/blitter tangle |
| 3: Asset converters | 1–2 weeks | Custom sprite/tile formats; palettes and copper splits |
| 4: Native port | 6–12 weeks | Audio replayer; pixel-exact blitter effects |
| Verification harness | 1–2 weeks | Deterministic input recording |
| **Total** | **≈ 3–6 months full-time** | |

Phases 2 and 4 overlap: port each subsystem once it's understood. The first milestone is a playable level 1 with no audio mixer: the Paula model (ADR 0007) records register writes from the start, so the music and SFX code is ported with the scheduler and nothing is stubbed. Re-estimate once Ghidra shows how much of `main.bin` is code.

## Phase 0: Tooling (done)
- `mise.toml` provides cmake 4.3.6, ninja 1.13.1, `JAVA_HOME` (JDK 25), `GHIDRA_HOME` (12.2), `FSUAE` and `ADF`. Tasks:
  - `build`, `test`, `extract`
  - `emu`: FS-UAE with `emu/rodland.fs-uae` (A500, KS 1.3, console debugger)
  - `ghidra`
  - `import`: headless import of `out/main.bin` at `$100` into `work/`, applying `re/symbols.txt`
  - `symbols-export`: names back to `re/symbols.txt`
  - `verify-reference`
- `re/symbols.txt` is seeded with the custom-chip registers, the CIA registers, the exception vectors and `MainImageStart` at `$100`.
- `ghidra_scripts/SymbolsImport.java` adds the LOWMEM, CIAA, CIAB and CUSTOM blocks and applies the names. `SymbolsExport.java` writes user names back. ghidra_amiga_ldr isn't used, because it's dead for Ghidra 12.
- Verified: `mise run import` succeeds, and an import followed by an export leaves `re/symbols.txt` unchanged.
- Checked by hand: `mise run emu` boots to the title screen, and left Cmd+D opens the debugger (F11+D goes to the Amiga as keystrokes).

## Phase 1: Unpack (done)
- `src/disk.{h,c}` is the unpacker and disk scanner library, shared by the extractor and the port.
- `tools/rodland-extract.c` (`mise run extract`) writes `out/main.bin` plus `out/<offset>.bin` for each runtime pack.
- `tests/test_disk.c` covers rejection of malformed input, and checks all 46 packs on the fixture ADF (skipped when it's absent).
- Verified on 2026-10-31: `out/main.bin` matches a chip dump taken at the `$C0` breakpoint (`mise run verify-reference`). At `$C0`, the bootblock stub writes `jsr $CC.w` into `$43AA` and then does `jmp $100`. `$CC` starts with `move.l a0,$FC`.
- ~~Later, take an in-game reference dump to find the runtime packs' load addresses.~~ Not needed: runtime packs go into heap blocks, not fixed addresses (see `re/notes.md` § Runtime loader).

## Phase 2: Disassemble in Ghidra
- Seed entry points:
  - `$100`
  - the vectors at `$64–$7C`, especially the level-3 interrupt at `$6C`, which is usually the per-frame tick
- Map and name the subsystems in this order:
  1. frame loop and VBL handler
  2. input: `JOY1DAT`, fire on `CIAA_PRA`, keyboard via `CIAA_SDR`
  3. display: copper lists, bitplane pointers, palette
  4. BOBs and sprites
  5. level data
  6. game logic: player, rod/rainbow, enemy AI, scoring, RNG
  7. audio
- Names go into Ghidra and are exported to `re/symbols.txt`. Notes go in `re/notes.md`.

## Phase 3: Asset converters
These decode graphics and maps from the unpacked packs at runtime, inside the port, against the user's ADF. Nothing converted is committed.

## Phase 4: Native port (`src/`, C99 + SDL3)
- A fixed 50 Hz PAL tick.
- Routines are translated one at a time into C functions with the original names, working on the flat RAM array (ADR 0003).
- Drawing goes through the display hardware model (ADR 0004), with planar-to-chunky conversion at present time.
- `src/ram.h` is generated from `re/symbols.txt`.

## Verification
- **Extractor:** the unpack must be exact (see Disk facts), and `main.bin` must match the reference dump at `$C0` (`mise run verify-reference`).
- **Routines:** Musashi differential tests (ADR 0005).
- **Parity:** replay an input log recorded on the original into the port. Compare all of chip RAM minus the parity mask: `Vars` every settled frame, full chip every 50 frames and after each load. See [Parity comparison granularity](.scratch/runtime-model/issues/13-parity-comparison-granularity.md).
- **Visual:** diff screenshots of the same frame.
- **Spec:** the frame-stepping game core, the FS-UAE capture driver, the `parity` runner and the Musashi harness are specified in [Port loop and verification harness](.scratch/port-loop-and-harness/spec.md).

## Left for `/wayfinder` after Phase 1
These are tracked on the map in [.scratch/runtime-model/map.md](.scratch/runtime-model/map.md):
- ~~the audio replayer, and whether libxmp fits~~ decided: a 1:1 port of the in-house driver onto a minimal Paula model, see ADR 0007 and [Audio approach](.scratch/runtime-model/issues/08-audio-approach.md)
- ~~turning wait loops and the VBL busy-wait into per-frame steps~~ decided: the task scheduler is ported as native coroutines, see ADR 0006 and [Wait loops to frame steps](.scratch/runtime-model/issues/02-wait-loops-to-frame-steps.md)
- ~~which reference emulator to use for deterministic input logs (FS-UAE, WinUAE or vAmiga)~~ decided: FS-UAE 3.2.35 `record`, with a hex-text input log and a separate reference trace; see [Reference emulator and log](.scratch/runtime-model/issues/05-reference-emulator-and-log.md)
- ~~how trackloader calls map to pack reads~~ decided: only `DiskIo` is replaced, by a plain ADF sector copy; load duration is a logged input; see [Loader to pack reads](.scratch/runtime-model/issues/10-loader-to-pack-reads.md)
