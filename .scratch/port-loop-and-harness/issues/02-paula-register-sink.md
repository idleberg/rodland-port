# Paula register sink

Status: resolved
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

## Comments

Done. `src/paula.h`/`src/paula.c` in `rodland_core`, tests in `tests/test_paula.c`. `Paula` is a plain struct instance (zeroed = reset); `paula_write(p, reg, value)` takes word writes at offsets from `$DFF000` and returns 0 for registers it doesn't own (for the Musashi side's "unexpected hardware" trap); `paula_frame(p)` advances DMA by 1/50 s at each channel's period and counts the frame. DMA runs when DMAEN and the channel bit are both set. The write log grows unbounded; the owner resets `log_len`. PER 0 stalls a channel instead of looping.
