# No game bytes in the repo

The repo is private for now but must stay publishable, so nothing derived byte-for-byte from the game is committed: no ADF, no unpacked packs, no reference dumps, no Ghidra database, no converted assets. These live in the gitignored `fixtures/`, `out/` and `work/` (Ghidra project, reference dumps). Only original work is versioned: tools, C source, and symbol names and notes as text (`re/symbols.txt`, `re/notes.md`). The port reads the user's ADF at first launch.

Exception: the 10 bytes Copylock's crack stub writes back, and the stub's offset, are committed in `frame.c` (ADR 0013). They're protection plaintext that only the cracks carry, each stored differently on disk, so reading them from the ADF would tie the port to one crack.
