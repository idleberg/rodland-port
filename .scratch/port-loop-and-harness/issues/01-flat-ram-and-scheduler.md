# Flat RAM and coroutine scheduler

Status: ready-for-agent
Blocked by:

Spec: [Port loop and verification harness](../spec.md), § Modules (game core library, coroutines, scheduler). ADRs 0003, 0006.

## What to build

The base of the game core library: the 512 KB flat RAM with big-endian accessors, a coroutine primitive with a native stack per task, and the original scheduler translated 1:1 on top of it.

- Flat RAM at the original addresses, with byte/word/long big-endian read and write accessors. Named address macros for the scheduler's own symbols (`TaskListMain`, `TaskListVbl`, `TaskList3`, `TickCount`, `IntsOffNest`, `Vars`) are enough for now. Generating `src/ram.h` from `re/symbols.txt` waits until the port needs more names.
- A coroutine primitive (native stack, switch) that builds on macOS arm64 and MSVC x64. Use a pinned single-header library through FetchContent, or hand-written switch code. Nothing outside the scheduler sees it.
- The scheduler routines, translated 1:1: `Yield`, `WaitTicks`, `WaitFrame`, `WaitTicksAbortable`, `SpawnTaskMain`, `SpawnTaskVbl`, `SpawnTaskVblRetry`, `TaskExit`, `RunTaskListMain`, `RunTaskListVbl`. Task blocks, links, priorities and sizes stay in flat RAM (`$116` bytes: `+0` next, `+4` prev, `+$E` saved sp, priority `+$112`, size `+$114`). The block allocator these call goes into flat RAM 1:1 too, if it's small. If it isn't, note the gap.
- Read the routines in Ghidra (`mise run import`) and record any new names with `mise run symbols-export`.

## Acceptance

- Unit tests with no game data: spawn tasks at mixed priorities and check list order in RAM; `WaitTicks(n)` resumes on the right `TickCount`; `TaskExit` unlinks and frees the block; one `RunTaskList*` pass runs each task once, up to its next yield.
- Builds warning-free with the existing compile flags.
