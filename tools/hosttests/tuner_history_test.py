#!/usr/bin/env python3
"""tuner_history_test.py - the tuner's plot history past its week (build 72).

The plots hold a week of telemetry, MAXPTS = 604 800 seconds, in rings that
drop the oldest second once full. Up to build 72 _push() decided whether a
series already had the current second by comparing its length with the time
axis's, and both stop growing at MAXPTS: from then on every new sample was
taken for one already held and dropped, and the plots froze a week into a
session while the time axis moved on. Now every ring counts what it has been
given (`total`), which the ring does not cap, and _push() compares those.

RingBuffer and _push() are lifted out of gpsdo_tuner.py as they stand and run
without Qt, on rings of ten seconds instead of a week. The pairing of a series
with the time axis is done as refresh_plots() does it: the newest n of each.

    python3 tuner_history_test.py [path to gpsdo_tuner.py]
"""
import math, os, re, sys, textwrap
from array import array
from bisect import bisect_left
from collections import defaultdict

here = os.path.dirname(os.path.abspath(__file__))
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
src = open(path, encoding="utf-8").read().replace("\r\n", "\n")

a = src.index("class RingBuffer:")
b = src.index("\n# CSV columns", a)
ns = {"array": array, "bisect_left": bisect_left}
exec(src[a:b], ns)
RingBuffer = ns["RingBuffer"]

m = re.search(r"\n    def _push\(self, name, value\):\n.*?(?=\n    def )", src, re.S)
exec(textwrap.dedent(m.group(0)), ns)


class Window:
    """The two attributes of the tuner's main window that _push() uses."""
    def __init__(self, cap):
        self.tbuf = RingBuffer(cap)
        self.data = defaultdict(lambda: RingBuffer(cap))
    _push = ns["_push"]

    def tick(self, t):
        self.tbuf.append(float(t))          # the Up: line, once a second

    def pairs(self, name, keep):
        """(time, value) of the newest `keep` seconds, as refresh_plots draws."""
        buf = self.data[name]
        n = min(len(buf), len(self.tbuf), keep)
        return list(zip(self.tbuf.tail(n), buf.tail(n)))


fails = 0
checks = 0
def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)


CAP = 10

# 1. A session longer than the ring: every second still reaches the plot, and
#    each value is drawn at the second it belongs to.
w = Window(CAP)
for t in range(35):
    w.tick(t)
    w._push("dph", 1000.0 + t)
    p = w.pairs("dph", 5)
    check(p[-1] == (float(t), 1000.0 + t),
          f"week+: second {t} drawn as {p[-1]}")
    check(all(v == 1000.0 + x for x, v in p),
          f"week+: second {t}, a value paired with the wrong second: {p}")
    check(len(w.data["dph"]) == len(w.tbuf) == min(t + 1, CAP),
          f"week+: second {t}, held {len(w.data['dph'])} against {len(w.tbuf)}")

# 2. A second sample in the same second is not taken; the first one stays.
w._push("dph", -1.0)
check(w.data["dph"][-1] == 1034.0, "same second: the second sample replaced the first")
check(w.data["dph"].total == w.tbuf.total, "same second: the series ran ahead of the axis")

# 3. A series that first appears long after the ring filled (level and zc
#    when the operator switches to algorithm 12): NaN before it, its value
#    at its own second.
w.tick(35); w._push("dph", 1035.0)
w.tick(36); w._push("dph", 1036.0); w._push("level", 2036.0)
p = w.pairs("level", CAP)
check(p[-1] == (36.0, 2036.0), f"late series: drawn as {p[-1]}")
check(all(math.isnan(v) for _, v in p[:-1]), f"late series: not NaN before it: {p}")
check(w.data["level"].total == w.tbuf.total, "late series: total off the axis")

# 4. A gap longer than the ring in a series that had started: only NaN left
#    of it, then the new value at its own second.
for t in range(37, 60):
    w.tick(t); w._push("dph", 1000.0 + t)
w.tick(60); w._push("dph", 1060.0); w._push("level", 2060.0)
p = w.pairs("level", CAP)
check(p[-1] == (60.0, 2060.0), f"long gap: drawn as {p[-1]}")
check(all(math.isnan(v) for _, v in p[:-1]), f"long gap: old values left in the ring: {p}")
check(len(w.data["level"]) == CAP, "long gap: ring not full")
check(w.data["level"].total == w.tbuf.total == 61, "long gap: totals off")

# 5. Padding writes at most one ring's worth, whatever the gap.
big = Window(1000)
for t in range(5000):
    big.tick(t)
big._push("zc", 7.0)
check(len(big.data["zc"]) == 1000 and big.data["zc"].total == 5000,
      f"pad: held {len(big.data['zc'])}, total {big.data['zc'].total}")
check(big.pairs("zc", 1) == [(4999.0, 7.0)], "pad: newest value at the wrong second")

# 6. Clear plots: everything back to zero, and the next second is the first.
for d in w.data.values():
    d.clear()
w.tbuf.clear()
check(w.tbuf.total == 0 and all(d.total == 0 for d in w.data.values()),
      "clear: a total survived")
w.tick(0); w._push("dph", 5.0)
check(w.pairs("dph", 5) == [(0.0, 5.0)], "clear: first second after it misdrawn")

print(f"tuner_history_test: {checks - fails}/{checks} checks passed"
      + ("" if fails == 0 else f", {fails} FAILED"))
sys.exit(1 if fails else 0)
