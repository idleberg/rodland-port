# Spec: keep the EXTRA bonus within the frame budget

Status: ready-for-agent

Follows [Playable level 1](../playable-level-1/spec.md). ADR 0001 puts parity first, so nothing here may change what the port computes. ADR 0009 rejected a CPU cost model, so this is about the host's cost per **Frame**, not the original's.

## Problem Statement

When a player collects all five EXTRA letters, the letters circle in and out and a life is awarded. During that circling animation the port visibly slows down. The original doesn't. The port's loop steps one **Frame** per 20 ms and lets the game fall behind by at most five frames, so any Frame that costs the host more than 20 ms makes the game run slow. Nothing in the repo measures host cost per Frame, and parity compares state only, so a slowdown like this is found by eye.

Nothing has been measured yet. The suspects, from reading the code:

- The blitter model is a per-word loop that runs an eight-step minterm evaluation on every word. The EXTRA screen moves five letters and a badge every Frame, each drawn and queued as rectangles, and each queued rectangle is copied for all four planes.
- The build has no default build type, so the playable build is probably unoptimised.
- Per-Frame palette setting during the white flashes.

## Solution

The developer can see the host cost of every Frame of a **Master run** without SDL. The EXTRA bonus stays inside the 20 ms budget on the developer's machine, in the build the developer plays. Any speed-up leaves **Parity** untouched. A regression in Frame cost fails a test instead of being noticed by eye.

## User Stories

1. As the developer, I want the host cost of each Frame reported for a replayed log, so that I can see which Frames are slow before guessing why.
2. As the developer, I want that report to run headless, so that it works in CI and over ssh.
3. As the developer, I want the report to name the worst Frames and the frame numbers they occur at, so that I can find the circling animation in it.
4. As the developer, I want the report to split a slow Frame's cost between the game step and display rendering, so that I know which side to fix.
5. As the developer, I want to profile the same replay under a sampling profiler, so that I can see which routine dominates.
6. As a player, I want the EXTRA circling animation to run at the original's 50 Frames a second, so that it doesn't feel slower than on the Amiga.
7. As a player, I want the default `mise play` build to be fast enough without extra flags, so that I don't have to know about build types.
8. As the developer, I want a Frame-cost budget test over master5's EXTRA bonus, so that a regression fails the test run.
9. As the developer, I want the budget test to skip when the capture or fixture isn't present, as the parity tests do, so that a fresh checkout still passes.
10. As the developer, I want the budget to allow for a slower CI host, so that the test isn't flaky.
11. As the developer, I want every speed-up proven bit-identical by the existing parity runs and the blitter tests, so that ADR 0001 still holds.
12. As the developer, I want the blitter tests to cover the blit shapes the EXTRA screen uses, so that a fast path can't change a result unnoticed.
13. As the developer, I want a decision recorded on which build type is the default, so that nobody has to rediscover it.
14. As the developer, I want a measurement taken before any fix, so that the fix targets the real cost and not the suspect.
15. As the developer, I want the before and after numbers recorded in the ticket, so that the gain is on record.
16. As the developer, I want the session log from my slow play replayed, if I have one, so that the real slowdown is reproduced and not only master5's.
17. As a player on a slow laptop, I want the loop to degrade as it does now, slowing instead of spiralling, so that a rare slow Frame doesn't make the game jump.
18. As the developer, I want slowdowns elsewhere (other bonus screens, boss levels, the ending) to show up with the same report, so that I can check them as I translate them.

## Implementation Decisions

- Add one new seam: a headless replay that drives the same step the player uses over an input log, and records the host time of every Frame. It lives alongside the existing replay runner and reuses it. It reports the worst Frames and a budget check. It doesn't need SDL.
- The report separates the cost of the game step from the cost of rendering the display model to pixels, because the player pays both inside one Frame.
- The budget is a fixed number of milliseconds per Frame, with headroom over 20 ms for a slower host. It applies to the worst Frame inside the EXTRA bonus, not to the whole run, because loads and fades are allowed to take longer.
- Measure before changing anything. The first ticket produces numbers for the unoptimised and the optimised build. The later tickets exist only if the numbers say they are needed.
- If an optimised build alone fits the budget, make the optimised build the default and stop. The decision goes in an ADR, because it is easy to reverse but easy to forget.
- If it doesn't, speed up the blitter without changing its results: evaluate the minterm without the eight-step loop and give the plain copy blit (source to destination, no shift, no masks) a straight word-copy path. The general path stays for everything else.
- If the blitter isn't the cost, the measurement names the next one (display rendering, object drawing, palette setting). It gets its own ticket.
- No CPU-time model and no frame skipping. The port keeps stepping one Frame per 20 ms and keeps the cap on how far it falls behind.

## Testing Decisions

- A good test checks external behaviour: the game state after a replay, and the host time of a Frame against a budget. It doesn't check how a routine is written.
- The new seam is the headless Frame-cost replay over master5's input log, which includes the EXTRA bonus. It is the only new seam. It also confirms the replay still reaches the same last Frame.
- Parity over master1 to master7 and the blitter and frame unit tests are the guard that a speed-up changes no output. They exist already and need no new seam.
- The budget test skips when the capture isn't present, as the parity tests do.
- Prior art: the parity ctests, the blitter tests, and the replay tests for session logs.

## Out of Scope

- A CPU cost model or any timing fidelity to the original (ADR 0009).
- Changes to game behaviour. Anything beyond parity waits for after parity, behind a flag (ADR 0001).
- Audio underruns, if there are any. The report may show them, but they have their own work.
- Windows and MSVC builds.
- Speeding up the parts of the port that stay under budget.

## Further Notes

- The frames of the EXTRA bonus in master5 are where ADR 0012 already found `BlitQueueWait` yielding, so the slow Frames may also be the ones where the main list waits on the blit queue.
- The developer hasn't said which build they played. If it was a Release build, the build-type suspect is wrong and the blitter becomes the first suspect.

## Comments
