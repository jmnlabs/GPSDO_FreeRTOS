#!/usr/bin/env python3
"""tuner_limits_test.py - the algorithm 12 limit boxes hold the configured table.

Since build 78 the firmware keeps two limit tables: the configured one, which
MLP n prints, MLP n v sets and MF 1 uses, and an automatic one for MF 0, 2 and
3 that is never saved. ML lists the table IN USE. The tuner filled its eleven
boxes from both - from ML at connect, from MLP n on Read all - so they showed
the automatic table after connecting, and Send limits, which writes the boxes
back with MLP, would have copied it into the configured one. Since build 79:

  1. MLP's reply fills a box, in the format this firmware prints (taken from
     gpsdo_cli.cpp's own snprintf, query and setter alike) and in the one
     builds before 78 printed ("lim[n]=..." without "configured");
  2. ML's rows - made from the firmware's own row format - are taken, as they
     always were, so that no other reader takes them, but fill nothing;
  3. anything else is left alone, and a level the table does not have too;
  4. the read at connect asks MLP 0..10, not ML.

absorb_algo12_limit() is run as it stands in gpsdo_tuner.py, without Qt.

    python3 tuner_limits_test.py [path to gpsdo_tuner.py] [path to the sketch folder]
"""
import os, re, sys, textwrap

here = os.path.dirname(os.path.abspath(__file__))
tuner = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
sk = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, "..", "..", "GPSDO_FreeRTOS")
if not os.path.isfile(os.path.join(sk, "gpsdo_cli.cpp")):
    sk = os.path.join(here, "..", "..")
src = open(tuner, encoding="utf-8").read().replace("\r\n", "\n")
cli = open(os.path.join(sk, "gpsdo_cli.cpp"), encoding="utf-8").read().replace("\r\n", "\n")

ok = bad = 0
def check(cond, what):
    global ok, bad
    if cond: ok += 1
    else: bad += 1; print("  FAIL  " + what)

def method(name):
    i = src.index("    def %s(" % name)
    j = src.index("\n    def ", i + 10)
    return textwrap.dedent(src[i:j])

ns = {"re": re}
exec(method("absorb_algo12_limit"), ns)
absorb = ns["absorb_algo12_limit"]

class Box:
    def __init__(self): self.v = 0.0; self.blocked = False
    def blockSignals(self, b): self.blocked = b
    def setValue(self, v): self.v = v
class Tab:
    def __init__(self): self.algo12_lim = {i: Box() for i in range(11)}
def boxes(t): return [t.algo12_lim[i].v for i in range(11)]

# The firmware's own formats, C to Python: %ld and %u are %d here.
def c_fmt(f): return re.sub(r"%(-?\d*)(?:ld|lu|u)", r"%\1d", f)
m_mlp = re.findall(r'"(configured lim\[%ld\]=%ldns \(%ld units over %us\))"', cli)
check(len(m_mlp) == 2, "MLP prints one format, for the query and the setter (%d found)" % len(m_mlp))
mlp_fmt = c_fmt(m_mlp[0]) if m_mlp else "configured lim[%d]=%dns (%d units over %ds)"
m_ml = re.search(r'"(    %2d: %5us  %4ld ns = %7ld units%s)"', cli)
check(m_ml is not None, "ML's row format is where the test expects it")
ml_fmt = c_fmt(m_ml.group(1)) if m_ml else "    %2d: %5ds  %4d ns = %7d units%s"

# 1. MLP fills its box - this build's reply, and the one before build 78
t = Tab()
for lv, ns_ in ((0, 462), (6, 126), (10, 63)):
    line = mlp_fmt % (lv, ns_, ns_ << (lv + 2), 1 << (lv + 1))
    check(absorb(t, line) is True and t.algo12_lim[lv].v == ns_, "MLP %d's reply fills its box: %r" % (lv, line))
check(not any(b.blocked for b in t.algo12_lim.values()), "signals are blocked only while a box is filled")
t = Tab()
check(absorb(t, "lim[3]=264ns (8450 units over 16s)") and t.algo12_lim[3].v == 264,
      "a reply from before build 78, without 'configured', fills its box")
check(absorb(t, "lim[5]=164ns (21050 units)") and t.algo12_lim[5].v == 164,
      "...and so does build 78's reply to a value set")

# 2. ML's rows: taken, filling nothing
t = Tab()
for lv in range(11):
    secs = 1 << (lv + 1)
    units = (300 + 7 * lv) << (lv + 2)
    tail = "  <- the one derived value" if lv == 6 else ""
    row = ml_fmt % (lv, secs, units >> (lv + 2), units, tail)
    check(absorb(t, row) is True, "ML's row %d is taken: %r" % (lv, row))
check(boxes(t) == [0.0] * 11, "...and fills no box (%s)" % boxes(t))

# 3. everything else is left alone
t = Tab()
for line in (" m_gain=0.000 (auto from CT)  m_run_level=9",
             "  limits from: MF 3 (measured) -> measured",
             "  effective phase limits by averaging span (units = phase):",
             "MLP: 1..125000 ns at level 0",
             "Up: 000d 01:02:03  UTC: 9/12/2026 10:11:12"):
    check(absorb(t, line) is False, "not a limit line: %r" % line)
check(absorb(t, mlp_fmt % (11, 5, 5 << 13, 1 << 12)) is False and boxes(t) == [0.0] * 11,
      "a level the table does not have fills nothing")

# 4. the read at connect asks MLP 0..10, and not ML
i = src.index("    def _read_all_params(self):")
body = src[i:src.index("\n    def ", i + 10)]
check('seq.append("ML")' not in body, "the read at connect does not send ML")
check('seq += [f"MLP {level}" for level in range(len(MLACC_LEVEL_SECS))]' in body,
      "...but MLP n for every level")
check(re.search(r"MLACC_LEVEL_SECS\s*=\s*\[2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048\]", src) is not None,
      "...and there are eleven levels")
j = src.index("    def read_algo12_params(self):")
check('self.worker.send(f"MLP {level}")' in src[j:src.index("\n    def ", j + 10)],
      "Read all on the tab asks MLP n too")

print("tuner limits: %d/%d" % (ok, ok + bad))
sys.exit(1 if bad else 0)
