# loopsim — does the loop hold the phase on a REAL oscillator?

Three tools now, each answering a different question:

| tool | question |
|---|---|
| `tools/hostcheck` | does every switch combination compile and link — sketch included? |
| `tools/algoswitch` | does a loop start from a defined state when you switch to it? |
| `tools/loopsim` | does the loop actually hold the phase on this board? |

`run.sh` builds the real `gpsdo_algorithms.cpp` twice — as the tree stands and
with a named set of changes reverted — links each against a replayed
oscillator, and prints the two columns side by side. The difference between
them is the change and nothing else.

```
tools/loopsim/run.sh tools/loopsim/plant/20260826_algo12.csv 12 0 2.130 31.3
```

## The plant is measured, not invented

A simulated oscillator that drifts the way you imagine tells you what you
already believe. This one drifts the way yours did.

Given the PWM the firmware applied and the phase the detector reported, the
control the oscillator *needed* each second is algebra, not a fit:

```
    d(phase)/dt = -(pwm_applied - pwm_required) * K        [ns/s]
    pwm_required = pwm_applied + (d phase/dt) / K
```

`K` is one PWM LSB in ns/s of phase — 319.5 µHz per LSB at 10 MHz is 0.03195
ns/s per LSB on this board. Feed `pwm_required` back as the disturbance and the
simulated oscillator wanders exactly as the real one did, room and all. The
receiver's sawtooth is replayed from the same log, so the qErr path sees the
real ramp rather than a random draw.

**The sign is measured too.** The reconstruction is consistent with either
polarity, but only one yields a believable oscillator: on the 26.08 log
"frequency falls as PWM rises" needs 3.3 LSB of wander over 2.25 h, while the
opposite sign needs 8.6 LSB of much faster motion to explain the same data. The
gentler one is the oscillator; the other is the wrong sign. Re-check this on any
board whose EFC wiring differs.

Plants under `plant/` are `pwm_req,qerr`, one row per second. Making a new one
from a capture is a dozen lines of python — the formula above is the whole
method.

**The frequency channel had the wrong sign until 27.08.** The simulator drives
both the detector and TIM2 from the same `err_lsb`, and it had the frequency
falling as the PWM rose — which, with the phase also falling, makes the phase
rate and the frequency error the same sign. On this board they are opposite, and
two loops that run on the bench say so independently: algorithm 11's frequency
term lowers the PWM when the oscillator reads fast, and algorithm 12's TIM2 trim
walked `f100` home with negative steps on the 16.08 storm. Both need frequency
to RISE with PWM, while the phase reconstruction above has it fall. Nothing used
both channels at once until algorithm 13 took the frequency as a second
measurement, so the disagreement sat there unnoticed. No earlier result moves:
algorithm 12's TIM2 term is gated well above the frequency errors these plants
produce and never fired.

## Where this simulator was WRONG, and still is

Two of its models were flattering, and one still cannot be shown to be right.

**TIM2 was a perfect instrument.** The frequency handed to the firmware was the
exact, instantaneous, noiseless truth every second. The real counter gates whole
cycles for one second, so the 1 s figure is an INTEGER number of hertz, the
100 s average is the mean of a hundred of those — which is where its 0.01 Hz
resolution comes from — and it is a boxcar, so it lags by fifty seconds. That
did not matter while the frequency was a minor term; it mattered the moment
algorithm 13 took it as a Kalman measurement. Fixed: the plant now counts whole
cycles and averages them the way TIM2 does.

**The detector noise was white**, and a ramp TIC read through a 12-bit ADC is
not: the zero moves with temperature, the receiver's sawtooth residual walks
over minutes, the ramp drifts. It matters because any loop that estimates its
measurement noise from FIRST DIFFERENCES — algorithm 13's R, algorithm 12's
sigma — measures only the white part and is blind to the rest by construction.
`LOOPSIM_DNOISE=<ns>` adds a stationary slow error (Ornstein-Uhlenbeck,
`LOOPSIM_DTAU` for its correlation time) so the question has a number for an
answer. It degrades algorithm 13 five times faster than algorithm 11
(1.22 -> 7.23 ns against 7.45 -> 10.07 at 8 ns of wander), which is the right
shape — and still not enough to reverse the order.

