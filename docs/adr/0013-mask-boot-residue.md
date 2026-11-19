# Mask boot residue in the boot-path check

`parity --boot` runs the port from cleared RAM to frame 0 and compares it with a reference's frame-0 dump. The original didn't start from cleared RAM: Kickstart, the CSL cracktro (its hunk at `$50000`, its code decrunched to `$68000`, its screens near `$75000`), the bootblock's stack below `$80000`, and Copylock's exception vectors and stack were there before the game. The port can't reproduce what those leave, short of running the cracktro and Copylock themselves. So `parity_boot` masks it as boot residue, on top of the parity mask: everything below `$100` except the three vectors the game sets (`$60` the key, `$68`, `$6C`), the bodies of the heap's free blocks as the port's free list has them, and the two copper lists' bitplanes, which nothing draws before `TaskRender`'s first restore.

Nothing the game reads or writes before frame 0 is in that mask. The Copylock key at `$60`, `$3A6A` and `SavedVec60`, and the 10 bytes the crack's stub writes back into Copylock's ciphertext at `$3E6C`, are reproduced and compared: they're inside `TaskCodeSum`'s range, so masking them would hide that checksum. The stub's bytes come from the cracktro on the ADF (`disk_crack_unpack`), not from the repo (ADR 0002).

Amended: the stub's 10 bytes and its `lea -$542` offset are now constants in `frame.c`, and the cracktro isn't read. They're Copylock's plaintext, the same in every crack of the release (CSL's unpacked cracktro and Storm's sector 11 both hold them), while each crack stores them differently on disk. Hard-coding them lets Storm, Goonies and Carlos Ace boot as well as CSL. This is ADR 0002's one exception.

We rejected tracking which bytes the port's boot never wrote and masking those: a write the port is missing would be masked too.
