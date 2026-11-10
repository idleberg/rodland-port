# Parity compares master1's first settled frame

Status: done
Blocked by: 

Spec: [Port routines until parity covers master1](../spec.md).

## What to build

Run the loop from the spec, starting at `TaskRender` (`$4A74`), the first resume point parity can't find. It continues until the port steps from frame 0 to frame `$105` and parity compares that frame without a difference.

This milestone covers the VBL tasks that run every frame (`TaskRender`, `TaskCopperSwap`, `TaskMusic`, the others spawned in `MainInit`, see `re/notes.md`), `TaskGameFlow`'s opening steps, and the loader path behind the first load at frame 3 (`PackLookup`, `Unpack`, `BankLoad` or `MapPackLoad`, whichever the run reaches; `DiskIo` is already a seam).

`TaskMusic` writes Paula registers, so its test also compares the ordered Paula write log (spec story in [port-loop-and-harness](../../port-loop-and-harness/spec.md), Musashi harness).

## Acceptance

- [x] Parity's first difference or stop is after frame `$105`, and its coverage line shows at least 1 frame compared.
- [x] Every translated routine has a Musashi differential test, and `mise run test` passes.
- [x] `## Comments` lists each routine in the order it was translated, with the parity stop after it.

## Comments

Not one parity run per routine: parity can't get past frame 0 until the timing below is fixed, so the routines came from `tools/oracle.c`, a Musashi run of the original from `chip_0` under the port's frame model (`re/notes.md`, Loads and the original's CPU time), which lists every instruction frames 0..`$105` execute. Branches that run never execute there stop as untranslated. They were translated in this order, then parity was run once:

- Harness first. The original is CPU-bound around loads, so `DiskIo` now waits for the logged entry frame and runs a new `busy` count from the `L` line (capture writes it; `tests/fixtures/master1.log` backfilled from `trace.txt`). The text routines' scratch is masked (ADR 0008, which answers ticket 03's mask question early). Added a blitter model (`src/blit.c`, ADR 0004), shared by the core and the Musashi harness.
- `TaskRender` ($4A74) with `ColorCycle`, `ColorRotate`, `BlitQueueRun`, `BlitStart`
- `TaskCopperSwap` ($4AA8) with `TaskListSort`
- `ScreenClear` ($BBD6) with `BlitQueueAdd`, `BlitQueuePut`, `BlitQueueWait`
- `PaletteSet` ($BA94), `PaletteWriteList`, `ColorTint`, `ColorScale`, `ColorScaleBy`, `ColorScaleNibble`, `PaletteRefresh`, `FadeIn` ($BC66)
- `TextPrint` ($C434), `TextChar`, `TextGlyph`, `TextNumber`, `NumberFormat`, `NumberDigit`
- `PrintString` ($C748), `PrintChar`, `BigGlyph`, `ToUpper`
- `TaskHud` ($AED0) and its six draws
- `TaskMusic` ($F45A), `MusicSetSong`, `MusicInitVoices`, `VoiceInit`, `MusicTick`, `MusicStep`, `VoiceSequence`, `VoiceUpdate`, `MusicCmdEnd` (song 0 only: notes and the other commands stop)
- `DiskRead`, `DiskReadRetry`, `PackLookup`, `Unpack`, `BankRef`, `BankFreeUnused`, `BankLoadPending`, `BankLoad`, `FrameInit`, `BankFrame`, `BankMirror`, `FrameMirror`, `MirrorPlane`
- `TaskGameFlow` from master1's frame 0 (resume `$BD00` → `$4C6C` → `$4484`), `TaskCodeSum` ($4EE4) with `YieldN`, `TaskPlayer` ($B23E) up to the join, `PlayerReadInput` (live port only)
- parity: `frame 106: untranslated: HiScoreInit at $C7B8`, coverage 2/1706 frames compared (0 and `$105`), longest unsettled gap 261.

For the next tickets: `mise run oracle tests/fixtures/master1.log work/ref/master1 <frame> pcs.txt`, then `mise run dis out/main.bin 100 <start> <end> pcs.txt` marks what runs.

Tests: `tests/test_routines.c` (Musashi, from `chip_0`), each checked by breaking the translation on purpose. The loader test needs the ADF. Follow-up for in-game parity: a task's freed block keeps the original's stack bytes, unmasked (`re/notes.md`).
