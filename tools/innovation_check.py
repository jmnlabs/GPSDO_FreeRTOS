#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""innovation_check.py — read the Kalman loop's own telemetry back to it.

Companion to logab.py: logab splits the detector's noise from its structure;
this one reconstructs, from a tuner capture, the quantities the ADAPTATION will
act on, so the branch the next night will take (settle below the ceiling vs pin
against it) can be read off the bench data before the firmware ever runs.

WHAT IT READS (one tuner log, BMP + Learn blocks):
    BMP:   dph        the detector phase as logged [ns]
    Learn: ph, f, sig the filter's posterior phase estimate [ns], frequency
                      estimate [ps/s], posterior phase sd [ns], and R [ns]

WHAT IT COMPUTES:
    y_k     =  dph_k - (ph_{k-1} + f_{k-1})        the innovation, reconstructed
             (aging is not logged; at 1 s it is ~1e-6 ns and omitted)
    ms_innov  EMA at 0.001, as the firmware holds it [ns^2]
    Ppred     inferred from the logged posterior sig via the steady-state
              inversion Ppost = Ppred*R/(Ppred+R)  [ns^2]
    V(m)      variogram of dph out to m=2048, with the effective count of
              independent pairs at each lag (they are what makes tau soft)
    OU fit    V(m) = V(1) + Sf*(m-1)/2 + B*(1-exp(-m/tau)), weighted by the
              effective pair count; sigma_slow = sqrt(B)
    ratio     (ms_innov - V(1)) / Ppred   — what the kappa law will see

SELF-CHECKS (the script argues with its own reconstruction before you do):
    y sd is compared against sqrt(Ppred + R); a reconstruction that has slipped
    a sample or mis-parsed a field shows up there as a 20%+ disagreement, and
    the script says so instead of printing quiet nonsense.

USAGE:
    py -3 tools/innovation_check.py <capture.log> [--kt 100] [--q 7.8e-6]
      --kt     horizon, to print the ceiling R/KT^3 and the settle/pin verdict
      --q      the Q the firmware currently holds (from KL), for the verdict
      --skip   drop the first N seconds (a fresh boot slews for tens of
               minutes; the numbers below only mean anything once settled)
