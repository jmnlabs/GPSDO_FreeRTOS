#!/usr/bin/env python3
"""logab.py — compare the algorithms against each other INSIDE one capture.

WHY THIS EXISTS
---------------
Two algorithms measured on two different nights are two experiments, not a
comparison. On 27/28.08 algorithm 13 came out 27% worse than algorithm 11 on
phase sd, and that number was wrong: the two runs were separate nights, and the
algorithm-13 one had `KR` pinned at 2.5 ns, which cost it eleven per cent of its
readings at the innovation gate. A capture that switches algorithms mid-session
settles in three hours what cross-night comparison cannot settle at all — the
room, the receiver, the oscillator's mood and the antenna are shared.

WHAT IT REPORTS, per contiguous stretch of one algorithm:

  dph sd     the phase error, as the log analysis has always quoted it
  floor      the detector's own noise, from first differences
  slow       sqrt(sd^2 - floor^2): the part the LOOP is responsible for
  track sd   how far the applied control sat from what the oscillator actually
             needed, smoothed over 300 s. Reconstructed the same way
             tools/loopsim builds its plants:
                 pwm_required = pwm_applied + (d phase/dt) / K
             This discriminates far better than phase sd, and it is in LSB, so
             it does not depend on how much the oscillator happened to drift.
  r          correlation of applied against required. Read it only when the
             required span is large: with a 6 LSB span it is mostly noise.
  req/app    the span the oscillator NEEDED against the span the loop APPLIED.
             A loop moving five times more than required is not under-
             correcting, whatever its phase sd says.

A NOTE ON THE PARSER. The Learn line has a different shape for every algorithm
family, so a regex written for one of them silently keeps the previous value for
the others — that turned a four-algorithm session into one 20 h "algorithm 13"
segment the first time this was tried. Only `algo=` is taken from the Learn
line; everything else comes from lines every algorithm prints.

READ THE ORDERING. Segments run in sequence, so the first one gets the
warm-up and the last one gets the settled night. On 28.08 algorithm 13 ran
against a required span of 20.7 LSB and algorithm 11, immediately after it,
against 10.0 — the same board, twice the disturbance. Alternate two-hour blocks
if the two are close enough that this matters, which they are.

Usage:  python3 tools/logab.py <capture.log> [more.log ...]
"""
import csv
import math
import re
import sys

K_NS_PER_S_PER_LSB = 0.03195      # 319.5 uHz per LSB at 10 MHz
SETTLE_S = 900                    # discard after each switch
MIN_SEG_S = 1800                  # shorter than this says nothing


def parse(path):
    rows, cur = [], {}
    for line in open(path, encoding="utf-8", errors="replace"):
        m = re.match(r"Up: (\d+)d (\d+):(\d+):(\d+)", line)
        if m:
            cur["t"] = (int(m.group(1)) * 86400 + int(m.group(2)) * 3600
                        + int(m.group(3)) * 60 + int(m.group(4)))
            if "dph" in cur and "algo" in cur and "pwm" in cur:
                rows.append(dict(cur))
            cur = {}
            continue
        m = re.search(r"Learn: algo=(\d+)", line)
        if m:
            cur["algo"] = int(m.group(1))
        m = re.match(r"PWM:(\d+)", line)
        if m:
            cur["pwm"] = int(m.group(1))
        m = re.search(r"BMP:(-?[\d.]+)C", line)
        if m:
            cur["bmp"] = float(m.group(1))
        m = re.search(r"Vphase:[\d.]+V dph:(-?[\d.]+)ns", line)
        if m:
            cur["dph"] = float(m.group(1))
    return rows


def segments(rows):
    segs, cur = [], None
    for r in rows:
        if cur is None or r["algo"] != cur["algo"] or r["t"] != cur["t_end"] + 1:
            if cur and len(cur["d"]) >= MIN_SEG_S:
                segs.append(cur)
            cur = {"algo": r["algo"], "t0": r["t"], "t_end": r["t"],
                   "d": [r["dph"]], "p": [r["pwm"]], "b": [r.get("bmp")]}
        else:
            cur["t_end"] = r["t"]
            cur["d"].append(r["dph"])
            cur["p"].append(r["pwm"])
            cur["b"].append(r.get("bmp"))
    if cur and len(cur["d"]) >= MIN_SEG_S:
        segs.append(cur)
    return segs


def stats(d, p):
    n = len(d)
    diff = [d[i] - d[i - 1] for i in range(1, n)]
    md = sum(diff) / len(diff)
    floor = math.sqrt(sum((x - md) ** 2 for x in diff) / len(diff)) / math.sqrt(2)
    mu = sum(d) / n
    sd = math.sqrt(sum((x - mu) ** 2 for x in d) / n)
    slow = math.sqrt(max(sd * sd - floor * floor, 0.0))

    req = [p[i] + diff[i] / K_NS_PER_S_PER_LSB for i in range(len(diff))]
    app = p[:-1]
    W = min(300, max(2, len(req) // 4))
    def boxcar(v):
        out, s = [], sum(v[:W])
        out.append(s / W)
        for i in range(1, len(v) - W + 1):
            s += v[i + W - 1] - v[i - 1]
            out.append(s / W)
        return out
    a, b = boxcar(app), boxcar(req)
    ma, mb = sum(a) / len(a), sum(b) / len(b)
    va = sum((x - ma) ** 2 for x in a)
    vb = sum((x - mb) ** 2 for x in b)
    vab = sum((a[i] - ma) * (b[i] - mb) for i in range(len(a)))
    e = [(a[i] - b[i]) for i in range(len(a))]
    me = sum(e) / len(e)
    track = math.sqrt(sum((x - me) ** 2 for x in e) / len(e))
    r = vab / math.sqrt(va * vb) if va > 0 and vb > 0 else float("nan")
    return sd, floor, slow, track, r, max(b) - min(b), max(p) - min(p)


def main(paths):
    for path in paths:
        segs = segments(parse(path))
        print("=== %s" % path)
        if not segs:
            print("    nothing long enough to score")
            continue
        print("    %-5s %-16s %7s %6s %6s %9s %7s %8s %8s %6s"
              % ("algo", "t (s)", "dph sd", "floor", "slow", "track sd",
                 "r", "req span", "applied", "dT"))
        for s in segs:
            d, p = s["d"][SETTLE_S:], s["p"][SETTLE_S:]
            if len(d) < MIN_SEG_S - SETTLE_S:
                continue
            sd, fl, sl, tr, r, rs, ps = stats(d, p)
            bs = [x for x in s["b"][SETTLE_S:] if x is not None]
            dt = (max(bs) - min(bs)) if bs else float("nan")
            print("    %-5d %-16s %7.2f %6.2f %6.2f %9.2f %7.3f %8.1f %8.1f %6.2f"
                  % (s["algo"], "%d..%d" % (s["t0"], s["t_end"]),
                     sd, fl, sl, tr, r, rs, ps, dt))
        print()


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