**And it still disagrees with the bench.** The 27/28.08 overnight run put
algorithm 13 at phase sd 5.94 ns against algorithm 11's 4.68 ns on a comparable
night, same detector floor, same thermal swing. The simulator says algorithm 13
should be three times BETTER. Correlated detector noise, the realistic TIM2, the
horizon from 50 to 800 s and an aging feed-forward were each tried and none of
them reverses it. That gap is a property of this simulator, not of the board,
and it is written here rather than quietly left out: a number from `loopsim` is
evidence about a change, not a prediction of what the bench will say.

## Failure modes, not just quality

Three environment knobs make the detector fail the way the hardware does, which
is the only way to test the code that exists to notice:

| knob | what it models |
|---|---|
| `LOOPSIM_RAIL=1` | picDIV never synced: the ramp is against a rail and NOTHING is valid. Arming clears it. |
| `LOOPSIM_STUCK=<ns>` | a valid reading that never moves — the 26.08 21:47 fault, where LRN 3000 made a pinned 3.116 V count as a perfectly good +1295 ns. Arming does not clear it. |
| `LOOPSIM_F0=<lsb>` | start off frequency, so a far-out phase actually moves. |
| `LOOPSIM_DNOISE=<ns>` | slow error in the detector's zero, which first differences cannot see. `LOOPSIM_DTAU` sets its correlation time (default 1000 s). |
| `LOOPSIM_NOISEFILE=<csv>` | replay a measured `dph` column as the detector noise instead of drawing it. |
| `LOOPSIM_CT=<factor>` | what if CT is wrong? The firmware believes this many times the gain the plant has. |
| `LOOPSIM_KALL=<factor>` | the same for the whole set CT derives (every PID set, the NN step, the LTIC gains), not just the Kp algorithms 11-13 read — a board running on the other EFC span's calibration. |
| `LOOPSIM_KT/KR/KQ` | algorithm 13's knobs, sweepable like `LOOPSIM_MG`; `LOOPSIM_KC` and `LOOPSIM_KF` (build 69, the horizon while a disturbance lasts, 0 = off) likewise. |
| `LOOPSIM_LNV/LZO/LRN/KP7` | another board's `LC` (ns/V, zero, range) and `CT` (`g_pid[7].Kp`), as `LL` prints them. The defaults are the 26.08 board's (3000 ns band). |
| `LOOPSIM_CNT=1` | the counter carries its fraction from one gate to the next, as a real one does. The default rounds each second's count, which reads exactly zero below half a hertz — kept as the default so the tables here reproduce. |
| `LOOPSIM_GATE=1` | the firmware's outlier gate in front of the loop (a jump of over a quarter of the band held back once, the last reading published meanwhile): what a fast sweep through the window looks like on the board. |
| `LOOPSIM_FULL100=1` | the loop runs only once the 100 s average is full, as the control task runs it. Without it the loop is called from the first second, on a path the board never takes (see the cold starts below). The first-minute figure then counts from the loop's first call. |
| `LOOPSIM_ARMOFS/ARMSD` | where a picDIV arm lands, mean and sd [ns]. |
| `LOOPSIM_RAMP=<Vsat>` | the detector as the RC charge it is, V = Vsat (1 − e^(−w/τ)); τ and the zero's own pulse width follow from `LC`'s slope and zero. Below the zero the reading then runs ahead of the phase (07.10: 538 ns against 243) and a phase past the zero's width wraps the pulse and reads the top. Without it the detector is a straight line and rails at half the band. This board: 3.15 (build 66). |
| `LOOPSIM_LANDQ=<L>:<Q>` | where an arm lands, as a divider can: in whole steps Q of its own clock, into (−L−Q, −L], from where the phase was — so re-arming a synced divider lands where it was. Takes the place of `ARMOFS/ARMSD`. This board: 380:450 (build 66). |
| `LOOPSIM_EDGEN=<ns>` | the reading's extra noise away from the zero: none at 400 ns, this much from 800 ns out. This board: 12 (build 66). |
| `LOOPSIM_KEPT=<p>`, `LOOPSIM_KEPT0=<p>` | the chance that a second more than 50 ns out (`KEPT`) or nearer the zero (`KEPT0`) publishes the last reading again, never more than three in a row, as `ltic_read_fast()` does; with any board-model knob on, a jump the outlier gate (`LOOPSIM_GATE=1`) holds back is a kept second too. This board: 0.35 and about 0.001 (build 66). With all of them off the harness replays build 65's runs to the second. |
| `LOOPSIM_TRACE13=1` | one line per second: true phase, measurement, state, innovation, PWM. |
| `LOOPSIM_MM=0\|1` | algorithm 12's mode: 1 calm (the default), 0 the original correction path. |
| `LOOPSIM_RWFM=<LSB/sqrt(s)>` | random-walk FM added to the plant. The plants are fitted over 600 s windows and carry none of the oscillator's faster frequency noise; this puts some back. 0.03 is about 5e-12 at 100 s. |
| `LOOPSIM_JUMP=<t>:<ns>` | build 78: the phase jumps by `ns` at second `t` (a detector glitch, a divider slip), on a loop that has settled. With `LOOPSIM_CNT=1`, or algorithm 12's TIM2 trim never sees anything: its gate is 0.03 Hz and the default counter reads zero below half a hertz. |
| `LOOPSIM_FSTEP=<t>:<lsb>` | build 78: the control the oscillator needs steps by `lsb` at second `t` and stays there. Same note on `LOOPSIM_CNT=1`. |
| `LOOPSIM_LTC/LFD/LPL/LPF/LG/LD` | algorithm 11's settings, named as on the CLI, so a run is replayed with what the board had. |
| `LOOPSIM_HOLD=<t0>,<s>[,<rebase>]` | build 72: a holdover from second `t0` for `s` seconds, steered by a perfect model (the DAC on the code the plant needs, every second), after which the loop takes over. `rebase` 1 (the default) hands the loop each move as it is made, as the firmware does (`algo_holdover_rebase()`); 0 does not. The report line adds `HOLD:` the move, the loop's first second and the worst phase in the hour after. |
| `LOOPSIM_SWITCH=<t>:<algo>` | build 79: from second `t` the loop is `algo` — an `LA` in the middle of a run, through the same dispatcher. The report line adds `SWITCH`: whether the outgoing loop called itself locked at that second, and the worst phase, the largest DAC move and the picDIV arms in the ten minutes after. `switch.sh` runs it. |

