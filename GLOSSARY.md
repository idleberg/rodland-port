# Rodland port

Reverse engineering the Amiga release of Rodland (Sales Curve, 1991) and rebuilding it as a native program, using data read from the user's own disk image.

## Language

### The disk

**Bootblock**:
The first 1 KB of the disk: the custom trackloader that reads, unpacks and starts the game.
_Avoid_: boot sector, loader

**Cracktro**:
A crack intro stored at disk offset `$D6800`. Not part of the game and out of scope.
_Avoid_: intro, trainer

**Pack**:
One compressed unit stored on the disk, starting with an `RNC\1` header. Despite the header it isn't Rob Northen's ProPack format.
_Avoid_: blob, file, chunk

**Main image**:
The pack holding the game's code and data, unpacked to `$100`. The first of the disk's 46 packs.
_Avoid_: main blob, executable

**Runtime pack**:
Any pack other than the main image, loaded by the game itself while running.
_Avoid_: runtime blob, level file

**Supported release**:
A disk whose unpacked main image matches a known hash. Every Rodland ADF unpacks to the same data; the ADFs differ only in how they are cracked or packaged.
_Avoid_: version, compatible disk

### Verification

**Master run**:
A recorded play of the original game in an emulator, replayed to capture an input log and its reference dumps. Each one is named `masterN`.
_Avoid_: recording, session, playthrough

**Session log**:
An input log of live play on the port, kept by `rodland` and saved on quitting or a stop. Its `FSUAE` line says it came from the port. It replays through the core but has no reference dumps, so it isn't a master run.
_Avoid_: recording, replay

**Reference dump**:
A RAM snapshot from the original game running in an emulator, used as ground truth.
_Avoid_: RAM dump, snapshot

**Parity**:
The port's game state matches the reference for the same input log, frame for frame.
_Avoid_: accuracy, correctness

**Parity mask**:
RAM ranges left out of a parity compare because the port can't match them: task stacks, the supervisor stack, the stale track buffer and the text routines' scratch.
_Avoid_: ignore list, exclusions

### Time

**Frame**:
One vertical-blank interrupt, 50 per second, counted from when the game installs its VBL handler. Always advances, even while paused. Input logs and parity are indexed by frame.
_Avoid_: tick, VBL count

**Tick**:
One advance of the game's own clock (`TickCount`), once per frame unless the game is paused. Tasks wait in ticks.
_Avoid_: frame, step

**Step**:
One call of the port's frame step (`CoreStep`), on one input from the frontend. Usually one frame, but a load runs all its frames inside one step. Netplay's lockstep counts steps, not frames.
_Avoid_: tick, frame

**Delay**:
In netplay, how many steps after it's read a peer's input is played on both machines, so it has time to reach the other peer. The host picks it from the measured ping before the game starts (or `--delay` sets it), and it stays fixed for the session.
_Avoid_: lag, latency, input lag

**Task**:
One coroutine in the game's cooperative scheduler, with its own stack, run once per pass of the list it belongs to (the VBL list or the main list).
_Avoid_: thread, process, job

**Load**:
One read from the disk by the game. The task that asked for it blocks, but frames keep passing; how many is part of the input log, along with the frames of unpacking and bank setup after it (its busy frames), which the port spends inside the load. The log also records the load's sector and count, so a replay that reads something else stops.
_Avoid_: disk access, loading screen

**Settled frame**:
A frame whose VBL interrupted the original between task steps (in the scheduler, or in `TaskHud`'s loop of yields and draw calls), not in the middle of a computation. Only settled frames are compared for parity.
_Avoid_: stable frame, clean frame

### Play

**Join**:
A player entering the game on its own fire, with 3 lives. Open from the menu through the game's first level (while `JoinBlocked` is clear); a player out of lives on the first level can join again, and after it no one can.
_Avoid_: continue, credit

**Kill between players**:
One player's death caused by the other: only by an enemy the other player smashed (and that still has hits left) landing on it. Neither a rod tip nor a carried or swung enemy can kill a player.
_Avoid_: friendly fire, team kill
