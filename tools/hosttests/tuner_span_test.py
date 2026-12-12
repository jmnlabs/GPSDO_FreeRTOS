#!/usr/bin/env python3
"""tuner_span_test.py - the Calibration tab's reading of the span report (build 72).

SPAN, and the DAC report after it, print span_report() of gpsdo_span.cpp:
which position the EFC span jumper is in and what CT measured in each, FULL
and REDUCED. The tuner's span box fills itself from those lines.
span_line_kind(), span_report_parse() and span_reread_wanted() are lifted out
of gpsdo_tuner.py as they stand and run here without Qt, on reports made from
the formats span_report() itself prints with - read out of gpsdo_span.cpp, so
a format changed there fails here until the tuner reads it.

    python3 tuner_span_test.py [path to gpsdo_tuner.py] [path to the sketch folder]
"""
import os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
tuner = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
sk = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, "..", "..", "GPSDO_FreeRTOS")
if not os.path.isfile(os.path.join(sk, "gpsdo_span.cpp")):
    sk = os.path.join(here, "..", "..")
def read(p):
    return open(p, encoding="utf-8").read().replace("\r\n", "\n")
src = read(tuner)
a = src.index("SPAN_POSITIONS = (")
b = src.index("# ------------------------------------------------------------------------------\n"
              "# The GNSS tab's reading", a)
ns = {"re": re}
exec(src[a:b], ns)
kind, parse, reread = ns["span_line_kind"], ns["span_report_parse"], ns["span_reread_wanted"]

fails = checks = 0
def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)

def literals(text):
    return re.findall(r'"((?:[^"\\]|\\.)*)"', text)

# ---- the formats, from span_report() as it stands
span = read(os.path.join(sk, "gpsdo_span.cpp"))
cli = read(os.path.join(sk, "gpsdo_cli.cpp"))
ctl = read(os.path.join(sk, "gpsdo_control.cpp"))
i = span.index("void span_report(void (*putln)(const char *))")
body = span[i:span.index("\n}\n", i)]
lits = literals(body)
HEAD     = "  span: %s (PB14 %s)"
NOSENSE  = "  span: sensing not compiled (GPSDO_SPAN_SENSE) - one calibration"
KLINE    = "        %-7s K %s mHz/LSB = %s LSB/Hz"
NULL     = ", null %u"
NOCAL_ST = "        %-7s not calibrated - %s"
NOCAL    = "        %-7s not calibrated"
PAIR     = "        ratio %sx, pair FULL %u = REDUCED %u"
NOPAIR   = "        ratio %sx, no code pair yet (moves re-acquire)"
STATUS   = ("CT requested", "CT waits for %s", "CT failed %u of %u, next in %lu min",
            "CT pending", "CT failed %u times, type CT", "type CT to measure it")
for f in (HEAD, NOSENSE, KLINE, NULL, NOCAL_ST, NOCAL, PAIR, NOPAIR, "low", "high") + STATUS:
    check(f in lits, f"span_report() prints {f!r} (changed? the tuner reads it)")
check('"REDUCED" : "FULL"' in span, "span_name(): REDUCED and FULL")
NAMES = ("FULL", "REDUCED")

def dtostrf(v, prec):
    return "%.*f" % (prec, v)

def report(active, k, null=(0, 0), pair=(0, 0), status=None, sense=True):
    """The lines span_report() prints, as it prints them."""
    if not sense:
        return [NOSENSE]
    out = [HEAD % (NAMES[active], "low" if active == 1 else "high")]
    for n in range(2):
        if k[n] > 0:
            l = KLINE % (NAMES[n], dtostrf(k[n] * 1000.0, 5), dtostrf(1.0 / k[n], 0))
            if null[n]:
                l += NULL % null[n]
        elif n == active and status is not None:
            l = NOCAL_ST % (NAMES[n], status)
        else:
            l = NOCAL % NAMES[n]
        out.append(l)
    if k[0] > 0 and k[1] > 0:
        r = dtostrf(k[0] / k[1], 2)
        out.append(PAIR % (r, pair[0], pair[1]) if pair[0] and pair[1] else NOPAIR % r)
    return out

