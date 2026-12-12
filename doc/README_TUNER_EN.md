# GPSDO Tuner

**English** | [Polski](README_TUNER_PL.md) | [Español](README_TUNER_ES.md)

📄 PDF: [English](README_TUNER_EN.pdf) · [Polski](README_TUNER_PL.pdf) · [Español](README_TUNER_ES.pdf)

📖 [Project home](../README.md) · [README](README_EN.md) · Manual: [MD](MANUAL_EN.md) · [PDF](MANUAL_EN.pdf)

A desktop console for tuning the loop live and watching what it does: three
scrolling plots, one tab per parameter group, and a manual command box for
anything the tabs do not cover.

It is a **tuning aid**, not a measurement instrument — see *Limitations* below
before drawing conclusions from what it shows.

---

## Requirements

**Python** 3.9 or newer, plus four packages:

```
pip install PySide6 pyqtgraph pyserial tzdata
```

| Package | Used for |
|---------|----------|
| PySide6 | the Qt user interface |
| pyqtgraph | the live plots |
| pyserial | talking to the board |
| tzdata | the **Generate gpsdo_tz_table.h** button only |

`tzdata` is optional if you never press that button, and on Linux or macOS the
system already provides the same zone data. On Windows it is the only source,
since no IANA database ships with the OS. Refresh it later with
`pip install -U tzdata`.

Run with `python gpsdo_tuner.py`, or double-click it on Windows: the console
window that opens is minimised to the taskbar automatically, and stays
available in case a traceback needs reading.

---

## A port across the network (build 79)

The tuner can reach the board through a serial port that is shared across the
network: ser2net on a computer the board is plugged into, or a serial bridge on
an ESP module (esp-link, for one) wired where the HC-06 goes. Pick **Network
port (ser2net, ESP bridge)…** at the end of the port list, give the host, the
TCP port and how the server speaks — raw TCP (`socket://`) or RFC 2217
(`rfc2217://`) — and press **Connect**. The URL can also be typed straight into
the port box: `socket://host:port` or `rfc2217://host:port`. A network port
that has connected once is listed after this computer's ports from then on, the
latest first, and a URL typed in stays in the box through **Refresh**.

Over raw TCP the serial port's speed is set at the server: 57600 8N1 for the
board's Bluetooth port (PA2/PA3), while the USB port takes any. Over RFC 2217
the tuner sets it from **Baud**. If the server is not there, the status bar says
why, as for a port that cannot be opened. Network ports come from Zsolt Zsiros's
fork of this firmware (ZsZs73).

---

## Version matching

The tuner carries a `TOOL_VERSION` tracking the firmware release it was written
for. On connect it reads the board's own version and compares:

**Match** — the status bar shows the board's whole identity, as far as it
offered one:

```
connected — firmware v1.10.77rt  2026-12-01 10:59  CRC 6BF4FFFE
```

The three facts answer different questions. The **version** says which protocol
the tuner is talking. The **build** — in the name from build 56 on, `.73rt`
(build 56 itself wrote `-rt56`); older firmware (`v1.07-rtos`) sends it
separately and the line shows `build N` — and the compile time say which source
tree it came from. The **CRC** says which binary is actually running, and it is
the only one that cannot be stale — the board computes it from its own flash at
boot, so it stays honest even when the Arduino builder reuses an object file and
the timestamp does not. Everything past the version is optional: an older
firmware answers `V` with the name alone and the line simply says less.

**Mismatch** — the status bar and the Raw monitor both say so.

A mismatch is not fatal and the tuner will still talk to the board, but expect
fields to read oddly or commands to be rejected: an older tuner does not know
about newer telemetry, and a newer one may send verbs the board has never heard
of. Use the pair that shipped together.

---

## Tabs

