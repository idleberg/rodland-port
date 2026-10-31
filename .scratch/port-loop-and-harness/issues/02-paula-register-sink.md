# Paula register sink

Status: ready-for-agent
Blocked by:

Spec: [Port loop and verification harness](../spec.md), § Modules (Paula sink), user stories 63–65. ADR 0007.

## What to build

The Paula model from ADR 0007, with no mixer:

- per-channel `LC`/`LEN`/`PER`/`VOL`
- `DMACON` enable bits, with `LC`/`LEN` latched at DMA start and reloaded at each loop end
- audio `INTENA`/`INTREQ` writes accepted and ignored
- an ordered write log (register, value, frame), which the Musashi tests compare later

Loop end has to advance somehow without a mixer. A per-frame "advance by 1/50 s at the current period" call is enough, and the mixer can reuse it later.

## Acceptance

Unit tests with no game data:
- `LC`/`LEN` written while DMA is on don't take effect until the next loop end
- DMA on latches the values
- DMA off stops the channel
- audio interrupt writes change nothing
- the write log keeps the order of the writes
