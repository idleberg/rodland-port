# Draw through a minimal model of the Amiga display hardware

The port renders through a small model of the Amiga display: planar bitplanes, the blitter modes the game actually uses, hardware sprites, and copper-driven palette changes. Translated routines keep issuing their original blits, and pixel-exact output follows without re-deriving each draw routine at a high level. This is not a chipset emulator: there's no cycle timing, and unused blitter modes are not implemented. Planar-to-chunky conversion happens once per frame, when the frame is presented.