| Tab | Purpose |
|-----|---------|
| **PID algo 3-9** | One page per algorithm, picked at the top as on the LTIC tab (build 72), with its name, a few words on what it does and only the settings it takes: Kp / Ki / Kd / I_LIMIT for 3-7, I_LIMIT and the blend's `BC` / `BS` for 8, I_LIMIT and `NS` for 9. What the board gave at connect fills the boxes as an algorithm is picked |
| **LTIC (algo 10-13)** | One page per algorithm, picked at the top (build 72). 10: per-stage PID for the three-stage phase loop, plus the detector calibration and the damping-average window (`FAD` / `FAL`, per stage); 11: the continuous-PI parameters (`LG`, `LD`, `LTC`, …); 12: the two scalars (`MG`, `MR`) and the eleven per-level phase limits; 13: the Kalman filter's `KR`, `KQ`, `KT`, `KC` and `KF`, and what `KL` says. Picking a page sends nothing and follows the board when it changes algorithm; **Make active** sends `LA`, after asking |
| **Calibration** | The detector constants (`LNV`, `LZO`, `LRN`, `LCV`, `LAT`, `LIV`, `LPOL`): Read (`LL`), Save (`ES LTIC`). Under them, read only (build 72), the EFC span jumper as `SPAN` reports it: the position it is in and, for FULL and REDUCED, what `CT` measured there — K in mHz/LSB and in LSB/Hz, and the null — with their ratio and the code pair; read at connect, and again after a `SPAN:` message or the end of a `CT` |
| **GNSS** | The receiver and its survey-in (build 72): systems, signals (build 75), masks, delays, the faults that start a holdover, `SV` / `SVT` / `SVA`; **Send and restart**; what the module says |
| **Raw monitor** | Everything the board sends, unparsed |
| **Help** | The full firmware command reference, in the algorithms' own order |

The tabs sit in rows (build 72), as many as the window's width needs, so a new
tab never hides behind a pair of scroll arrows; each tab keeps its place when
another is chosen — the rows do not swap round as Windows' own rows of tabs do.
`Ctrl+Tab` and `Ctrl+Shift+Tab` step through them.

Under the tabs a command line sends any firmware command as it is typed. The
three buttons beside it (build 79) send `H` — the firmware's command list — and
`RP` and `RR`, which pause and resume the 1 Hz report: a long reply then reads
without report lines between its own, and the plots and panels stand still
until `RR`.

Every parameter group is read on connect, so the panels start populated rather
than empty — once the board has finished starting. A board that has just been
reset (its USB port comes back with it, and the firmware waits up to 3 s for
the PC) is read when its first report has arrived and no start-up line has come
for 1.5 s (with no report at all, no PPS yet, after 8 s without one), so the
replies do not land among its boot lines; one already running is read 1.5 s
after the connect. A reset seen while connected (over Bluetooth or a UART
adapter the link survives it) has it read again the same way. The tabs follow
the algorithm numbers. Commands that describe the board rather than a loop — the
output-path scales (`DV`, `AV`, `VS`), the backlight (`BL`) — have no tab of
their own: they go through the command box, and the **Help** tab documents them
with the rest. The EFC span jumper is set on the board itself: the
**Calibration** tab shows what `SPAN` says of it (build 72), and `SPAN CLR` goes
through the command box.

Commands go to the board one at a time, at least 150 ms apart, from a button
and from the command box alike (build 72): a series — **Read all** on the
algo 12 page is 15 commands — takes two to three seconds, and the board answers
each one before the next arrives. Written in one go, as before, the last of a
series could go unanswered.

### The GNSS tab (build 72)

The receiver, from the tuner: the settings in the manual's section 4.8 — the
systems (`GNSS`), the elevation mask and the C/N0 floor (`GE`, `GC`), the cable
and user delays (`CD`) and the faults that start a holdover (`GI`) — and the
survey-in's (`SV`, `SVT`, `SVA`). A *module's own* or *build default* box
beside a setting sends its `OFF` or `DEF`. The tab needs firmware build 72 or
later (released as v1.10); an older one answers `Unknown command`, and the tab
says so.

