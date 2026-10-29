# RE notes

Addresses are absolute. `a6` is always `Vars` (`$1F488`) in game code, so `$1408(a6)` = `TickCount` (`$20890`).

## Frame loop, tasks and waits

Source: `.scratch/runtime-model/issues/01-frame-loop-and-waits.md`.

### Boot path

- `$100: bra.w Start` (`$3A6E`): `HardwareInit` (all DMA/interrupts off, then DMA on, `INTENA $C000`), clear `Vars`, then falls into `Copylock`.
- `Copylock` (`$3A92`): Rob Northen trace-vector decryptor (`VEC_TRACE` + trace bit). `$3B06`..`$43B9` is ciphertext; Ghidra can't follow it statically. Plain code resumes at `MainInit` (`$43BA`), which resets `sp` to `$3632(a6)`.
- `MainInit`: allocator, task lists, display/input/sound init, `InstallVblHandler`, spawns the first tasks, then `MainLoop` (`$440C`): `bsr RunTaskListMain; bra MainLoop`, forever.
- `InstallVblHandler` (`$BD98`) also copies vector `$60` to `SavedVec60` (`$20922`). `$60` is where Copylock leaves its key, so this is probably the protection key.
- **`$C0` is not written by the main image or the bootblock.** The bootblock's last stub (copied to `$7FF00`) copies the image to `$100` and `jmp $C0`; something earlier (the cracktro, a self-decrypting hunk file) must put code there. Not resolvable statically. The reference dump step in PLAN.md Phase 1 will show it.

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

Interrupt nesting: code that touches the lists does `INTENA $0024` (VBL + SOFT off), `addq #1,IntsOffNest`, and re-enables (`INTENA $8020`) when the counter returns to 0.

### What runs where

**Inside the VBL interrupt, once per frame** (`VblHandler`, `$BD08`, installed at `$6C`):

1. Ack VERTB, mask VBL+SOFT, lower IPL to 0 (CIA/keyboard can nest), save regs at `$1458(a6)`.
2. `VblKeyCommands` (`$BDBE`): handles the key in `LastKeyCode`: `$19` P toggles `Paused` (`$20D13`), plus `$46`/`$37`/`$45`. In demo mode (`$351A(a6)`), fire ends the demo.
3. Unless `Paused`: `VblTick` (`$BD8E`) = `ReadJoysticks` (`$B828`), then `TickCount++`. Input is sampled once per frame: port 1 joystick + fire into `JoyPort1` (`$1F4FA`), port 0 joystick + fire + keyboard direction bits into `JoyPort0` (`$1F4FC`). **Pause freezes the tick, so every `WaitTicks` freezes too.**
4. `RunTaskListVbl`: one pass over the VBL task list.
5. If `$351E(a6)` (in-game) is set: VERTB already pending again (overrun) sets `FrameSkip` (`$20920`); otherwise `FrameSkip` toggles every frame when `$188D(a6)` is set, or is cleared. Render tasks skip work when `FrameSkip` is set.

VBL tasks spawned in `MainInit`: `TaskRender` (`$4A74`, prio `$8001`: restores BOB backgrounds, waits 1), `TaskCopperSwap` (`$4AA8`, prio `$7FFF`: swaps the double-buffered copper lists, writes `COP1LC`, waits 1), `TaskChecksum` (`$F45A`, prio 0: sums words of code into `$149E(a6)`, an anti-tamper check), and more from `$4764`, `$48DC`, `$48EA`, `$99D0`, `$C05E`, `$CFC0`, `$B99A`, `$BC24`. Object tasks come through `SpawnTaskVblRetry` (`$B234`, `$C986`, `$C994`, `$CA82`).

**In the main loop, in whatever time is left** (`TaskListMain`): `TaskGameFlow` (`$4412`, the attract → game → level flow; its top loop at `$44B4` ends in a bare `Yield`), plus tasks spawned at `$446E` (`$AED0`), `$46BA` (`$52C2`) and `$4BB2` (`$9838`). These pace themselves with `WaitTicks`.

**Does game logic run once per frame?** For VBL-list tasks, yes: one pass per VBL, and a task that calls `WaitFrame` runs exactly once per tick. Main-list tasks run as often as CPU time allows. The 39 bare `Yield` calls mean a polling task can run several times between two VBLs, but anything paced by `WaitTicks` runs at most once per tick. Which list the player and enemy logic lives on still needs tracing (the object tasks via `$51C4` point to the VBL list).

`RandomNext` (`$4A5E`): 32-bit shift/XOR generator in `RandomSeed` (`$229B0`), cleared at the start of each game (`$453C`).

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

No other vectors are set: there's no audio interrupt (`$70`) and no level 6 (`$78`). The trackloader entry is `$E914`/`$E900` (called from `$5F22` and `$B500`); see the runtime loader ticket.
