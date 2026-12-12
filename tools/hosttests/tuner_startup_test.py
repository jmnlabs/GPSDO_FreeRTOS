#!/usr/bin/env python3
"""tuner_startup_test.py - when the tuner reads the board (build 72).

On connect, and after a reset seen while connected, the tuner reads every
parameter its panels show. StartupGate in gpsdo_tuner.py decides when: once
the board has finished starting. The class is lifted out of the file as it
stands (it needs neither Qt nor a clock of its own) and fed here with a
board's start-up line by line, at the times the lines would arrive. The
lines are the firmware's own, the report a made-up one with no position.

    python3 tuner_startup_test.py [path to gpsdo_tuner.py]
"""
import os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
src = open(path, encoding="utf-8").read().replace("\r\n", "\n")
a = src.index("class StartupGate:")
b = src.index("# ------------------------------------------------------------------------------\n# Main window")
ns = {"re": re}
exec(src[a:b], ns)
Gate = ns["StartupGate"]

ok = bad = 0
def check(cond, what):
    global ok, bad
    if cond: ok += 1
    else: bad += 1; print("  FAIL  " + what)

BANNER = ["================================================",
          "GPSDO v1.09.72rt compiled 2026-11-11 00:02:56  build 72",
          "image CRC32 CF75AFD9  (333576 bytes of flash)",
          "Type H = help  SW = stack diagnostics",
          "================================================",
          "Reset cause: PIN/NRST"]
SETUP_A = ["Flash check: OK - image CRC32 CF75AFD9, as recorded after the upload",
           "Flash ring: sector 7 ready", "Settings: recalled from flash ring",
           "Live store: LRN + LC applied from flash ring",
           "Initial PWM=40940 algo=13 time_offset_min=0", "GPS init: probing baud rate..."]
SETUP_B = ["GPS: NMEA traffic at 38400", "GPS: sending UBX config at 38400 baud",
           "UBX: CFG-NAV5 ACK", "LEA-T: starting survey-in (Time Mode)",
           "LEA-T: survey-in command accepted", "GPS init done",
           "Hardware configured, creating RTOS objects...", "Timers started",
           "Starting FreeRTOS scheduler"]
TASKS = ["HW: AHT10/AHT20 sensor    OK  (I2C 0x38)",
         "TFT: init start (SPI1 PA5/PA7, CS=PB13 DC=PB12 RST=PB15)",
         "HW: BMP280 sensor         OK  (I2C 0x77)", "HW: INA219 sensor         OK  (I2C 0x40)",
         "TFT: data sprite (1-bit) created",
         "HW: TFT 480x320 ILI9488    enabled (SPI1, UNTESTED, write-only)",
         "HW: HT16K33 clock display OK  (I2C 0x70)", "GPS fix acquired"]
FAILED = ["================================================",
          "FLASH CHECK FAILED - THE FIRMWARE HAS STOPPED",
          "  image CRC32 now 1A2B3C4D, recorded after the upload CF75AFD9",
          "To start this image anyway, at your own risk: type RUN and Enter.",
          "================================================"]

