# 05: Cross-platform netplay check

Status: ready-for-human

Spec: [Netplay](../spec.md).

**What to build:** evidence that a game plays identically across macOS, Windows and Linux builds, since CI skips ADF-dependent tests (ADR 0002) and nothing else checks this.

- Add a `--hash-at-end` option that prints, on stderr, the final frame and the FNV-1a hash of RAM when a `--log` replay ends. It stays in as a debugging aid. The agent can build this part.
- The cheap first check: replay one session log with `--log --hash-at-end` on each OS and compare the lines.
- Then the real one: host on macOS and join from Windows (and from Linux, if available).

**Blocked by:** 03 (Desync stops the game).

- [ ] `--hash-at-end` exists, and the same log prints the same line on macOS, Windows and Linux.
- [ ] A macOS ↔ Windows game through at least one level load and a boss ends with no desync stop, and the two logs are byte-identical.