`fend` in the report is the frequency error left at the end. The phase sd says
nothing about it, and a loop that cannot see leaves the oscillator off frequency
while reporting a small sd over a phase it is not controlling.

Algorithm 13 measured against these, before and after it was given the TIM2
input and the arm bridge (one seed, the 26.08 algo-12 plant, 2.25 h):

```
                                    BEFORE            AFTER
  railed picDIV, 300 LSB off      -5.06 Hz         -0.0002 Hz, 1 arm
  frozen at +1295 ns, 300 LSB off -4.26 Hz         +0.0004 Hz
  frozen at +1295 ns, on frequency-4.17 Hz         -0.0005 Hz
  healthy detector, 1500 ns out    sd 209.80 ns     sd 209.77 ns
  healthy detector (quality)       sd 1.23 ns       sd 1.19 ns
```

## The fine DAC value was read as the wrong type (build 60)

`gpsdo_dac_last16f()` was defined here as returning `float`; the firmware
declares `double`. This file does not include `gpsdo_dac.h`, so nothing
compared the two, and the firmware's `fine_base()` read the return register as
a double: a number near the truth, so it was believed, but off by up to an LSB
on every correction algorithms 12 and 13 made through the fine path. The
Kalman filter's frequency state picked up an error of several LSB, and every
sweep of its horizons on this harness since the fine path became the default
saw instability that was not there (`KT 1000`, one night's plant: phase sd
777 ns with the fault, 9 ns without). A board never had it. The check that
finds this class of fault is a link-time one:

