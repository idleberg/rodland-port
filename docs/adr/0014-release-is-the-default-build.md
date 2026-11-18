# Release is the default build

The build had no default build type, so `mise play` and `mise test` built unoptimised. `CMakeLists.txt` now sets `CMAKE_BUILD_TYPE` to Release when none is given, for single-config generators. An explicit `-DCMAKE_BUILD_TYPE=Debug` still wins.

The player pays for the build type every **Frame**. Replaying master5 headless (`parity --cost`, extra-frame-cost ticket 01), an unoptimised Frame cost 1.9 ms on average and up to 9 ms; a Release Frame cost 0.5 ms and up to 2.8 ms. Both fit the 20 ms Frame, but only Release leaves real room on a slower host, and the `budget_extra` test is measured on the build the developer plays.

Release adds `-DNDEBUG`. Every test file `#undef`s it before `<assert.h>`, so the checks still run. Parity and the blitter tests pass in both builds: optimisation changes no output (ADR 0001).

We rejected setting the build type only in `mise.toml`: a plain `cmake -B build` would still build unoptimised, and the choice would live away from the build it describes.
