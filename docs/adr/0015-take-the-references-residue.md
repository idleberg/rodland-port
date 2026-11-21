# Take the reference's residue at each compare

ADRs 0010 and 0011 mask residue: track buffer bytes and ended tasks' stacks, which the original leaves behind and the port never writes. Masking is enough while nothing reads those bytes, but the original's logic can read them. In master10, a level 8 enemy at `$42828` starts with `E_BLOCKED` (`+$13D`) never written. That byte is `+$F5` of a level 7 enemy's ended stack, and the original has `$38` there, from a saved register. The port held 0 there, so at `$37F2` its `EnemyTry` found left blocked and turned another way.

So, at each frame that matches, the parity runner copies the reference's byte into the port's RAM for each residue byte the port still holds, and the byte stops being residue. Bytes another mask rule also covers are left alone: a live task's `+$E..+$111` holds the port's coroutine handle at `TASK_SP`, not the original's sp. Residue that the game reads after a task ends and before the next dump stays the port's own; that's the ceiling. Live play has no reference, so it reads the port's garbage, which is a difference we accept under ADR 0001.

We rejected having `TaskExit` write what the original leaves (as ADR 0011 did), and defaulting an unwritten `E_BLOCKED` to "none": stack garbage is often 0, a real direction.