With the systems left to the module (*module's own*), their boxes show the ones
it uses, as `GI` reports them (build 75; until then GPS alone). **Signals**
(build 75) has a row for each system: its L1 signal, always on, and a box for
each of its other signals — L2C, L5, E5a, E5b, B2, B2a, QZSS L1S — open only
when the module has that signal. SBAS (build 76) has no kept L1: its L1CA is a
box like QZSS L1S, sent only when ticked — a timing module comes with SBAS off.
A module that reports none (a u-blox 6, 7 or 8, or a board before build 75)
leaves them all closed. *module's own* there sends `GSIG OFF`; otherwise the
boxes go as `GSIG`, e.g. `GSIG GPS_L2C,GAL_E5B` (manual 4.8). A change of
signals restarts the module's tracking.

It fills itself from the report `GI` prints: on connect, with **Read**, and
after a restart. **Send and restart** lists what it will send — only the
settings that differ from what the board holds, each saved on the board as it
is set — asks, sends them and restarts the module (`GR`) with the start chosen
beside it: **Hot start** keeps what the module knows of the sky and is back in
seconds, **Warm start** forgets the ephemerides, **Cold start** forgets
everything (u-blox's advice after switching a system off). The loop holds over
until the module is back; it is set up again as at boot, and a new survey-in
starts with the tab's limits, in navigation mode until it is done — unless the
module kept Time Mode through the restart and the limits have not changed
(build 74). **Restart only** restarts the module and sends nothing. The status
line says when the module is back, and what the board said meanwhile is under
the report. A `GR` typed in the command box is followed the same way (build 75;
until then only the tab's own restarts were).

When the board finds that the module has lost its settings by itself and sets it
up again (build 72, manual 4.8), the tab follows it as it follows a restart: the
status line says so, what the board says meanwhile goes under the report, and
`GI` is read again after it — the settings in the tab stay as they are, changes
not yet sent included. **Last restart** also says when that last happened and
why.

**What the module says** shows the module, its firmware and protocol
(`MON-VER`), the antenna, the jamming and spoofing states, the faults that are
on, what the module runs now, the survey-in, the last restart and the
satellites in use. The position is never shown: the satellites are the
telemetry's count and HDOP alone, and every line on the tab goes through the
filter of **Redact position**, whatever that box says.

---

## Plots

Three panes, updated once per second. What the upper two show depends on which
algorithm the board reports:

| | Algorithms 10 / 11 (LTIC) | Algorithm 12 | Algorithm 13 | Algorithms 0-9 |
|---|---|---|---|---|
| Top | Phase `dph` (ns) | Phase error `ph` (ns) | Phase **estimate** `ph` (ns) | Learned drift (LSB) |
| Middle | Detector `Vphase` (V), with band guides | Commanded control voltage `Vcmd` (V) | Detector `Vphase` (V), with band guides | Commanded control voltage `Vcmd` (V) |
| Bottom | Frequency error (Hz) | Frequency error (Hz) | Frequency error (Hz) | Frequency error (Hz) |

Only the LTIC loops have a phase detector, so under any other algorithm those
two panes would sit empty for the entire session. They are repointed instead,
and the titles follow automatically — no setting to change.

Algorithm 12 gets its own pairing rather than borrowing either of the others: it
does not use the self-learning feed-forward, so the drift trace would be flat,
and its phase comes straight from the detector rather than through a loop
filter, so it is not the same quantity `dph` plots. The detector band guides
come down whenever the middle pane is showing a control voltage instead.

The control voltage drawn is the one **commanded**: `Vcmd` = PWM code / 65536
× `DV`, with `DV` read from the board at connect. The ADC read-back `Vctl`
carries about 1 mV of noise — some twenty LSB of the code — while a settled
loop moves the code by one or two, so a `Vctl` pane showed the ADC rather than
the loop. `Vctl` is still in the live fields and the log.

Algorithm 13 plots what the Kalman filter BELIEVES the phase to be rather than
this second's reading — that estimate is the whole point of having a filter —
and puts `Vphase` underneath it, because the question this loop most often
raises is whether the detector is alive at all. It fell through to the 0-9
pairing at first, so the top pane was labelled "Learned drift" over a series
algorithm 13 never sends.

### Span and Follow

**Span** sets how much history is visible: 1 min, 5 min, 15 min, 1 h, or *all*.
With a span selected the trace scrolls leftwards at a constant scale instead of
the axis stretching to cover the whole buffer.

**Follow live** keeps the window pinned to the newest sample. Drag or wheel any
plot and it unticks itself, handing the axis to the mouse so the whole buffer
can be explored; tick it again — or change the Span — to jump back to live.

**Clear plots** discards every buffered sample and restarts the time axis at
zero — useful after a false start, and quicker than restarting the tool and
losing the connection with it. It clears the buffers as well as the traces, so
nothing scrolls back into view afterwards.

**About** replays the boot animation, for no reason beyond the pleasure of it.

### Light and dark (build 72)

**Theme**, at the end of the same bar, sets the window's colours. **Auto**
follows the system's default app mode, light or dark; **Light** and **Dark**
hold whatever the system says. Windows 11 gives the tuner its dark mode by
itself and Windows 10 does not: there the tuner draws the dark one itself,
title bar included. The choice is remembered for the next start (in
`%APPDATA%\jmnlabs\gpsdo_tuner.ini` on Windows); the plots are dark in either.

### Maximising a plot

Click on any plot and it takes the whole window: the other two plots and the
control pane go. Click it again, or press Esc, and everything comes back as it
was. Only a click does it — a drag still pans, the wheel still zooms and the
right button still opens the plot's own menu.

### When the board's flash check fails

From firmware build 72 the board checks its own program at boot (manual,
2.6). If the check fails, the board stops before it starts anything and the
tuner shows a warning, once: upload the firmware again. The details are in the
Raw monitor, where typing `RUN` starts the firmware anyway, at your own risk.

### Settings backup and restore

**Backup…** and **Restore…**, beside Connect, keep the board's settings in a
file. They need firmware build 72 or later, released as v1.10 (the `EB` and `EL`
commands).

**Backup…** asks the board for its stored settings record — every setting,
the `CT`, `LC` and span calibration included — and saves it as a small text
file: a few comment lines, then the record as the board printed it, with its
length and CRC. It is what is *saved* on the board; a change you have not
saved (`ES`) is not in it. The learned drift and the last DAC code are live
data, not settings, and are not in it either.

**Restore…** reads such a file, checks it whole (a damaged file is refused
before a byte is sent), shows what it is and asks. Each line is sent only
when the board has acknowledged the one before, and the board writes nothing
unless the length and the CRC match at the end. It then recalls the settings,
the DAC code saved with them by `ES` included — a step for a loop that is
running, so restore while nothing is being measured — and the tuner offers a
restart (`RB`); declined, it reads the board's parameters again once the recall
is over. The record holds the calibration of
the board it came from: restored to another board, run `CT` and `LC` there.

---

## Limitations

**History is capped at one week.** The tuner holds 604 800 samples at the
1 Hz telemetry rate. Anything older is discarded as new data arrives and cannot
be recovered; nothing on the plots is written to disk. The buffers are arrays of
doubles rather than lists of Python floats, so a full week of every series costs
about 82 MB of host RAM instead of 406 — and nothing is preallocated, so a
five-minute session still costs kilobytes.

**The plots are not a logger.** Plotted data lives in memory only and is lost
when the window closes. Use **Start logging** (Raw monitor tab) for anything you
intend to keep — see below.

### What logging writes

The dropdown beside **Start logging** chooses the format, and it is fixed for
the life of the file:

| Setting | Writes | About a week |
|---|---|---|
| **Full log** | every received line, exactly as printed, to `gpsdo_YYYY-MM-DD_HH-MM-SS.log` | ~217 MB |
| **CSV only** | one row per telemetry second, analysis columns only, to `…​.csv` | ~65 MB |
| **Both** | the same capture written to both files | ~282 MB |

Both are opened line-buffered next to the script, so a run that ends badly
leaves usable data rather than an empty file of unflushed buffers.

The **full log** is the raw telemetry text — everything the board said,
including CLI replies and boot banners. It is what to send someone who is going
to look at the run rather than compute from it, and it is the only format that
preserves anything the CSV has no column for.

The **CSV** is for computation: `pandas.read_csv` and `numpy.loadtxt` both read
it with default settings, since the two provenance lines start with `#`. The
columns are what every analysis of these logs has actually needed, not
everything the firmware prints:

```
utc, up_s, algo, state, dph_ns, cpu_pct, qerr_ns, vphase_v, pwm, f10, f100,
ph_ns, level, corr, sig_ns, zc, est_ns, bmp_c, sat, hdop,
bmp_hpa, aht_c, ina_ma, lm75_c
```

`ph_ns`, `level`, `corr`, `sig_ns`, `zc` and `est_ns` come from the loop's Learn
line: algorithm 12 fills all six, algorithm 13 only `ph_ns` and `sig_ns` (its
phase estimate and how sure it is of it), and under any other algorithm they
stay empty; `f100` is empty until the 100 s window has filled. An empty cell
always means *that field was absent from that second's telemetry*, never zero.

Three columns deserve a note:

- **`up_s` is trustworthy only from firmware v1.06 onwards.** Measured over
  75 055 blocks captured under v1.05: UTC advanced by exactly one second every
  single time, while the uptime counter repeated or skipped a second 118 times
  (0.16 %) and gained 12 s over 20.8 h. It was counted from a free-running MCU
  timer that runs about 159 ppm fast; v1.06 counts it from the PPS instead. The
  tuner writes both columns exactly as received and repairs neither — a logger
  that quietly fixes its input is not one you can use to find this sort of
  thing — so for a capture from v1.05 or earlier, use `utc`.
- **`hdop` is not always a number.** A LEA-T that has completed survey-in prints
  `HDOP:TIME`, and that flag is the more useful of the two facts — it is the
  mode in which the 1PPS is worth trusting. Parse the column with
  `errors="coerce"` if you want it numeric.
- **`vphase_v`** is the raw detector ramp voltage, and the only column that
  reveals a railed phase detector. `dph_ns` derived from a railed ramp looks
  like an ordinary number.

Left out on purpose: `Vctl` (it is `pwm` through an RC network, and `pwm` is the
exact figure), the humidity and the INA's volts (across every capture so far
they have never moved enough to explain anything). The last four columns are in
since build 72, because the holdover model learns from them: `bmp_hpa` is the
BMP280's pressure as printed (with your `PO` offset), and `aht_c`, `ina_ma` and
`lm75_c` are the sensors `HM X` can take as its second input. A sensor that is
not fitted prints zeros, so an all-zero reading goes in as an empty cell —
`bmp_c` included — and `lm75_c` is empty wherever no LM75 answers. **There are
no position columns at all**, so a CSV is redacted by construction whatever the
checkbox says.

**Redact position** (beside the logging button, on by default) applies to the
**full log** — the CSV has no position columns to redact. It replaces the
receiver's `Lat` / `Lon` / `Alt` with placeholders **in the saved file only** —
the Raw monitor and the plots keep showing your real fix. Satellite count, HDOP
and the TIME flag stay: they are diagnostic and say nothing about where you are.

Since build 67 it also catches a position line damaged on the way — one that
lost its first characters or ran into the next line (the serial link drops a
byte now and then, and two such lines once went through whole): any number
after a `Lat:` or `Lon:` label, even one that lost its integer digits, the
numbers just before `Lon:` and `Alt:`, labels run onto the line before, and,
on a line carrying the report's own words, every number shaped like a
coordinate (four to seven decimals). `tools/redact_test.py` checks that, and
that nothing else in the telemetry changes.

A telemetry log is the thing that ends up on a forum or in the hands of whoever
offered to measure your board, and every second of it carries a fix to six
decimal places — about ten centimetres. Scrubbing it afterwards works but
depends on remembering, and the once it is forgotten is the once the file has
already been sent. The setting is fixed when the file opens and the box greys
out until logging stops, so a log is wholly redacted or wholly not; a file
redacted in parts reads as safe at a glance and is not. Either way the log says
which it is, on its second line.

**Generate gpsdo_tz_table.h** rebuilds the firmware's timezone table from this
machine's IANA data and writes `gpsdo_tz_table.h` next to the script. It replaces the
old `gen_tz_table.py`, so the tuner is now the only script to keep.

Zone data comes from the system database on Linux/macOS, or from the `tzdata`
Python package — which is how it works on Windows, where no IANA database ships
with the OS. If the button reports no data, run `pip install tzdata`; to refresh
it later, `pip install -U tzdata`. The generated header records which IANA
release it came from, where that can be established.

> IANA itself publishes *source* that needs the `zic` compiler, so downloading
> from them directly would not help — the `tzdata` package is the same data
> already compiled.

**The Raw monitor pane holds only the last ~2500 lines** (under five minutes at
the telemetry rate). That is a display limit, not a logging one: once logging is
started the file gets everything regardless of what the pane still shows.

**Resolution is the telemetry rate.** One sample per second, so anything faster
than about 2 s is invisible: a fast limit cycle or per-PPS jitter will not show
up, and what you see has already been averaged inside the firmware.

**The plots need the human-readable report.** The tab-delimited report (`RD`)
is neither plotted nor written to the CSV. A board switched to it keeps
reporting every second, so the tuner looks connected and draws nothing; the
state label then reads `RD`, in red. Type `RH` for the plots. To plot and log at
once, stay in `RH` and use **Start logging**: a full log keeps every line the
board prints.

**Test mode.** While the board is in test mode (`TEST ON`, firmware build 72:
the loop off, the DAC by hand, nothing written to the flash), the state label
reads `TEST`, in red, and the board refuses whatever would write the flash — a
Save, a calibration, a setting that saves itself — until `TEST OFF` (manual,
4.10).

**One connection at a time.** The serial port is exclusive. Close any other
terminal on the same port first, and remember the tuner holds it while open.

**The plots trust the board.** Values are parsed from the telemetry text as
sent. If the firmware reports a stale or wrong figure, the tuner draws it
faithfully — it does not cross-check anything.

**Writes are not persistent.** Setting a parameter changes it in RAM only.
Loop-tuning parameters need an explicit `ES` (the reply names the exact
command); preferences save themselves and say so.

---

*Part of GPSDO FreeRTOS — [firmware manual](README_EN.md) · [changelog](CHANGELOG_EN.md) · [repository](https://github.com/jmnlabs/GPSDO_FreeRTOS)*
