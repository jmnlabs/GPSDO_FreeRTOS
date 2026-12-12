# lticsim — how the detector burst is read

`run.sh` cuts `ltic_fit()` (with `ltic_third()` and `ltic_fmedian()`),
`ltic_bend_track()` and `ltic_bend_follow()` out of
`GPSDO_FreeRTOS/gpsdo_tasks.cpp`, compiles them into `harness`, and runs
`model.py` against them: build 60's read (the median of
sixteen `analogRead()`s, `LRM 0`) next to build 62's (a line through 64
conversions taken through the converter's registers, read at the PPS edge,
`LRM 1`), on a model of this board's detector.

```
tools/lticsim/run.sh              # decay constants 27, 5 and 100 ms
tools/lticsim/run.sh 1000 5000    # any decay constants, in microseconds
```

It builds in a temporary directory, takes `LTIC_EDGE_N` and `LTIC_OVERSAMPLE`
from `gpsdo_config.h`, and also checks what the fit must refuse or survive:
TIM2 not counting, too few conversions, conversions an interrupt stretched
(left out), one and four 20-code spikes, spikes of 80, 40 and 20 codes
together, as many spikes as `LTIC_FIT_DROPS` lets go (twenty since build
70, twelve from build 67) and one more (too many), a pulse still charging
over the first 5 conversions (left out) and over the first 12 (refused, by
its bend), one dying away over one conversion fewer than the drops reach, or
18 when they reach further (left out: from 19 on, this model's tail bends the
line and is refused by that first), and over one more than they reach
(refused, by either), a bend worth 6 codes at
the edge (refused when the burst was taken at the edge, not gated when it was
late), a 5-code bend that is the board's own (refused counted from none,
passed counted from it) and one 6 codes past it (refused), against the leak's
own curve (which must pass), and a result off the ADC's scale; for each
refusal it also checks the reason `LB` will give (too few, off the line,
bend, other). And the board's own bend as the firmware keeps it (build 65):
bursts from a railed detector (+70 codes, read above `LC`'s band) teach it
nothing, bursts in the band still do, and still do after 600 s of railed
ones — the start that taught build 64 +20. Since build 71 also every third
conversion off together, as a 10 MHz pickup leaves it: 30 codes high and
8 low left out whole, 4 codes kept, thirds +30/−15/0 not left out, a third
20 high with ten 30-code spikes besides (both gone, no drop spent on the
third); and the board's bend moving with its level: a bend that moves is
taken at once from the median of the last bursts, one odd burst moves it no
more than before, railed ones not at all, and a board's −8 is found at the
start. Exit status 1 if any check fails.

## Where the model's numbers come from

- **The ADC's staircase.** In 88 750 readings logged on 30.09–01.10 (algorithm 13,
  phase held near zero for 24.6 h), `dph + qErr` falls on a grid of whole ADC codes
  and the codes are far from equally wide. With the slowly varying density divided
  out, the 32 codes around the lock point (2284–2315) have mean widths, by code
  mod 4, of 2.39, 0.41, 1.04 and 0.09 LSB (spread 0.63, 0.08, 0.33, 0.05). The
  model draws its transfer function from those four numbers.
- **The decay.** `LB` on build 61 measured a time constant of ~27–30 ms, with
  sixteen `analogRead()`s 54.5 µs apart; `run.sh` also runs 5 and 100 ms,
  because the read at the edge must not depend on it. On the board, build
  62's burst falls far faster — `LB` shows ~1.4 ms, ~180 codes over the
  burst — and that is mostly the converter itself: each conversion takes
  ~0.12 % of the node's charge (~2.8 codes). The model leaves that draw out,
  so its bursts span only a few codes. Every burst on the board also bends by
  a few codes at the edge, the same way each second (−3.1 at the median in 70
  bursts by `LB`, 04.10), which the model does not produce either; its last
  line puts that bend in by hand.
- **The timing.** Build 62: the poll that sees the capture flag 0.1–0.3 µs after
  the edge, the first conversion 5 µs after that, one every 1.4 µs, each 1.2 µs
  long and sampled 0.65 µs after it starts. The serial ports' and USB's
  interrupts may run during the burst (one conversion in fifty hit, 1–3 µs,
  before it starts or while it runs); the firmware records each conversion's
  start and length and the fit leaves the stretched ones out. A late burst —
  the edge not caught — starts 45–70 µs after it. Build 60: one `analogRead()`
  every 54.5 µs (measured with `LB`) from ~53 µs, sampled ~35 µs into the call,
  one call in twenty stretched by 2–5 µs.
- **The sampling capacitor.** Each conversion first shares charge between the
  ADC's ~4 pF sampling capacitor and the 1 nF node, so the first one moves the
  node by 0.4 % of the difference between them. With the VREFINT conversion
  before the edge that is a fixed linear term (which `LC` takes up); the model
  also runs it with the capacitor left anywhere between VREFINT and the node,
  as it would be without one.
- **TIM2.** Timestamps are whole 0.1 µs ticks, as the counter gives them.

## What it shows (decay 27 ms)

```
                               median (LRM 0)     line at the edge (LRM 1)
error per reading, noise 1.0   1.18 LSB           0.37 LSB
                 noise 1.5     1.56 LSB           0.47 LSB
taken late (from 45-70 us)                        0.91 LSB, level within 0.04
no VREFINT precharge                              1.01 LSB
near the lock point            slope 0.95,        slope 1.09,
                               0.22 LSB rms       0.07 LSB rms nonlinearity
```

One LSB is 0.85 ns on the board the logs came from (`LNV` 1051 ns/V). The
burst spans only ~7 codes, so near the lock point the ADC's staircase is
smoothed by the noise rather than by the decay; what is left is a local slope
some per cent off, not a step. No burst — taken at the edge or late — is
refused at any noise from 0.2 to 2 LSB (2000 bursts each). A bend refuses a
burst taken at the edge only if it is real (5 sigma against the burst's own
noise, taken from neighbouring conversions) and worth 3.5 codes at the edge,
above the up to ~3 codes the uneven code widths alone can fake; a 6-code bend
is refused 97 % of the time at 1.5 LSB of noise. The 5 sigma and the 3.5
codes are both counted from the board's own bend, which the firmware follows
(build 64): bursts bent like the board's (−3.1 codes, with 2.1 codes of noise
from one conversion to the next) are refused 2.3–2.5 % of the time counted
from none, never counted from their own bend. A late burst is carried
further, which magnifies that fake, so it is not gated. The model's numbers move by a few hundredths with
its random draw of code widths; the ratios do not.

Build 71 adds three lines at the end. A third of the burst 8–30 codes off is
left out in 999–1000 bursts of 1000, and 92–95 % then read within 1 LSB. A
step that takes the level 80 codes down and back over ten minutes, with the
author's bend of −0.19 codes per code and 1.5 codes of scatter: 93 bursts
refused with the bend followed as in build 70, 7 with the median of the
last 15. And a bend that stays put at 3 codes of scatter moves at once 5 times
in twelve hours.

## On the board

`LB` prints counts since boot — the edge caught or not, the line refused and
why, the last reading kept, and since build 71 the bursts with a third left
out and the times the typical bend moved at once — and then the last burst:
whether it was taken at the edge or late, why its line was refused, the line at the edge, its slope
(the decay, also shown as a time constant), the spread about it, its bend and
the board's typical one, how far its thirds are from each other (or which
third was left out, build 71), the VREFINT code before it, and each
conversion's time after the edge, length and code. `LRM 0` goes back to the
median for an A/B, `LRM 1` to the line at the edge; neither is saved.
