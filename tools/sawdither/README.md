# sawdither — what the receiver's sawtooth does to a coarse phase detector

Two standalone simulations. No firmware dependencies; `python3 sawdither.py`.

## Why they are here

They were written to answer a question from Alan, whose
detector is a counter gated by the 1PPS at 40 MHz — a uniform quantiser with a
25 ns step, dithered by nothing but the receiver's own sawtooth. His question
was whether "an equal number of late and early pulses" is enough for the
average to converge on the true phase. It is not, and the reason generalises to
any coarse phase measurement, including our own TIM2 count.

The result that matters beyond his board:

> The average of a quantised signal equals the average of the input **only if
> the dither spans a whole number of quantiser steps.** Not approximately one.

The u-blox 6 time pulse sits on an edge of the receiver's internal 48 MHz clock
(u-blox timing application note), so the sawtooth sweeps exactly 20.83 ns. That
is one whole step for a 48 MHz counter and 83% of a step for a 40 MHz one. The
shortfall produces a **dead band of 25 − 20.83 = 4.17 ns centred on each count**
where the averaged reading does not move at all, plus a 1.20 gain error
everywhere else.

This is the same effect from the other side as the finding in
`doc/AUDIT_algo12_limits.md`: correcting qErr made the `MF 0` white-noise
assumption *worse* (structure exponent 0.51 → 0.84), because the sawtooth had
been acting as a dither on our own quantiser and the correction took it away.
`sawdither.py` section 8 shows why directly — subtracting qErr per sample
changes the variance and leaves the mean exactly where it was.

## sawdither.py

1. Plain averaging, dither shorter / equal / longer than one step.
2. The fraction-late discriminator: `fraction − ½ = θ / 2A`, linear to 0.03 ns.
3. Its noise: `σ ≈ A/√N` — 0.32 ns over 1000 s on a 25 ns counter.
4. What a window shorter than the sawtooth period does (up to a whole count).
5. Whether the null survives a non-uniform sawtooth (yes; the gain does not).
6. The averaged reading swept across one whole count — the dead band.
7. The same with the real deterministic ramp rather than random draws.
8. Subtracting qErr per sample: variance, not accuracy.

## interval.py

Alan's own sentence taken literally — each second bounds the phase rather than
estimating it, and intersecting the bounds brackets it to 0.04 ns in 1000 s.
Also shows why it is not safe to steer with: it is a max/min statistic, so one
bad qErr in a thousand, or half a nanosecond of jitter the qErr does not
describe, inverts the bracket. Useful as a diagnostic precisely because of that
— the inversion measures the jitter qErr does not explain.
