# Runtime loader

Ticket: [09 Runtime loader](../issues/09-runtime-loader.md). Method: Ghidra 12.2 headless disassembly of `out/main.bin` (copy of the project, forced disassembly of the ranges below), byte-level xref scan of `main.bin` for every `bsr`/`jsr` to the loader entries, and a check of the in-image pack table against the ADF headers and `out/*.bin`.

## Answer

### The disk routine and its arguments (confirmed)

The loader is a plain sector reader for standard AmigaDOS-format MFM tracks (sync `$4489`, 11 sectors per track). It knows nothing about packs.

| Entry | What it does |
|---|---|
| `DiskIo` `$E934` | Core. `d0` = drive (bits 0-1) + side mode (bit 2, always 0), `d1` = **absolute sector number** (0..1759; checked `d1+d2 ≤ $6E0`), `d2` = sector count, `d3` = flags, `a0` = destination, `a1` = track buffer. Track = `d1 / 11` (cylinder×2+head, as in an ADF), sector = remainder. Returns `d0` = 0 or an error code `$18..$1E`. |
| `DiskRead` `$E914` | Allocates the `$3300`-byte track buffer on first use (`AllocMemWait`, kept in `$1562(a6)`), then falls into `DiskIo`. |
| `DiskReadRetry` `$E900` | Calls `DiskRead` until `d0` = 0. **Retries forever**: no error screen, no disk-swap prompt. |
| `DiskMotorOff` `$E8D8` | `DiskIo` with `d2` = 0, `d3` = `$8000`: motor off, then frees the track buffer. Called after a batch of loads. |
| `$E8D2` | Clears `$1562(a6)` (called from `MainInit` `$43CE`). |

`d3` flags: low byte 1 = **write** (`$EB0A`: `DSKLEN` with write bit, precompensation for cylinder ≥ 40); bit 15 = deselect drive and turn the motor off after the transfer. Error codes: `$1D` disk removed (`CIAA_PRA` bit 2 `/CHNG`), `$1C` write-protected (bit 3), `$1E` track 0 not found / out of range, `$18` no sync, `$1B` header mismatch, `$1A` sector missing. Head position per drive is cached at `$6A(a6)+drive*2` (negative = recalibrate). Data is DMA'd into the track buffer and MFM-decoded with the blitter (`LoaderBlitWait` `$EEEC`) straight to `a0`.

So the argument is a **sector number + count**, i.e. ADF byte offset `d1*512`, length `d2*512`. Not a track/sector pair, not a pack index.

### The pack table (confirmed)

`PackLookup` `$F2DA`: `d0` = pack index → `d1` = start sector, `d2` = sector count, `d0` = unpacked size, read from `PackTable` `$F2EE` (45 entries × 8 bytes: `word sector, word count, long size`; the table ends at `$F456`, where the `TaskChecksum` range words start).

All 45 entries checked against the ADF: entry *n*'s `sector*512` is exactly the *n*th runtime pack offset (`$25800` … `$83000`), its count is exactly `ceil((packed+12)/512)` from the pack header, and its size equals the header's unpacked size, except in 15 entries (2-9, 11-17, 20, 22, 24) where the table value is 2 less than the header value (header rounded up to even; harmless, see allocation below). **Every one of the 45 runtime packs has a table entry and every entry is a pack. No gaps.**

Disk regions no table entry or loader call touches: `$4C800..$57800`, `$69C00..$70800`, `$85400..$D6800`. Only the high-score sector is read outside the table (see below).

### The unpacker (confirmed)

`main.bin` has its own copy: `Unpack` `$F170` (saves `a5`/`a6`) → `$F17C`. The 350 bytes `$F17C..$F2D9` are **byte-identical to the bootblock unpacker at `$16C`**, so `src/disk.c`'s `disk_unpack` is also the runtime unpacker. It unpacks in place: input is the loaded pack at `a0` (header included); output is written backwards ending `$10C` bytes higher, then copied down to `a0` (`$F2C0`) and the `$10C` bytes after the data are cleared. Every caller allocates `size + $110` for this.

### Where packs land (confirmed)

