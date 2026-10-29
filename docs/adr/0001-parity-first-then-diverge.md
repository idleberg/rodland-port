# Parity first, divergence only behind a flag

The port mirrors the original 68k routines and RAM layout closely enough to reach parity with reference dumps, rather than being an idiomatic rewrite. Parity is the only objective check that a routine was translated correctly. Fixes and enhancements (widescreen, save states, high-score persistence) are allowed only after parity holds, and only behind a flag, so the parity check keeps working.
