Type: grilling
Status: resolved
Blocked by: 09

## Question

In the port, how do the original's loader calls map to reads from the ADF's packs? Options include replacing the trackloader routine with a function that unpacks a pack into the flat RAM, or emulating the disk at sector level. Decide what happens to load timing and disk-swap or error paths, and how the port checks the loaded data.

## Context

- [Runtime loader](09-runtime-loader.md) is resolved. Natural seam: `DiskIo` is a pure sector read (`d1*512`, `d2*512`), and `Unpack` matches `disk_unpack`. RAM parity needs the exact allocation sizes (`size+$110`, `+$80` for banks, the `$3300` track buffer allocated on first read and freed by `DiskMotorOff`).
- Also decide: what happens to `HiScoreSave` (writes sector `$6DF`): write the ADF, a side file, or nothing.
- Load timing (graduated from the map's fog): the loading task blocks, but VBL tasks and `TickCount` keep running for as many frames as the load takes. Decide whether the port replays a per-load VBL count measured from the reference, or parity aligns on game events. Still open: whether anything that affects play runs on the VBL list during a load.

## Answer

- **Seam:** only `DiskIo` (`$E934`) is replaced. The port's version copies `d2*512` bytes from ADF offset `d1*512` to `a0`, returns `d0 = 0`, and repeats every RAM write the original makes (such as the per-drive head-position cache at `$6A(a6)`; listing them is part of the spec). The MFM, DMA, CIA and blitter work is dropped. Everything above it is translated 1:1, so allocation sizes and heap history match without special handling: `DiskRead` (track buffer), `DiskReadRetry`, `DiskMotorOff`, `PackLookup`, `Unpack` (= `disk_unpack`) and the five load wrappers.
- **Track buffer contents:** not reproduced. The raw MFM depends on rotational position. Parity masks the most recent track buffer's area until it's reused; how is part of the parity-granularity fog.
- **Load duration under parity:** a logged input, like the overrun bit. For each `DiskIo` call, the log records how many VBLs it took on the reference. The port's `DiskIo` runs that many frame steps (VBL handler only, main list blocked) before returning. How FS-UAE captures the count belongs to [Reference emulator and log](05-reference-emulator-and-log.md).
- **Load duration without a log:**
  - The port uses a nominal duration: about 10 frames per track read, plus 1 per track stepped, never less than 1 frame.
  - Never 0, because `TaskMusic`'s one-shot checksum has to land before bank 0's pointer does, and music has to keep running during loading screens.
  - Faster loads would be an enhancement behind a flag (ADR 0001).
- **Errors and disk swaps:** none at runtime.
  - At startup the port unpacks all 45 runtime packs with `disk_unpack` and rejects the disk on any failure. A pack fails if it isn't consumed exactly, or if its size isn't the `PackTable` size or 2 bytes more.
  - After that, a runtime read can't fail, so any failure is fatal and `DiskReadRetry` never loops.
- **Writes:**
  - A `DiskIo` write (`d3` low byte = 1) is a no-op that returns success, and the user's ADF is never written.
  - `HiScoreLoad` still reads sector `$6DF` from the ADF, so a parity run uses the same ADF image as the reference.
  - Saving high scores is a later side file behind a flag (ADR 0001).
- **Glossary:** added **Load**.
