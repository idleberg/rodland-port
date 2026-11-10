# Parity covers master1's attract and menu frames

Status: done
Blocked by: 07, 08

Spec: [Port routines until parity covers master1](../spec.md).

## What to build

Run the loop until every settled frame before `$46E` (where `InGame` is first set) compares clean. This is the `TaskGameFlow` path through the title and attract screens: picture loads (`PictureLoad` `$D440`), the later `L` loads in the log up to frame `$449`, and whatever master1's key presses reach.

## Acceptance

- [x] Parity's first difference or stop is at or after frame `$46E`. Reached with 07's sync points and 08's residue mask.
- [x] Every translated routine has a Musashi differential test, and `mise run test` passes.
- [x] `## Comments` lists each routine in order, with the parity stop after it.

## Comments

- From ticket 01: parity stops at frame `$106` with "untranslated: HiScoreInit at $C7B8". `GameFlowLoad` and `GameFlowHiScoreResume` in `src/flow.c` both stop there. `tools/oracle.c` runs the original under the port's frame model, and `tools/dis68k.c` disassembles with symbols (`mise run oracle`, `mise run dis`). Run the oracle first to check that a correct translation can reach parity before translating.
- The oracle can't reach `$46E` either. With its track-buffer mask fixed (the runner's rule, plus each read's `a1`), it matches master1 through `$1F4` and then drifts wherever the original spends frames of CPU time between loads (`$1D5`, `$241`, `$28A`, `$452`, `$458`; `InGame` at `$46A`, not `$46E`). That's a frame-model question, now ticket 07. So the routines were checked against the oracle's own run instead: `oracle ... <last> - <out dir>` writes it as a reference dir, and parity against it compares the translations with the CPU time taken out. Stops below are against that reference (`oracle master1.log work/ref/master1 470`).
- Harness first: the oracle's reference-dir output, its track-buffer mask, and `DiskReadHook`, so the runner masks a track buffer allocated and freed within one step (the `$1F4` load and the `$213` motor-off).
- `HiScoreInit` ($C7B8), `HiScoreNew`, `HiScoreLoad`, `AllocMemClear`; the attract loop (`Attract` $44CA) with `BankUnref`, `BankFree`, `FrameFree`, `DiskMotorOff`, `TitlePictureLoad`/`Free`, `AttractTitle` ($D2DC), `TitleText`, `PictureBlit`, `TextToLists`, `TextToScreen`, `CopperWrite`, `CopperClear`, `PictureLoad` ($D440), `PictureShow` ($D4BC) with its image and text pages, `PictureFree`, `HiScoreShow` and `RunDemo` (both skipped once a player is in); `PlayGame` ($45A2), `PictureScreen` ($467E), `FadeOut`; `LevelPlay` ($481E) up to `InGame`: `LoadingScreen`, `LevelRecordSet`, `LevelMapPack`, `MapPack*`, `MapPackLoad`, `MapDraw`, `TileCopy`, `LevelFloors`, `LevelFlowers`, `LevelLadders`, `LadderDraw`, `TileDraw`, `TileBlit`, `EnemiesSpawn`, `QueueClearBoth`, `LevelSong`; objects: `ObjectSpawn`, `ObjectAlloc`, `ObjectStep`, `ObjectAnimStep`, `ObjectDraw`, `SpriteDraw` ($C292), `ObjectExit`, `TaskLoading` ($4E4E), `TaskEnemy` ($82BE, up to `InGame`), `TaskLevelEnd` ($9AC8), `TaskHurry` ($9A82): parity now stops at frame $1C7, `untranslated: music command at $115D6`.
- The title song: notes (`VoiceNoteOn`), `ChannelAlloc`, `ChannelStop`, `VoiceUpdate`'s period and volume, commands `$80` loop, `$8F`/`$90` release, `$91` transpose, `$92` tempo, `$93` instrument. The `INTREQ` ack in `ChannelAlloc` is a no-op seam, like `IntsOff`'s `INTENA`: parity now stops at frame $1F2, `untranslated: TaskPlayer join at $B260`.
- `TaskPlayer`'s join, `PlayerGame` ($B266), `PlayerLife` up to `InGame`: parity now stops at frame $46A, `untranslated: routine at $BF24` (`TaskRender` in game), coverage 184/1137 frames compared. Against `work/ref/master1` it stops at `$1CC` (ticket 07).
- Tests (`tests/test_routines.c`): `HiScoreInit`, `HiScoreNew`, `TaskLoading` from master1's `$458` (animation loop, sprite draws, exit), `BankFreeUnused` freeing bank 2, the title song's notes, `TaskPlayer`'s join, `Attract` from `$105`, and `GameFlowMain` ($44AE) from frame 0 to `InGame` (story picture with fire held across pages, level 0's setup). The flow tests run both schedulers (`RunTaskListVbl`/`Main` on Musashi and in the port) with `TaskRender` and `TaskCopperSwap`. Each was checked by breaking the translation on purpose. Branches that don't run before `InGame` stop as untranslated, including `SpriteDraw`'s top clip and extra-word paths.
- With 07 (sync points) and 08 (residue mask), no new translation was needed. Against `work/ref/master1`, parity now stops at frame $46E, `untranslated: routine at $BF24` (`TaskRender` in game), coverage 107/1706 frames compared. The port's "didn't settle in 64 passes" lines are `TaskHud`'s endless redraw loop (ADR 0008), not a difference.
