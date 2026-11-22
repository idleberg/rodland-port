# Sync points for the original's CPU time

Between loads the port, which does no CPU time, reaches each step of `TaskGameFlow` early: drawing, palette scaling and the blitter time the main list spins on take frames in the original and none in the port. Capture logs the frame the main list reached a few fixed addresses in (`S` lines), and the port and the oracle wait there, as `DiskIo` waits for a load's logged entry frame. A sync point is an address the main list passes once per call, not a routine entry: the fades and `BlitQueueWait` branch back to their own entry each step, and the wait often has to come before a routine's first instruction. The set (`SyncPoints`, `reflog.c`) is the smallest that closes the drift in every captured run, and a load's `busy` is 0 when a sync point comes first. We rejected a CPU cost model (a lot of work, and approximate) and masking the racy state (it hides real palette and queue bugs). Other recordings may need more points. FS-UAE has 20 breakpoint slots; the replay failures once put down to their count were host input (`re/notes.md`).

A point can stand for CPU time spent off the main list's path (widen-parity ticket 04). `TaskImageSum` sums 25,435 image words, one a main-list pass, in the background for thousands of frames, and the frame it ends in is the original's pass count. Its point (`$52E2`, `SYNC_BACKGROUND`) is logged like the others, but the main list doesn't wait there: the in-order cursor skips its lines and capture's `busy` ignores them, and the task itself yields until its logged frame comes. The breakpoint budget held it by retiring `$4684`, which `$BBE4` made redundant.

With every slot taken (master7), a gap can also close from the trace, which logs where each VBL caught the main list at no breakpoint cost. The port waits a frame for each VBL that caught the original short of a known address. The first is `LevelSlideIn`'s spawn (`$C05E`): `trace_slide_in_late` checks for `PaletteSet` and the slide-in's own code. A point's address is the instruction after the work it waits for: the `bsr` to `SpawnTaskVbl` at `$48DC` logged a frame early, because the VBL came during the spawn's allocation, so the point is the return, `$48E0`, and the port waits before the spawn.

More gaps close from the trace and tier 1 the same way (untranslated-stops ticket 10, master13):
- **`Unpack`.** The port's `Unpack` waits while the VBL caught the original in it (`trace_unpack_late`). A big pack took `$3C` frames, and a fire test after it saw fire let go.
- **A spawn's tail.** At `$48E0` the spawn goes before the point's last VBL when that VBL caught `SpawnTask` past its `IntsOn` (`trace_spawn_linked`). The new task had run in that VBL.
- **A load's `busy`.** It ends at the first VBL that found the main list cycling (`trace_cycling`). Capture counts `busy` up to a settled frame, so it can include frames the original already spent in `WaitFrame`.
- **Keys.** A key interrupt pending at a VBL comes in at `$BD24` and is handled by that VBL, while capture logs it with the next frame. When the reference's `LastKeyCode` at that frame isn't the frame's last logged key, the port takes those keys in the VBL before (`trace_keys_early`).

The oracle doesn't apply these four rules.

The same keyboard timing leaves a byte race that no rule can place, so parity masks it. `KeyboardInt` points `VEC_L2_PORTS_CIAA` (`$68`) at `$B95A` until a CIA timer interrupt about 125µs later ends the key's handshake. A key that came in just before a VBL leaves `$B95A` in that frame's dump (master13's `$1966`). Only the CPU reads the vector, and the port's keyboard isn't an interrupt, so parity masks `$68..$6B` at every compare.

Two more close the same way (untranslated-stops ticket 11, master14):
- **`BossClear`'s print.** Like `LoadingScreen`'s, it waits after its `ScreenClear` until the reference holds the colours and `FadeDark` it sets next (`$4BDA`, `$100`), for up to `$40` frames (`trace_colours_late`, which `LoadingScreen` now shares with `$CEC2`, 0). At master14's `$2197` the VBL found the original in `Yield`, short of the print, with the blits still draining.
- **The boss stage's `QueueClearBoth`.** `BossSetupWait(1)` also waits when the VBL caught the original at the `bsr QueueClearBoth` after `PaletteSet` (`$4770`) with the queue still empty. At master14's `$30D0`, the port queued the clear and the first fade step a frame early.

Unlike the four rules above, the oracle applies both.
