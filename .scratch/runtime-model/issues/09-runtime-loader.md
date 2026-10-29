Type: task
Status: resolved
Blocked by: 

## Question

How does the game load runtime packs: which routine reads the disk, what its arguments are (track, offset, pack index or table), where each pack is unpacked to in RAM, and which game states trigger which loads? Build the table from loader call to pack and destination address, and check it against the 45 runtime packs. Record it in re/notes.md.

## Answer

Static analysis only; details and the full pack → state table in [research/runtime-loader.md](../research/runtime-loader.md), notes in `re/notes.md` § Runtime loader.

- **Disk routine:** `DiskIo` (`$E934`, behind `DiskRead` `$E914` / `DiskReadRetry` `$E900`) reads plain sectors from AmigaDOS-format MFM tracks: `d1` = absolute sector, `d2` = count, `a0` = destination. ADF offset = `d1*512`. Retries forever, never yields, never masks interrupts.
- **Pack index:** `PackLookup` (`$F2DA`) maps index → sector, count, size from `PackTable` (`$F2EE`, 45 × 8 bytes). All 45 entries match the 45 runtime packs, no gaps (15 sizes are 2 less than the header's, harmless).
- **Unpacker:** `Unpack` (`$F170`) is byte-identical to the bootblock's, so `disk_unpack` covers it. Unpacks in place, needs `size + $110`.
- **Destination:** no fixed addresses; every pack goes into a heap block (`AllocMemWait`), as does the `$3300` track buffer.
- **Which state loads what:** packs 0–27 sprite banks (boot, attract, per level, extra stage), 28–36 level map packs, 37–44 full-screen pictures. All loads run in `TaskGameFlow` between screens.
- **Writes:** `HiScoreSave` writes the high-score table to sector `$6DF` (ADF `$DBE00`).
- **Load timing:** VBL tasks and `TickCount` keep running during a load, so the frame count drifts from the reference unless the port replays the same number of VBLs per load.
- **Copy protection:** `TaskMusic`'s checksum is added into `$149E(a6)` = `BankPtrs[0]`, overwritten when bank 0 loads; timing-dependent.
