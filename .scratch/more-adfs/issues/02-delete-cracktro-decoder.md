# 02: Delete the cracktro decoder

**What to build:** After 01, nothing calls the CSL cracktro decruncher. Remove it along with its size and stub constants and its test. Keep the cracktro offset, because the pack scan still uses it as its upper bound.

**Blocked by:** 01 (Boot every release whose unpacked data matches)

**Status:** ready-for-agent

- [x] The cracktro decruncher, its constants and its test are gone
- [x] The pack scan's cracktro bound is unchanged
- [x] The build and every test pass