KF, KR = 1.5259e-4, 4.4e-5          # Hz per LSB: a full span, and one 3.5 times narrower

# 1. Both positions measured, FULL in use, a code pair known.
A = report(0, (KF, KR), (33012, 31250), (32768, 31800))
check([kind(l) for l in A] == ["head", "body", "body", "body"], f"kinds: {[kind(l) for l in A]}")
p = parse(A)
check(p.get("sense") is True and p.get("active") == "FULL" and p.get("pin") == "high",
      f"the jumper: {p}")
check(p.get("FULL") == {"k": "0.15259", "lsb_hz": "6554", "null": "33012"}, f"FULL: {p.get('FULL')}")
check(p.get("REDUCED") == {"k": dtostrf(KR * 1000, 5), "lsb_hz": dtostrf(1 / KR, 0), "null": "31250"},
      f"REDUCED: {p.get('REDUCED')}")
check(p.get("ratio") == "3.47" and p.get("pair") == ("32768", "31800") and "pair_note" not in p,
      f"ratio and pair: {p.get('ratio')}, {p.get('pair')}")

# 2. The jumper moved to REDUCED, which has no CT yet: each state it can be in.
sts = ("CT requested", "CT waits for %s" % "a GPS fix", "CT failed %u of %u, next in %lu min" % (2, 4, 37),
       "CT pending", "CT failed %u times, type CT" % 4, "type CT to measure it")
for s in sts:
    B = report(1, (KF, 0.0), (33012, 0), status=s)
    p = parse(B)
    check(p.get("active") == "REDUCED" and p.get("pin") == "low", f"REDUCED in use: {p}")
    check(p.get("REDUCED") == {"status": "not calibrated - " + s}, f"its state {s!r}: {p.get('REDUCED')}")
    check(p.get("FULL", {}).get("k") == "0.15259" and "ratio" not in p, f"FULL beside it: {p}")

# 3. A position not in use and never measured; a K with no null; no pair yet.
p = parse(report(0, (KF, 0.0), (33012, 0)))
check(p.get("REDUCED") == {"status": "not calibrated"}, f"the other, never measured: {p.get('REDUCED')}")
p = parse(report(0, (KF, KR), (0, 31250)))
check(p.get("FULL", {}).get("null") is None and p.get("REDUCED", {}).get("null") == "31250",
      f"a K with no null: {p}")
check(p.get("pair_note") == "no code pair yet (moves re-acquire)" and "pair" not in p,
      f"no pair yet: {p.get('pair_note')}")

# 4. A board built without span sensing: one line, one calibration.
p = parse(report(0, (KF, 0.0), sense=False))
check(p == {"sense": False, "note": "sensing not compiled (GPSDO_SPAN_SENSE) - one calibration"},
      f"no span sensing: {p}")
check(kind(NOSENSE) == "head", "its line starts a report")

# 5. In the DAC report, with a telemetry block in the middle, as on the wire:
#    only the span lines are taken, and they read as they do alone.
DACF = (("  scales: commanded at %s V full-code, ADC x%s", ("4.096", "1.00")),
        ("  code: 24-bit %lu%s", (8392704, "")),
        ("        16-bit %u  (displays, flash ring)", (32784,)),
        ("  step: control 24-bit 1 LSB = %s uHz = %s", ("0.596", "6.0e-14")),
        ("        output %-9s 1 LSB = %s uHz = %s", ("16-bit", "152.590", "1.5e-11")),
        ("        plant %s LSB/Hz (from CT, Kp[7]=%s)", ("6554", "6554")),
        ("  fine: ACTIVE - sub-LSB corrections are applied, not", ()),
        ("        truncated. Coarse writes (CT, LC, SP, algo 9's", ()))
for f, _ in DACF:
    check(f in literals(cli), f"the DAC report prints {f!r}")
DAC = [f % v if v else f for f, v in DACF]
TEL = ["Up: 000d 01:00:00  UTC: 20/11/2026 10:00:00",
       "Lat: 0.000000  Lon: 0.000000  Alt: 0.0m  Sat:12  HDOP:TIME",
       "PWM: 32768  Vctl: 2.000 V  drift: 0.01  CPU 41%"]