```
g++ -flto -O1 -c loopsim.cpp ...  &&  g++ -flto -O1 -c gpsdo_algorithms.cpp ...
g++ -flto -O1 -r -nostdlib -Wlto-type-mismatch -Wodr *.o -o all.o
```

It reports the whole firmware and the three simulators clean now.

## bench.py: many plants, many numbers

`run.sh` asks whether a change helps on one plant, by phase sd. `bench.py`
compares configurations over all the night plants and several seeds, with the
numbers a GPSDO is judged by: phase sd and maximum, DAC activity and largest
single move, ADEV at 10-1000 s, and the phase as the detector sees it (`det`,
a column the dump now carries). See its docstring; for example

```
python3 bench.py build
python3 bench.py run a11:11 a12:12 a12old:12:LOOPSIM_MM=0 \
        a13:13 a13old:13:LOOPSIM_KT=100,LOOPSIM_KC=33 --seeds 3
```

Build 60's defaults were chosen with it, in four conditions: white detector
noise; the detector wander measured on the bench (`LOOPSIM_DNOISE=2.6`,
`LOOPSIM_DTAU=45`); that plus `LOOPSIM_RWFM=0.03`; and a whole-LSB board
(`LOOPSIM_FINE=0`). Geometric means over the four plants, two seeds, with the
bench's detector wander:

```
             sd ns   act LSB/s  worst LSB   ADEV 10 s   100 s     1000 s
  algo 11    5.87    0.019      1.7         6.3e-12     1.4e-11   1.2e-11
  12, MM 0   4.98    0.062     18.2         3.7e-11     5.5e-11   8.7e-12
  12, MM 1   5.60    0.024      1.0         1.8e-11     4.1e-11   9.2e-12
  13, KT 100 KC 33   2.36   0.360   2.0     2.9e-11     3.5e-11   4.2e-12
  13, KT 200 KC=KT   4.17   0.071   0.4     6.3e-12     1.4e-11   7.4e-12
```

## Calibrated against the board (build 61)

Build 60's table above was wrong where it mattered. The plants are fitted over
600 s windows and carry none of the oscillator's own fast frequency noise, and
without it nothing is lost by holding algorithm 12's short levels back or by
slowing algorithm 13's controller. The board, the same week, logged phase sd
(as `dph` reports it) and ADEV at 1024 s:

```
  algo 11 (LTC 60, LFD 3, LPL 100, LPF 5, LG 2.130)   2.73 ns   4.7e-12
  12, MM 1, MR 7  (build 60)                          6.07      1.0e-11
  12, MM 1, MR 10 (build 60)                          9.51      1.7e-11
  13, KT 200, KC = KT (build 60)                      5.62      1.0e-11
```

`plant/20260929_algo11_night.csv` is that algorithm-11 night (12.5 h, made with
`mkplant.py --skip 27176 --sign 1`). Replayed with fast noise put back
(`LOOPSIM_RWFM=0.1`), the detector's own wander (`LOOPSIM_DNOISE=1.5`,
`LOOPSIM_DTAU=45`) and 2.04 ns of white noise, and scored as the log is scored
(`det` plus white noise, not the true phase), it gives 2.49, 6.93, 9.33 and
6.64 ns: each of those runs to within 20 %, in the same order. It then said
algorithm 13 at `KT 100 KC 16` would edge out algorithm 11 (2.40 against 2.49),
and the board agreed the next night: 2.63 against 2.73 ns, ADEV at 1024 s
4.4e-12 against 4.7e-12, with the PWM moving 2.5 times as often.