def report(up):
    return ["Up: 000d 00:%02d:%02d  UTC: 11/11/2026 11:%02d:%02d" % (up // 60 % 60, up % 60, up // 60 % 60, up % 60),
            "Lat: --.------ Lon: --.------ Alt: ---m Sat:9 HDOP:0.93",
            "Freq: 10000000 Hz", "PWM:40940  Vctl:1.803V  KAL ",
            "Learn: algo=13 (kalman) ph=-0.3ns f=8.91ps/s sig=0.68ns R=1.62 rej=113 arm=1 qErr=-5.0ns",
            "BMP:42.5C 992.1hPa  AHT:41.9C 9.5%%rH  INA:4.92V 221mA  Vphase:1.879V dph:-0.6ns  CPU:%d%%" % (20 + up % 9)]

def svin(d): return "LEA-T: svin dur=%ds acc=%dmm valid=0 active=1" % (d, 3400 - 15 * d)
def at(t, lines): return [(round(t + 0.002 * i, 4), l) for i, l in enumerate(lines)]

def boot(t0=0.0, probe=1.2, reports=True, until=40.0):
    """A board starting at t0; returns the events and the last start-up line's time."""
    ev = at(t0, BANNER) + at(t0 + 0.1, SETUP_A)
    t = t0 + 0.1 + probe
    ev += at(t, SETUP_B) + at(t + 0.4, TASKS)
    last = t + 0.4 + 0.002 * (len(TASKS) - 1)
    t += 0.9; k = 0
    while t < t0 + until:
        ev += at(t, [svin(52 + k)])
        if k == 0: last = t                       # the first svin is new, the rest repeat
        if reports: ev += at(t + 0.3, report(3 + k))
        t += 1.0; k += 1
    return ev, last

def when(events, until, arm=0.0, step=0.05):
    """The first tick at which the gate says the board has finished starting."""
    g = Gate(); g.arm(arm)
    events = sorted(events); i = 0; t = arm
    while t <= until + 1e-9:
        while i < len(events) and events[i][0] <= t + 1e-9:
            if Gate.is_boot(events[i][1]): g.arm(events[i][0])     # as the tuner does
            else: g.feed(events[i][1], events[i][0])
            i += 1
        if g.due(t): return round(t, 2)
        t = round(t + step, 6)
    return None

near = lambda x, want: x is not None and want - 1e-6 <= x <= want + 0.06

# a board that is starting: after its last start-up line + QUIET_S, not before
ev, last = boot()
d = when(ev, 20)
check(near(d, last + Gate.QUIET_S), "boot: due %.2f s after the start, last start-up line %.2f s" % (d or -1, last))
check(not any(Gate.is_boot(l) for t, l in ev if t > 0.05 and l != "Reset cause: PIN/NRST"), "boot: one boot marker")

# a board already running: QUIET_S after the connect
ev = [(0.01, "Vphase:1.890V dph:-1.9ns  CPU:31%")]          # the tail of a report the connect cut
for k in range(10): ev += at(0.6 + k, report(5000 + k))
check(near(when(ev, 10), 0.01 + Gate.QUIET_S), "running board: due QUIET_S after the connect")

# ...with the survey-in status every second: it repeats, it does not hold the read
ev = []
for k in range(10): ev += at(0.2 + k, [svin(100 + k)]) + at(0.5 + k, report(100 + k))
check(near(when(ev, 10), 0.2 + Gate.QUIET_S), "survey-in: a repeating status counts once")

# a report's own lines are not start-up lines; a line 0.5 s after it is
g = Gate(); g.arm(0.0)
for t, l in at(1.0, report(10)): g.feed(l, t)
check(g.t_last == 0.0 and g.report, "the lines of a report block are not start-up lines")
g.feed("KAL: from CT/LC  res 0.84ns", 1.5)
check(g.t_last == 1.5, "a line half a second after the report is one")

# no receiver: 5.75 s of silence in setup(), then no PPS and no report at all
ev = at(0, BANNER) + at(0.1, SETUP_A)
ev += at(5.85, ["No GPS response at %d" % x for x in (38400, 9600, 19200, 57600, 115200)])
ev += at(7.7, ["GPS baud detect failed, defaulting to 9600", "GPS init done", "Starting FreeRTOS scheduler"])
ev += at(8.1, TASKS[:-1]); last = 8.1 + 0.002 * (len(TASKS) - 2)
d = when(ev, 30)
check(near(d, last + Gate.NOREPORT_S), "no receiver: due NOREPORT_S after the last start-up line (%.2f)" % (d or -1))
check(when(ev, 5.8) is None, "no receiver: not during the baud probe's silence")

# the same probe with a receiver behind it: the reports decide
ev, last = boot(probe=5.75)
check(near(when(ev, 20), last + Gate.QUIET_S), "long probe: due after the start-up, not during the probe")

# stopped by the flash check: never, not even at MAX_S; after RUN, once it reports
ev = at(0, BANNER[:-1] + ["Reset cause: PIN/NRST"])
for k in range(4): ev += at(0.1 + 15 * k, FAILED)
check(when(ev, 45) is None, "flash check failed: not read while the board is stopped")
ev2, last = boot(t0=50.0)
ev += [(t, l) for t, l in ev2 if not Gate.is_boot(l) and l not in BANNER]
ev += [(50.0, "Flash check: RUN - starting a firmware that failed its flash check")]
check(near(when(ev, 70), last + Gate.QUIET_S), "flash check failed: read after RUN and the start-up")
ev = at(0, BANNER[:-1] + ["Reset cause: PIN/NRST"]) + at(0.1, FAILED)
ev += at(20.0, ["Flash check: RUN - starting a firmware that failed its flash check"] + SETUP_A[1:])
ev += at(21.0, TASKS[:-1]); last = 21.0 + 0.002 * (len(TASKS) - 2)
check(near(when(ev, 45), last + Gate.NOREPORT_S), "flash check failed, RUN, then no report: the long wait, not for ever")

# a reset while waiting starts the wait again
ev, _ = boot(until=4.0)
ev2, last = boot(t0=3.0)
ev = [e for e in ev if e[0] < 3.0] + ev2
check(near(when(ev, 20), last + Gate.QUIET_S), "a second reset: the wait starts again")

# tab-delimited reports (RD) are reports
ev = [(0.6 + k, "%d\t11/11/2026\t11:16:%02d\t000d 00:00:%02d\t10000000\t40940" % (k, k, k)) for k in range(10)]
check(near(when(ev, 5), Gate.QUIET_S), "RD: tab reports count as reports")

# a board that never stops printing new lines: MAX_S
ev = [(0.5 + k, "event " + chr(65 + k % 26) * (1 + k // 26)) for k in range(40)]
for k in range(40): ev += at(0.8 + k, report(2000 + k))
check(near(when(ev, 35), Gate.MAX_S), "backstop: due at MAX_S")

# the marker, and the gate's own state
check(Gate.is_boot("Reset cause: SOFTWARE PIN/NRST") and Gate.is_boot("Reset cause: POWER-ON/BROWN-OUT PIN/NRST"),
      "every reset cause is a boot")
check(not Gate.is_boot("GPSDO v1.09.72rt compiled 2026-11-11 00:02:56  build 72")
      and not Gate.is_boot("Flash check: OK - image CRC32 CF75AFD9, as recorded after the upload"),
      "the V reply and the flash check are not")
g = Gate()
check(not g.due(100.0), "a gate never armed is never due")
g.arm(0.0); g.feed("HW: BMP280 sensor         OK  (I2C 0x77)", 0.5); g.disarm()
check(not g.due(50.0), "a disarmed gate is never due")
g.arm(10.0)
check(g.t_last == 10.0 and not g.report and not g.shapes and not g.halted, "arm() starts from nothing")

print("tuner startup: %d/%d" % (ok, ok + bad))
sys.exit(1 if bad else 0)