WIRE = DAC[:6] + A[:2] + TEL + A[2:] + DAC[6:]
check(all(kind(l) is None for l in DAC + TEL), "no other DAC report line, and no telemetry, is a span line")
check(parse(WIRE) == parse(A), "the DAC report reads as SPAN alone")
check(parse(A[1:]) == {}, "the lines under it, without the first, are no report")

# 6. KL prints a ratio too - not the span's.
KLR = "          ratio %.2f (%s)   Q while tracking: %.3e .. %.3e"
check(KLR in literals(cli), "KL's ratio line as gpsdo_cli.cpp prints it")
check(kind(KLR % (1.02, "consistent", 1e-6, 2e-6)) is None, "KL's ratio line is not the span's")

# 7. What asks for SPAN again: the span module's messages and the end of a CT;
#    the report itself does not, so a read never asks for another.
for l, want in (("SPAN: K 0.15259 mHz/LSB (CT in FULL)", True),
                ("SPAN: REDUCED has its own calibration now", True),
                ("SPAN: calibration for REDUCED forgotten (its K and null, and the code pair). Saved.", True),
                ("SPAN: pair measured - FULL 32768 = REDUCED 31800", True),
                ("CT: done — coefficients auto-saved to flash ring.", True),
                ("CT: done, but the auto-save FAILED — run 'ES PID' manually.", True),
                ("Calibration done", False), (A[0], False), (A[1], False), (TEL[0], False)):
    check(reread(l) is want, f"read again after {l!r}: {not want}")
    if l.startswith("SPAN:"):
        check(kind(l) is None, f"{l!r} is not a report line")
check("CT: done — coefficients auto-saved to flash ring." in literals(ctl) and
      "CT: done, but the auto-save FAILED — run 'ES PID' manually." in literals(ctl), "CT's last line")
bad = [l for l in literals(span) if l.startswith("SPAN") and not l.startswith("SPAN:")]
check(not bad, f"every message of the span module starts SPAN: ({bad})")

# 8. Nothing else in the firmware prints a line the box would take: the
#    report's words are in no string of the sketch but span_report()'s.
def strings(text):
    """The string literals of C source, its comments left out."""
    out, k, n = [], 0, len(text)
    while k < n:
        c = text[k]
        if text.startswith("/*", k):
            k = text.find("*/", k + 2) + 2 if text.find("*/", k + 2) >= 0 else n
        elif text.startswith("//", k):
            k = text.find("\n", k) if text.find("\n", k) >= 0 else n
        elif c in "\"'":
            e = k + 1
            while e < n and text[e] != c:
                e += 2 if text[e] == "\\" else 1
            if c == '"':
                out.append(text[k + 1:e])
            k = e + 1
        else:
            k += 1
    return out
sk_strings = [s for f in sorted(os.listdir(sk)) if f.endswith((".cpp", ".ino"))
              for s in strings(read(os.path.join(sk, f)))]
rep_strings = strings(body)
for f in ("span: ", "mHz/LSB = ", "ratio %sx", "not calibrated"):
    n_all = sum(f in s for s in sk_strings)
    check(n_all == sum(f in s for s in rep_strings) > 0, f"{f!r} only in span_report() ({n_all} in the sketch)")

# 9. The tuner reads SPAN at connect, and the span lines reach the box before
#    the windows of the GNSS report and KL, which take indented lines.
i = src.index("def _read_all_params")
check('seq.append("SPAN")' in src[i:src.index("\n    def ", i + 10)], "SPAN in the read at connect")
i = src.index("    def _on_line(self, line):")
j = src.index("\n    def ", i + 10)
on = src[i:j]
check(0 <= on.find("if not self._span_line(line):") < on.find("self._gnss_line(line)")
      < on.find("self._kalman_line(line)"), "span lines first, and not on to the GNSS and KL windows")

print(f"tuner_span_test: {checks - fails}/{checks} checks passed"
      + ("" if fails == 0 else f", {fails} FAILED"))
sys.exit(1 if fails else 0)
