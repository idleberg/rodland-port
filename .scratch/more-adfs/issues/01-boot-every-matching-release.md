# 01: Boot every release whose unpacked data matches

**What to build:** The Storm v1.3, Goonies (re-crack) and Carlos Ace images in `rom/` load and boot to level 1 just like CSL. All four unpack to byte-identical game data (main image and all 45 runtime packs pass the existing content hashes). Today they fail only because the loader decrunches the CSL cracktro to read the Copylock stub. Those 10 bytes and the `lea -$542` offset are Copylock's plaintext, which makes them game constants: CSL's unpacked stub and Storm's sector 11 hold the same bytes, `41e8fabe 20fc ec9cc785 20fc 989c2115 30fc 7a0e`. Hard-code them and stop reading the cracktro.

The whole-file ADF SHA in reflog headers stays as it is. Parity fixtures remain pinned to the CSL image.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [x] The loader no longer reads the cracktro; the stub bytes and offset are named constants with a comment on where they come from
- [x] A test loads a CSL image with its cracktro area zeroed and the load succeeds
- [ ] `rodland` boots each of Storm, Goonies and Carlos Ace (unzipped) to level 1
- [x] Parity still passes master8 and master8-2 on CSL
