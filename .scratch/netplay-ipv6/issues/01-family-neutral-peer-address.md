# 01: Make the peer address family-neutral (prefactor)

Status: done

**What to build:** Netplay stores, sends to and compares the peer's address without assuming IPv4, and the transport's socket can be opened in a given address family. This ticket changes no behaviour: netplay is still IPv4 only. Its purpose is to make ticket 02 a small change.

- The peer's address is held in a structure big enough for either family, together with its length. Sending, rejecting and receiving all pass that address and length through, with no IPv4-specific type.
- Comparing two addresses checks the family first. For IPv4 it then compares the address and the port. For IPv6 it compares the address, the port and the scope id, but never the flow label, which can change from one packet to the next.
- Opening the transport takes the address family. The host and the joiner both still pass IPv4.
- The wire format and the protocol version don't change.

**Blocked by:** None (can start immediately).

- [x] Every existing netplay test passes unchanged.
- [x] The transport has no IPv4-only type left in its own state or in the send and receive paths. Only the IPv4 branches still use the IPv4 address type, where it is selected by family.
- [x] `--host` / `--join 127.0.0.1` still play a game on one machine.

## Comments

2026-12-10, agent: verified after the fact. 6a5882b touched only `src/net.c`; `tests/test_net.c` at that commit, built against its `net.c`, passes. `sockaddr_in` is left only in `open_net`'s and `same_addr`'s IPv4 branches, both selected by family. The real game started with `--host` / `--join 127.0.0.1` on one machine (both peers printed their delay). That run used the build with ticket 02 on top, not 6a5882b alone.