`bench.py run --hw` runs this scenario. Build 61's defaults, three seeds:

```
python3 bench.py build
python3 bench.py run --hw a11:11:LOOPSIM_LTC=60,LOOPSIM_LFD=3,LOOPSIM_LPL=100,LOOPSIM_LPF=5,LOOPSIM_LG=2.130 \
        a12:12 a12mr10:12:LOOPSIM_MR=10 a12mm0:12:LOOPSIM_MM=0 \
        a13:13 a13kc25:13:LOOPSIM_KC=25

                   dph sd   slow    A1024     chg/h    act
  algo 11           2.49    0.93   4.22e-12    729    0.203
  12, MM 1, MR 7    5.18    4.55   9.03e-12    141    0.039
  12, MM 1, MR 10   5.06    4.42   8.64e-12    135    0.037
  12, MM 0, MR 7    6.09    5.55   1.05e-11     33    0.040
  13, KT 100 KC 16  2.40    0.87   4.08e-12   1475    0.427
  13, KT 100 KC 25  2.49    1.08   4.25e-12   1032    0.288
```

`slow` is the sd of the 64 s mean, `chg/h` whole-LSB PWM changes per hour, `act`
the mean change per second. The white noise added for scoring is a fresh draw,
not the one the loop acted on, so `slow` and the ADEV are slightly pessimistic
for a fast loop; the sd is not affected. Algorithm 12 does not reach algorithm
11 here in any setting tried; it is the quietest of the three on the PWM.
Without `--hw`, `bench.py run` still scores the four plants build 60 used, so
the table above reproduces; `--plants` can name the new one, `0929a11`.

## What it found on 26.08

Algorithm 12 ran 2.25 h at phase sd 41 ns in a ±70 ns limit cycle, while
algorithm 11 held 3.0 ns on the same board the same afternoon with an identical
detector noise floor (2.47 vs 2.45 ns). Replaying that oscillator reproduced it
— and identified the cause as configuration rather than control law: `MG` had
been set to 2.130, which is algorithm 11's `LG`, against the 31.3 LSB/ns that CT
measured. Everything else followed from that one entry, including the silent
swap of the limit table (`MF 0` used to mean "follow MG").

Phase sd, mean over five noise seeds:

```
                        BEFORE   AFTER    algo 11
  26.08 algo-12 window
    MG 0  (derived)      3.57     2.95      3.64
    MG 2.130 (as set)   53.81    21.06
    MG 31.3 (CT)         6.63     2.95
  26.08 algo-11 window
    MG 0  (derived)      4.62     4.01      7.39
    MG 2.130 (as set)   66.04    61.96
    MG 31.3 (CT)        16.41     4.01
```

## Cold starts on the board's own numbers (builds 65–66)

`coldstart.sh` asks what `run.sh` and `bench.py` never did: algorithm 13 left
to pull in on its own from far off frequency, with the picDIV unsynced — the
board's first start on build 64 (04.10), which swung the PWM from rail to rail
for an hour and a half. It runs railed cold starts at 0, ±300, ±800, ±1469,
±3000 and ±6000 LSB, three seeds each, on that board's numbers (`LC` 1041.1
ns/V, 1.8843 V, 1665 ns; `CT` 1239.78) with `LOOPSIM_CNT=1`, `LOOPSIM_GATE=1`
and `LOOPSIM_FULL100=1`, for two arm landings — around −450 ns, sd 150 ns
(04.10: −449 ns), and −665 ns, sd 110 ns (07.10: −555 to −824 ns in five arms)
— and, since build 66, on this board's own divider, ramp and reads (below),
and fails unless every run ends settled and on frequency. Given a second tree
it prints that one first:

```
tools/loopsim/coldstart.sh ../gpsdo_v108_b64      # build 64, then this tree (abridged)

   F0 LSB  build 64: settled after [s]   build 65: settled after [s]   (landing -450 ns)
       +0   223 144 227                  233 149 233
     +300   339 355 never                289 325 322
     +800   never never never            362 378 396
    +1469   never never never            421 421 411
    -1469   never never never            409 418 418
    +3000   never never never            440 458 398
    +6000   never never never            452 447 451
```

Three of its models had to change to see the faults at all. The counter
rounded each second's count to the nearest hertz, so below half a hertz the
100 s average read exactly zero and the loop's second measurement was blind —
the very range a cold start begins in. A divider landing never cleared the
rail: on a 3000 ns band the settle reading (1400 ns) is in band, so nothing had
set it, but on this board's 1665 ns one it is past the edge, and the harness
then kept a synced detector railed for the rest of the run. And the loop ran
from the first second, while the board runs it only once the 100 s average is
full: on that path algorithm 13 reads the frequency from a one-second EMA and
armed a 0.47 Hz start at ~14 s, before the EMA had caught up — a lucky arm the
board never makes. The first version of the table above came from that
harness and said build 65 settled within 12 minutes up to 3000 LSB and in 54 at
6000; the board's start on 07.10 (1498 LSB off: 4 arms, the detector
distrusted, no lock in 14 minutes) was not in it. With the gate the harness
replays that start almost second for second — minimum PWM 38377 at 263 s
against the board's 38395 at 264, first arm at 273 s against 273, 100 REJ by
400 s against 99, second arm at 410 s against 409 — and build 65 as first
written still settles every start in the table, but in up to 3338 s and with
up to six arms. The table above is build 65 after the repairs it led to
(`doc/TODO_v1.06.md`, entry 159 (o)): every start in 149–482 s, one arm each,
both landings.

Then build 65's own starts of 07.10 (11:49 and 17:33) began on frequency, from
the operating point the live store had kept, and took 17 and 22 minutes to
lock — and the table above, which build 65 passes, could not say why. It draws
each landing at random and reads the detector as a straight line, as noisy at
the edges as at the zero, with a fresh reading every second. The board's
divider moves its edge only by whole steps of its own clock, so a re-arm lands
where the last one did; its detector is an RC ramp, steepest below the zero;
its reading is noisier towards the edges; and away from the zero a third of
its seconds publish the last reading again. Since build 66 a third block
switches all four on (`LOOPSIM_RAMP=3.15`, `LOOPSIM_LANDQ=380:450`,
`LOOPSIM_EDGEN=12`, `LOOPSIM_KEPT=0.35`; a `LOOPSIM_KEPT0` set in the shell
goes into this block only):

```
tools/loopsim/coldstart.sh ../gpsdo_v108_b65      # build 65, then this tree (board block, abridged)

   F0 LSB  build 65: settled after [s]   arms       build 66: settled after [s]   arms
       +0   226 221 217                  1 1 1      263 266 277                  1 1 1
     +300   533 453 never                1 1 77     392 403 426                  1 1 1
     -300   511 never 328                3 77 1     409 426 364                  1 1 1
    +1469   436 557 never                1 1 77     473 486 499                  1 1 1
    -1469   37285 never 417              64 77 1    499 533 453                  1 1 1
    +6000   481 never 1254               1 77 5     526 554 576                  1 1 1
    -6000   503 never never              1 77 77    536 561 587                  1 1 1
```

Build 65 leaves 7 of the block's 33 starts unsettled; build 66 settles every
one in 263–587 s with one arm, and the first two blocks come out as build 65's
to within two seconds. Over 24 seeds at each of eleven offsets (0, ±300, ±800,
±1498, ±3000, ±6000 LSB), build 65
leaves 46 of 264 starts unsettled, with up to 78 arms; build 66 settles all
264, median 281–510 s by offset, worst 587 s, one arm each. The price is a
slower pull-in on frequency (263–277 s against 217–226 in the table), from a
rail that reads in band (the 3000 ns board, up to 70 s more at the median) and
with `CT`'s K over the plant's (up to 1.7 times as long) — `doc/TODO_v1.06.md`,
entry 163.