"""

import argparse
import math
import re
import sys

EMA_A = 0.001                      # the firmware's ms_innov EMA constant
LAGS = (1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048)


def parse(path):
    dph, ph, fq, sig, R = [], [], [], [], []
    cur = {}

    def flush():
        if 'dph' in cur:
            dph.append(cur['dph'])
            ph.append(cur.get('ph'))
            fq.append(cur.get('f'))
            sig.append(cur.get('sig'))
            R.append(cur.get('R'))
        cur.clear()

    re_dph = re.compile(r'dph:(-?[\d.]+)ns')
    re_kf = re.compile(r'ph=(-?[\d.]+)ns f=(-?[\d.]+)ps/s sig=([\d.]+)ns R=([\d.]+)')
    with open(path, encoding='utf-8', errors='replace') as fh:
        for line in fh:
            if line.startswith('Up: '):
                flush()
            elif line.startswith('BMP:'):
                m = re_dph.search(line)
                if m:
                    cur['dph'] = float(m.group(1))
            elif line.startswith('Learn: algo=13'):
                m = re_kf.search(line)
                if m:
                    cur['ph'] = float(m.group(1))
                    cur['f'] = float(m.group(2))
                    cur['sig'] = float(m.group(3))
                    cur['R'] = float(m.group(4))
    flush()
    return dph, ph, fq, sig, R


def variogram(x, m):
    n = len(x)
    if n <= m + 10:
        return None, 0
    s = 0.0
    for i in range(n - m):
        d = x[i + m] - x[i]
        s += d * d
    return 0.5 * s / (n - m), n - m


def ou_fit(lags, vs, effs, v1):
    """Weighted LSQ of V(m) = V1 + Sf*(m-1)/2 + B*(1-exp(-m/tau)) over a tau grid.

    Weight per point ~ effective independent pairs / V^2: the variogram at lag
    m has only ~n/m independent differences (they overlap), so its scatter
    grows with m and the large-m points must not dominate the fit. That
    scatter is also why tau is the soft pin and sigma_z the hard one."""
    best = None
    for it in range(20, 2001, 5):
        tau = float(it)
        s11 = s12 = s22 = t1 = t2 = 0.0
        for m, v, e in zip(lags, vs, effs):
            u1 = m - 1
            u2 = 1.0 - math.exp(-m / tau)
            w = e / (v * v)
            s11 += w * u1 * u1; s12 += w * u1 * u2; s22 += w * u2 * u2
            r = v - v1
            t1 += w * u1 * r; t2 += w * u2 * r
        det = s11 * s22 - s12 * s12
        if abs(det) < 1e-30:
            continue
        sf = (t1 * s22 - t2 * s12) / det * 2.0     # back out ns^2/s from the half-slope
        b = (t2 * s11 - t1 * s12) / det
        if b <= 0:
            continue
        res = 0.0
        for m, v, e in zip(lags, vs, effs):
            model = v1 + 0.5 * sf * (m - 1) + b * (1.0 - math.exp(-m / tau))
            w = e / (v * v)
            res += w * (model - v) ** 2
        if best is None or res < best[0]:
            best = (res, sf, b, tau)
    if best is None:
        return None
    res, sf, b, tau = best
    return res, sf, b, tau


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('capture')
    ap.add_argument('--kt', type=float, default=0)
    ap.add_argument('--q', type=float, default=0.0)
    ap.add_argument('--skip', type=int, default=0)
    args = ap.parse_args()

    dph, ph, fq, sig, R = parse(args.capture)
    if args.skip > 0:
        dph = dph[args.skip:]
        ph = ph[args.skip:]
        fq = fq[args.skip:]
        sig = sig[args.skip:]
        R = R[args.skip:]
        print('(skipping first %d s per --skip)' % args.skip)
    n = len(dph)
    if n < 1000:
        sys.exit('need >= 1000 samples, got %d' % n)
    print('capture: %s' % args.capture)
    print('samples: %d (%.2f h), Learn blocks with ph/f/sig/R: %d'
          % (n, n / 3600.0, sum(1 for x in ph if x is not None)))

    # ---- innovations ----
    ys = []
    for k in range(1, n):
        if ph[k - 1] is not None and fq[k - 1] is not None:
            ys.append(dph[k] - ph[k - 1] - fq[k - 1] / 1000.0)
    if len(ys) < 500:
        sys.exit('too few Learn blocks to reconstruct innovations')
    mu = sum(ys) / len(ys)
    sd = math.sqrt(sum((x - mu) ** 2 for x in ys) / len(ys))

    Rv = [x for x in R if x is not None]
    sv = [x for x in sig if x is not None]
    Rmed = sorted(Rv)[len(Rv) // 2] ** 2          # ns^2
    sigmed = sorted(sv)[len(sv) // 2]
    Ppost = sigmed ** 2
    Ppred = Ppost * Rmed / (Rmed - Ppost) if Rmed > Ppost else float('nan')

    print('\ninnovations (y = dph - (ph + f), reconstructed):')
    print('  n=%d  mean=%+.3f ns  sd=%.3f ns   filter predicts sqrt(Ppred+R)=%.3f ns'
          % (len(ys), mu, sd, math.sqrt(Ppred + Rmed)))
    if abs(sd - math.sqrt(Ppred + Rmed)) > 0.2 * math.sqrt(Ppred + Rmed):
        print('  *** sd disagrees with sqrt(S) by >20%% - reconstruction suspect ***')

    mi = ys[0] * ys[0]
    for x in ys:
        mi += EMA_A * (x * x - mi)
    tail = [x * x for x in ys[-3600:]]
    print('  ms_innov: EMA(0.001) final = %.3f ns^2 ; last-hour mean = %.3f ns^2'
          % (mi, sum(tail) / len(tail)))

    # ---- settled? V(1) and R^2 both estimate the white floor ----
    v1, _ = variogram(dph, 1)
    # In a settled quiet capture V(1) sits AT or below R^2 (R is the lag-16
    # value, which carries the slow part as well). A V(1) far above R^2 means
    # one of two regimes, and neither supports an adaptation preview:
    #   - pull-in: the phase is still slewing (fresh boot, post-arm), or
    #   - a disturbed night: the R EMA was frozen by its moving guard through
    #     the disturbance while the detector's own noise grew.
    # Refuse rather than print pull-in kinetics or storm kinetics wearing the
    # costume of a fixed-point estimate.
    if v1 > 2.0 * Rmed:
        sys.exit('capture not in a settled quiet regime: V(1) = %.1f ns^2 against\n'
                 'R^2 = %.1f ns^2 (slewing, or R frozen through a disturbance -\n'
                 ' rerun with --skip past the pull-in, or on a settled window)'
                 % (v1, Rmed))

    # ---- variogram ----
    rows = []
    for m in LAGS:
        v, pairs = variogram(dph, m)
        if v is None:
            continue
        eff = n // m                              # ~independent differences
        rows.append((m, v, eff))
    print('\nvariogram of dph:')
    prev = 0.0
    for m, v, eff in rows:
        flag = ''
        if v < prev - 1e-9:
            flag = '   <- non-monotone (estimator noise: ~%d indep. pairs, 1 SE ~ %.0f%%)'
            flag = flag % (eff, 100 / math.sqrt(eff))
        print('  V(%5d) = %8.3f ns^2   eff. pairs ~%5d%s' % (m, v, eff, flag))
        prev = v

    lags = [r[0] for r in rows]
    vs = [r[1] for r in rows]
    effs = [r[2] for r in rows]
    fit = ou_fit(lags, vs, effs, v1)
    print('\nOU fit, weighted by effective pairs:')
    if fit:
        res, sf, b, tau = fit
        print('  sigma_slow = %.3f ns (var %.2f ns^2)   tau = %.0f s   Sf = %.3f ns^2/s'
              % (math.sqrt(b), b, tau, sf))
        print('  (sigma is the hard pin; tau moves with the fit window - sweep it)')
    else:
        print('  fit failed')

    # ---- what the adaptation will see ----
    ratio = (mi - v1) / Ppred
    print('\nthe kappa law, on this capture:')
    print('  Pobs/Ppred = (%.3f - %.3f)/%.3f = %.2f'
          % (mi, v1, Ppred, ratio))
    p00_target = mi - v1
    if p00_target <= 0.0:
        print('  Pobs <= 0: innovations at or below the white floor. This is the')
        print('  hold territory - the adaptation has nothing to act on, and there')
        print('  is no fixed point to report from this capture.')
        print()
        return
    print('  fixed point: P00 -> %.2f ns^2 (from %.2f), i.e. Q x %.2f'
          % (p00_target, Ppred, (p00_target / Ppred) ** 3))
    if args.kt > 0:
        ceil = Rmed / args.kt ** 3
        q_target = args.q * (p00_target / Ppred) ** 3 if args.q > 0 else p00_target ** 3 / Rmed ** 2
        print('  ceiling at KT=%d: %.3e ; fixed-point Q ~ %.3e' % (args.kt, ceil, q_target))
        print('  filter time constant at the fixed point: tau_f = (R/Q)^(1/3) = %.0f s'
              % ((Rmed / q_target) ** (1.0 / 3.0)))
        if q_target > ceil:
            print('  VERDICT: pin. The ceiling refuses the climb; read that as')
            print('  "the lie is untrackable at this horizon", not as a failure.')
        else:
            print('  VERDICT: settle below the ceiling.')
    print()


if __name__ == '__main__':
    main()
