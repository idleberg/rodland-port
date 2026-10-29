# Per-routine differential tests on a headless 68000 core

The test harness embeds Musashi (MIT), a 68000 core. It runs an original routine from the main image and its C translation on the same RAM state, then compares the results. This verifies each translated routine in seconds, without having to play the game to that point in an emulator. Full-game input-log replay against FS-UAE remains the end-to-end check. Musashi is used only in tests and never ships in the port.