**No fixed addresses.** Every load allocates from the heap (`MemInit`: `$25364..$80000`) with `AllocMemWait` (`$4F8C`) and keeps the pointer in a variable. The address depends on allocator history, which includes the `$3300` track buffer that `DiskRead` allocates and `DiskMotorOff` frees. If an allocation fails, `AllocMemWait` turns `COLOR00` red, frees all banks (`$B43E`), reloads the requested ones (`BankLoadPending`) and tries again, so it can trigger loads itself.

### Call sites (all loader calls in `main.bin`)

| Loader call | Wrapper | Pack index from | Allocation and where the pointer goes |
|---|---|---|---|
| `$B500` | `BankLoad` `$B4D6` (from `BankLoadPending` `$B494`) | bank number 0..31 = pack index | `size+$80+$110`; read to `+$80`, unpacked there, then a 32-long frame-pointer header is built at `+0` (`$B560` also allocates a mask plane per frame). Pointer in `BankPtrs[n]` `$149E(a6)`. |
| `$5F22` | `MapPackLoad` `$5EF4` (from `MapPackLoadPending` `$5FCE`) | `$156E(a6)`, set by `MapPackRequest` `$5FB2` | `size+$110`; pointer in `$1570(a6)`; parsed: `$157C` = `+$C`, `$1574` = `+$2C` (maps, `$E0` bytes each, count in word `+0`), `$1578` = after the maps. Only loads when wanted ≠ loaded (`$156C`); `$5FBE` frees the stale one. |
| `$D498` | `PictureLoad` `$D440`, freed by `$D4AC` | table `$D5BE` (16-byte rows), row `d0` word 0 | `size+$110` in `$34E0(a6)` |
| `$D2C0` | `$D29E`, freed by `$D2D0` | constant 37 | `$34EC(a6)` |
| `$D22C` | `$D20A`, freed by `$D27A` | constant 44 | `$34F4(a6)` |
| `$C8B4`, `$C8DE`, `$C906` | `HiScoreSave` `$C872` / `HiScoreLoad` `$C8E6` | none: sector `$6DF` (1759, last sector, ADF `$DBE00`), 1 sector | 512-byte temp buffer; table is 10 × 16 bytes (8-char name, score long, word), copied to/from the list at `$34C8(a6)`. **`HiScoreSave` writes to the disk.** |

Banks are reference-counted: `BankRef` `$B426` (`$151E(a6)+n*2` += 1), `BankUnref` `$B432`, `BankFreeUnused` `$B464` frees loaded banks with count 0, `BankLoadPending` loads banks with count > 0 and no pointer. So a "load" only reads the disk for packs that aren't already resident.

### Pack → state table

Levels below are `$352C(a6)`, 0-based, 40 levels (`$45F8`). "Inferred" = the state name is a reading of the flow, not traced to the screen.

