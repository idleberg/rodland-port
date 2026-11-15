# 01: Display model and render tool

Status: ready-for-agent

Spec: [Playable level 1](../spec.md).

**What to build:** a headless tool that renders any reference dump to an image file through the display model (ADR 0004). The model is a pure function of RAM and `COP1LC`: it walks the copper list `COP1LC` points at, applies the register writes in order (waits included), and converts planar to chunky into a fixed-size RGB frame. No SDL.

- First find out which custom registers Rodland's copper lists write (bitplane pointers, modulos, display window, plane count, palette, splits, hardware sprites or not), by walking the lists in master1's reference dumps. Record the set and the list layout in `re/notes.md`.
- The model handles exactly that set. A write to any other register is a named stop that gives the register and the list address.
- Widen the 12-bit palette the way FS-UAE does (check its source), so ticket 02 can compare exactly.
- Add the render tool to the build and a `mise` task for it. It doesn't link SDL.

**Blocked by:** None (can start immediately).

- [x] The registers Rodland's copper lists write, and the list layout, are recorded in `re/notes.md`.
- [x] The render tool turns a `work/ref/<run>/chip_<n>.bin` into an image file, run through a `mise` task.
- [ ] Rendered master1 dumps of the title, a picture screen, the high-score table and level 0 look right by eye. The developer confirms.
- [x] An unhandled copper register write stops with its name and list address.
- [x] `mise run test` passes.
