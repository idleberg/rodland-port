Type: grilling
Status: open
Blocked by: 09

## Question

In the port, how do the original's loader calls map to reads from the ADF's packs? Options include replacing the trackloader routine with a function that unpacks a pack into the flat RAM, or emulating the disk at sector level. Decide what happens to load timing and disk-swap or error paths, and how the port checks the loaded data.

## Context

- [Runtime loader](09-runtime-loader.md) is resolved. Natural seam: `DiskIo` is a pure sector read (`d1*512`, `d2*512`), and `Unpack` matches `disk_unpack`. RAM parity needs the exact allocation sizes (`size+$110`, `+$80` for banks, the `$3300` track buffer allocated on first read and freed by `DiskMotorOff`).
- Also decide: what happens to `HiScoreSave` (writes sector `$6DF`): write the ADF, a side file, or nothing.
- Load timing (graduated from the map's fog): the loading task blocks, but VBL tasks and `TickCount` keep running for as many frames as the load takes. Decide whether the port replays a per-load VBL count measured from the reference, or parity aligns on game events. Still open: whether anything that affects play runs on the VBL list during a load.