| Pack(s) | Kind | Loaded when (caller) |
|---|---|---|
| 0, 1, 17, 18, 26 | bank | boot, `TaskGameFlow` `$4484..$44A6`; never released |
| 2 | bank | attract loop `$44D0` (released `$4528`); also level banks |
| 3..14 | bank | per level: bytes `+$10`/`+$11` of the level record (`$267A + level*$74`, via `$5D20`/`$47EA`). Values used: 2..14 |
| 15, 16, 19, 20, 21 | bank | every normal level, `$4840..$485A`, loaded by `$4866` |
| 22, 23, 24, 25, 27 | bank | extra stage after levels 9, 19, 29, 39 (`$46A2`, when `(level+1) % 10 = 0`, not in demo): record `+$10`/`+$11` of `$389A + (level/10)*$74` = 22/22, 23/23, 24/24, 25/27 (inferred: extra/boss stage) |
| 28..32 | map pack | normal level, `$5F82`: level 0-1 → 28, 2-9 → 29, 10-19 → 30, 20-29 → 31, 30-39 → 32 (base level in `$156A`) |
| 33..36 | map pack | extra stage, `$5F72`: 33 + level/10 |
| 37 | picture | attract loop entry `$44DE` (inferred: title screen), freed `$452E` when a game starts |
| 38 | picture | `PictureLoad(0)` `$4502`, each attract cycle |
| 39 | picture | `PictureLoad(1)` `$45D0`, game start (not demo) |
| 40, 41, 42 | picture | `PictureLoad(2/3/4)` from `$464A` when level+1 = 2, 14, 40 (not demo; inferred: story screens) |
| 43 | picture | `PictureLoad(5)` `$4628`, after a game when `$3520(a6)` is set (inferred: game completed) |
| 44 | picture | `$CF34` → `$D20A` (from `$49D6` when a player's `+$A` byte = `$1F`; also refs bank 16; shown 150 ticks with `WaitTicksAbortable`). State not identified (game over or continue, inferred). |

All 45 packs accounted for. The demo game (`$4536`) runs the same level path, so it loads level banks and map packs like a real game.

### When loads run (confirmed)

All loads run inside `TaskGameFlow` (main task list), between screens: before `st $351E(a6)` (in-game) and after `sf`. The flow calls `$BC44`/`$BBD6` before them (not traced; probably fade/screen off). The loader **never yields and never touches `INTENA`**: the calling main-list task blocks, while VBL interrupts keep running `VblHandler`, so `TickCount` advances and every VBL-list task (render, copper swap, `TaskChecksum`, …) keeps running for as many frames as the load takes. Other main-list tasks are frozen during the load.

## Notes section

```markdown
## Runtime loader

Source: `.scratch/runtime-model/issues/09-runtime-loader.md`, `.scratch/runtime-model/research/runtime-loader.md`.

- `DiskIo` (`$E934`): MFM sector reader/writer for AmigaDOS-format tracks. `d1` = absolute sector (track = `d1/11`, so ADF offset `d1*512`), `d2` = count, `a0` = dest, `a1` = track buffer, `d0` = drive, `d3` = flags (low byte 1 = write, bit 15 = motor off after). Returns 0 or `$18..$1E`. Blitter MFM decode. Never yields, never masks interrupts.
- `DiskRead` (`$E914`) allocates the `$3300` track buffer (`$1562(a6)`) on first use; `DiskReadRetry` (`$E900`) loops until success, forever (no prompt). `DiskMotorOff` (`$E8D8`) stops the motor and frees the track buffer.
- `PackLookup` (`$F2DA`): pack index → `d1` sector, `d2` count, `d0` unpacked size, from `PackTable` (`$F2EE`, 45 × `word sector, word count, long size`). Index n = nth runtime pack (`$25800`..`$83000`); all 45 match the ADF headers (15 sizes are 2 less than the header: rounded to even).
- `Unpack` (`$F170`/`$F17C`): byte-identical to the bootblock unpacker at `$16C`. In place: needs `size+$110`, clears the `$10C` bytes after the data.
- No fixed load addresses: every pack goes into an `AllocMemWait` block. Pointers: banks `BankPtrs` (`$149E(a6)`, 32 longs, ref counts at `$151E(a6)`), map pack `$1570(a6)`, pictures `$34E0`/`$34EC`/`$34F4(a6)`.
- Who loads what: packs 0..27 are sprite banks (`BankLoad` `$B4D6`, read to `+$80`, frame table at `+0`; boot 0/1/17/18/26, attract 2, every level 15/16/19/20/21, level record `+$10/$11` 2..14, extra stages 22..25/27). 28..32 level map packs by level group, 33..36 extra-stage map packs (`MapPackLoad` `$5EF4`). 37..44 full-screen pictures (37 attract title, 38..43 via `PictureLoad` `$D440` table `$D5BE`, 44 via `$D20A`).
- Loads only happen in `TaskGameFlow` between screens; VBL tasks and `TickCount` keep running during them.
- High scores: sector `$6DF` (ADF `$DBE00`), 10 × 16 bytes. `HiScoreLoad` (`$C8E6`) reads it; `HiScoreSave` (`$C872`) **writes** it back.
- `TaskChecksum` adds its code sum to `$149E(a6)` = `BankPtrs[0]`, which `BankLoad` overwrites when bank 0 finishes loading.
```

## Symbols

```
00005EF4 MapPackLoad code
00005F72 ExtraStageMapPack code
00005F82 LevelMapPack code
00005FB2 MapPackRequest code
00005FBE MapPackFreeStale code
00005FCE MapPackLoadPending code
00005FE0 MapPackFree code
0000B426 BankRef code
0000B432 BankUnref code
0000B43E BankFreeAll code
0000B464 BankFreeUnused code
0000B494 BankLoadPending code
0000B4D6 BankLoad code
0000B7B2 BankFree code
0000C872 HiScoreSave code
0000C8E6 HiScoreLoad code
0000D440 PictureLoad code
0000D4AC PictureFree code
0000E8D8 DiskMotorOff code
0000E900 DiskReadRetry code
0000E914 DiskRead code
0000E934 DiskIo code
0000F170 Unpack code
0000F2DA PackLookup code
0000F2EE PackTable data
00020926 BankPtrs data
000209A6 BankRefs data
000209EA DiskTrackBuf data
000209F4 MapPackLoaded data
000209F6 MapPackWanted data
000209F8 MapPackPtr data
00022950 HiScoreList data
```

## Consequences

**Ticket 10 (loader calls → pack reads).**
- The natural seam is `DiskIo`/`DiskRead`: "copy `d2*512` bytes from ADF offset `d1*512` to `a0`". It's a pure sector read, so the port can serve it straight from the ADF with no pack knowledge, and `Unpack` can call the existing `disk_unpack` (same algorithm). A sector-level MFM emulation buys nothing. A higher seam (replacing `BankLoad`/`MapPackLoad`/`PictureLoad` with "unpack pack n") is also simple because everything goes through `PackLookup`, but there are five wrapper shapes to keep.
- For RAM parity the port must keep the allocations exactly: `size+$110` (`+$80` for banks), the `$3300` track buffer allocated on first read and freed by `DiskMotorOff`, and the `$10C` cleared tail. Otherwise every pack pointer and everything allocated after it differs from the reference.
- Error and disk-swap paths: the original has none visible to the player (infinite retry). The port can treat any ADF read failure as fatal at startup instead.
- Writes: the game writes the high-score sector. Ticket 10 has to decide whether the port writes the user's ADF, a side file, or nothing. For parity runs, nothing.
- Checking loaded data: there is no checksum in the format; `disk_unpack`'s exact-consumption check plus `PackTable` sizes (allow the +2 rounding) is the available check.

**Fog "Load timing".** Game logic in the loading task does not depend on load duration: loads happen between screens and the task blocks until done. But the VBL side does: `TickCount` and every VBL-list task advance once per frame during a load, so frame N in the port ≠ frame N in the reference after the first load unless the port replays the same number of VBLs per load. The port must either model load time (frames per load, measured from the reference) or align parity by game events instead of raw frame count. Whether anything that affects play (RNG, music position, object state) runs on the VBL list during a load is still open.

**Fog "Copy-protection state".** `TaskChecksum` adds its checksum of `$100..$BD05` to `$149E(a6)`, which is `BankPtrs[0]`, not a dedicated sum variable (notes.md calls it "a sum into `$149E(a6)`"). It is spawned just before boot banks load, so its first VBL run normally lands during bank 0's load, and `BankLoad` then overwrites the slot with the real pointer. With a nonzero sum and different timing, bank 0 would be skipped or freed as a bogus pointer. That makes this anti-tamper hook load-timing-dependent. The static image sums to `$3C32`, but the range includes the Copylock ciphertext, so the runtime value needs the reference dump. Separately, `$D27A` subtracts a word sum of `$100..$C7B5` from `$156A(a6)` (level map base) after the pack-44 screen; `$156A` is rewritten before the next level's use, so it looks harmless, but it is another tamper hook in RAM.

**New open questions.**
- What runs on the VBL list during loads (RNG calls, music), and how many frames each load takes on the reference. Measure with the emulator.
- Runtime value of the `TaskChecksum` sum (zero on an intact image?) and whether it ever lands after bank 0's pointer is set.
- What the pack-44 screen and the `$3520` flag (pack 43) are; whether the `$46A2` stage is the boss/extra stage. Naming only, doesn't change the load model.
- The Copylock ciphertext `$3B06..$43B9` can't be scanned statically; a loader call hidden there is unlikely (it runs before `MainInit`) but not ruled out.
- What, if anything, is in the unreferenced disk regions `$4C800..$57800` and `$69C00..$70800`.
