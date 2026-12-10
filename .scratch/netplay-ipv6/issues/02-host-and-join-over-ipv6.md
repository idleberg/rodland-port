# 02: Host and join over IPv6

Status: done

**What to build:** Two players can play a netplay game over IPv6 as well as IPv4. Many providers hand out IPv6, and with IPv6 the host needs only a firewall rule, not port forwarding through a NAT.

- **Host:** `--host` opens one dual-stack socket, so joiners can arrive over IPv4 or IPv6. The dual-stack setting is explicit, because Windows and some Linux setups default to IPv6-only sockets. If the machine has no IPv6, the host falls back to IPv4 only and plays exactly as it does today. The latency marking (DSCP EF) is also set for IPv6 traffic where the platform supports it, and a failure is ignored, as it is for IPv4.
- **Joiner:** `--join` accepts these forms:
  - `host`
  - `host:port`
  - `[ipv6]:port`
  - `[ipv6]`
  - a bare IPv6 address such as `::1` or `fe80::1%en0`. With more than one colon and no brackets, the whole string is the address and the port is the default.

  The joiner resolves the address for either family and takes the first result in the OS's preference order, then opens its socket in that family.
- **Known gap:** if a hostname resolves to both families and the preferred one has no working path, the join fails with "no answer from the host" instead of trying the other family (no happy eyeballs). Leave a `ponytail:` note naming the gap and the workaround: pass a literal address.
- **Docs:**
  - In the netplay header, the "IPv4 only" ponytail note goes. The join comment lists the IPv6 forms.
  - `rodland`'s usage text shows `[<ipv6>]:<port>`.
  - The README's Netplay section gets an IPv6 example. It says that over IPv6 there's no NAT to forward through, but the host's router or firewall must still allow inbound UDP 7777.

**Blocked by:** 01 (Make the peer address family-neutral).

- [x] A new netplay test connects a host and a joiner over `[::1]:<port>`. It skips with a message on a machine without IPv6 loopback, so CI without IPv6 doesn't fail.
- [x] The existing `127.0.0.1` tests pass against the dual-stack host, which covers IPv4 into it.
- [x] By hand: `--host`, then `--join ::1`, `--join '[::1]:7777'` and `--join 127.0.0.1` each start a game.
- [x] The wire format and the protocol version are unchanged.

## Comments

2026-12-10, agent: implemented (`test_peers_connect_over_ipv6`; full suite 38/38). By hand: the real game, `--host --delay 2` with `rom/rodland.adf`, started a game with `--join ::1`, `--join '[::1]:7777'` and `--join 127.0.0.1` (both peers printed "netplay: delay 2 Steps"). A scratch driver linking `net.c` also connected via `[::1]`, `127.0.0.1:7777` and `localhost`, and refused `[::1` and `[::1]x`. Open point from review: `net_host` falls back to IPv4 on any IPv6 failure, including the port being in use on IPv6 only, which would leave the host IPv4-only without a word.
