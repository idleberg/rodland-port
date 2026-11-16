# 09: The loading screen's figure animates as on the original

Status: done

Spec: [Playable level 1](../spec.md).

**What's wrong:** on the original, the "Loading" figure (`TaskLoading`, `$4E4E`) has two animations the port never shows:

1. **Walking in place.** `ObjectAnim($4EC6, $A)` steps its frames on each main-list pass. The port's loads and sync waits run VBLs only, so its main list never runs during a load (no CPU-time model, ADR 0009), and the figure stands still. master1, master2 and master3 never settled during level 0's load, so their parity doesn't see it either.
2. **Walking off the screen.** At `$4E98`, when the tick counter's low 13 bits are 0 (every `$2000` ticks, about 2 min 44 s at 50 Hz), the figure switches to the walk animation at `$4EDF` (5 frames). It also gets a speed of 1 px per frame (`$12A`, 16.16), signed by its facing bit (`$145` bit 0), and walks off. This isn't random: it happens when a load spans that tick. The port has this branch as `Untranslated("TaskLoading turn", $4E98)`. It's only unreachable today because the figure never runs during a load. Once item 1 is fixed, a live load that spans the tick would stop.

**What to build:**

- When a master capture shows the figure moving (settled frames, or a trace pc in `TaskLoading`, between `S … 4E18` and the level start), use that run to work out which main-list passes the original makes during a load.
- Translate `$4E98`..`$4EB0` with a Musashi differential test.

**Seen in:** the `master4` recording (2026-11-15) showed the figure animating. The user remembers the walk-off from the original too.

- [x] The figure walks in place during loads as on the original.
- [x] `$4E98` is translated and tested.

## Comments

- 2026-11-16: master4 reached `$4E98` at tick `$2000`, during level 2's loading screen, so ticket 06 translated it (`test_task_loading`).
- 2026-11-16: The first item's premise looks wrong. At master4's `$2014` the oracle had the figure on the VBL list (block `$400A0`), and it had moved 1 px a frame through the load since `$2000`, so it isn't held to main-list passes. Before building anything here, check whether the port's figure already animates during a load, in parity (`parity_master4` passes the whole run now) and by eye with `mise run play`.
- 2026-11-16: Checked: the port already animates the figure through a load; nothing to build. A per-VBL trace of `$400A0` through master4's level 2 load: from `$1E78` to `$1FFF` it walks in place at x `$80` (frames 9, 4, 3, 4, 9 … every 10 VBLs), turns at tick `$2000`, and walks 1 px a VBL. At `$2014` it has x `$6C`, frame `$0000` and anim `$4EE3`, the same as the oracle's `chip_2014.bin`. The port has it on the VBL list, and loads run that list (`test_disk_io_runs_logged_vbls`). `parity_master4` can't show this, because it only compares settled frames and `$2014` isn't one.