## Taking over from a steered holdover (build 72)

From build 72 a holdover can be steered by a model, which moves the code while
the loop stands aside. Algorithms 10 and 11 hold an absolute target (their
integrator is the code), so a loop that is told nothing puts back the code from
before the holdover in its first second. `LOOPSIM_HOLD=20000,21600` on the 29.09
night plant, a 6 h holdover, one seed:

```
                 model moved   loop's first second    worst |phase| next hour
                               rebase 1   rebase 0    rebase 1   rebase 0
  algorithm 10   +5.14 LSB     +0.00      -5.14        5.4 ns    10.3 ns
  algorithm 11   +6.14 LSB     +0.00      -6.14       11.8 ns    24.0 ns
  algorithm 12   +6.18 LSB     +0.00      +0.00        8.0 ns     8.0 ns
  algorithm 13   +6.17 LSB     +0.10      +0.10        1.4 ns     1.4 ns
```

Algorithms 12 and 13 move the code in steps from wherever it is and need
nothing; the firmware discards the hand-over for them. The firmware hands each
move over as the model makes it, not when the holdover ends: the control task
steps the loop before the model's tick, so a total handed over at the end
would reach algorithms 10 and 11 one step late (found in review, before the
build left). Without `LOOPSIM_HOLD` every table in this file reproduces as
before.

## Switching algorithms in mid-run (build 79)

Build 79 took the warm hand-over from Zsolt Zsiros's fork: algorithm 13 taking
over from a locked 11 or 12 starts from that loop's phase and 100 s frequency,
and algorithm 12 taking over from a locked 11 or 13 keeps the divider.
`switch.sh` settles the outgoing loop on the 29.09 night plant
(`LOOPSIM_CNT=1`, `LOOPSIM_FULL100=1`, as `coldstart.sh`) and switches at
t = 20 000 s, three seeds a switch; given another tree, it runs that one first:

```
tools/loopsim/switch.sh ../gpsdo_v110_b78        # build 78, then this tree (abridged)
                worst |phase| [ns]       largest DAC move [LSB]     arms
                build 78    build 79     build 78     build 79
  11 -> 13      2.0-4.1     2.0-2.2      19.5-46.4    10.6-21.3       0
  12 -> 13      2.9-9.2     2.9-7.2      25.4-47.7    10.7-22.2       0
  11 -> 12      5.7-6.5     the same     4.7-6.5      the same        0
  13 -> 12      5.1-12.8    the same     4.1-5.1      the same        0
```

The switches to 12 come out the same because a loop locked near zero hands
over a phase inside algorithm 12's acquisition threshold, where build 78 did
not arm either; the change there is for a locked loop that hands over more.
Without `LOOPSIM_SWITCH` every table in this file reproduces as before.

## It is also how a change gets rejected

Two repairs were written for the 26.08 fault and only one shipped.

The zero-crossing test fired zero times in that log because the phase took
810–3283 s to change sign after each correction against a 300 s give-up window.
Replacing that window with "hold the arm while the phase is still coming home"
is the obvious repair, and it measures **worse** on the longer plant (4.01 →
6.76 ns) because on a drifting board a phase creeping toward zero is often the
oscillator rather than the correction. The long returns were the *symptom* of a
gain 15× too small, not a fault in the constant. It is not in the tree.

A second guard — arm the crossing only when the accumulator's extrapolated phase
agrees in sign with the phase on the pin — measured as buying nothing (pull-in
identical, holding worse) and is not in the tree either.

Both are written up in the comments at their sites, because a rejected repair
that leaves no trace gets proposed again.
