# 01: Play rodland as a macOS app bundle

**What to build:** On macOS the playable executable is built as a `.app` bundle (named Rodland, with an Info.plist), so launching it brings its window to the front with focus. Today the plain executable's window opens behind other windows. `mise run play` launches the binary inside the bundle directly, not through `open`, so the `--log` and ADF arguments, relative paths and stderr work as before. Other platforms build the plain executable as before. The remembered ADF lives under SDL's pref path, so the bundle doesn't change where it's found.

No icon yet. Once there's artwork, add an `.icns` to the bundle's Resources and set the bundle icon property. If the bundle alone doesn't give the window focus, add `SDL_RaiseWindow` after the window is created.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] The macOS build produces a Rodland app bundle containing the game binary and an Info.plist
- [ ] `mise run play` from a terminal opens the window in front with focus
- [ ] `mise run play --log <log> <adf>` still accepts its arguments and relative paths
- [ ] Opening the bundle from Finder or with `open` launches the game using the remembered ADF
- [ ] Non-macOS builds are unchanged
- [ ] `mise run test` still passes
