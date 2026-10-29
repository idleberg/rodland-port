# Game state lives in a flat emulated RAM array

Translated C reads and writes game state in a 512 KB byte array at the original Amiga addresses, through big-endian accessors and named address macros, rather than in hand-designed C structs. A struct that "mirrors" RAM drifts quietly; a flat array cannot. Parity checks against reference dumps become a `memcmp` over address ranges, and data tables are used in place in the main image. Moving to real structs is a later refactor, allowed only once parity holds (see ADR 0001).
