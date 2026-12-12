# uartsim — does the firmware recognise its own GPS?

`detect_nmea_baud()` picks the GPS baud rate by listening, and
`detect_gps_baud()`, when nothing was heard, by polling. The question both have
to answer is *"is this port carrying the receiver's own data, at this rate?"*,
and the tempting cheap answers — "a `$` arrived", "a byte arrived" — are wrong
in a way no code review catches, because what garbage a mismatched baud rate
makes depends on the ratio of the two rates and on nothing you can see in the
source.

So it is simulated instead: real sentence text, and a receiver's UBX answer to
the probe, through an 8N1 transmitter at one rate, a bit-sampling receiver at
another, and the resulting bytes handed to **the actual C function compiled
out of `gpsdo_gps.cpp`** — `rx_talks()` (build 72; `nmea_sentence_ok()`
before it) — not a Python imitation of it. `extract.py` copies it verbatim,
with `nmea_hexdig()` and the two byte checkers; re-run it after touching any
of them.

```
python3 extract.py
g++ -O1 -o /tmp/nmeachk harness.cpp
python3 run_matrix.py          # exit 0 = clean
```

## What it found

Across all 25 pairs of {9600, 19200, 38400, 57600, 115200}:

| criterion | false detections |
|---|---|
| a single `$` byte | **38400 heard at 57600 — 24 runs out of 24** |
| any byte (the probe, and the check after the switch to 38400, before build 72) | **every pair off the diagonal** |
| complete sentence, valid checksum | none |
| whole UBX frame, valid checksum (build 72) | none |

At an integer ratio each transmitted bit becomes several received bits, so the
garbage is runs — 0x80, 0xE0, 0xFE — and `$` (0b00100100, which needs
alternation) cannot form. At 1.5:1 it forms every time. That one pair is why
the criterion is a checksum and why the candidate order is no longer
load-bearing; `run_matrix.py` keeps the case as a live regression check rather
than a comment.

Garbage is still bytes, though, and every mismatched pair makes some: the
probe's answer sent at 9600 gives 228 of them at 38400, at 115200 19. Until
build 72 the active probe and the check after the switch to 38400 took any
byte for the receiver's answer. They take a whole frame now — the sync, a
length up to 100, the payload, both checksum bytes — or a whole sentence, and
`run_matrix.py` checks both kinds of stream, each with the bytes a framing
error spoils dropped, as a textbook receiver does, and kept, as the STM32 core
does (its HAL reads the byte in before it reports the error): the true rate
found in every run, never another, and never a sentence taken for a frame or
the other way round.

## Window length

A 1 Hz stream means the listening window must span a whole period plus the
longest sentence. Probability that a complete sentence lands inside the window,
computed over a uniformly random start phase:

| window | 9600 | 19200 | 38400 | 57600 | 115200 |
|---|---|---|---|---|---|
| 350 ms | 60% | 48% | 41% | 39% | 37% |
| 600 ms | 85% | 73% | 66% | 64% | 62% |
| 900 ms | 100% | 100% | 96% | 94% | 92% |
| **1100 ms** | **100%** | **100%** | **100%** | **100%** | **100%** |

(chatty module, six sentences; a GGA+RMC-only module is 35% / 60% / 90% / 100%.)

At the old 350 ms the sweep missed the true rate about half the time and fell
through to the active probe. `NMEA_SWEEP_WINDOW_MS` is 1100.

## What this does not test

The stubs model an 8N1 line and a textbook sampling receiver. Real hardware
adds clock tolerance, noise and the STM32 USART's own majority-vote sampling,
all of which make the mismatched case *less* likely to produce valid data, not
more. Nothing here exercises the actual USART or the RX ring buffer. The whole
probe, the set-up and the switch to 38400 run in
`tools/hosttests/gpsrestart_test.cpp`, against a simulated receiver at each of
the five rates.
