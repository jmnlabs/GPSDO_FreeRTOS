#!/usr/bin/env python3
"""model.py - the LTIC burst read: build 60's median (LRM 0) against build 62's
line, read at the edge (LRM 1), on a model of this board's detector. The line
is the firmware's own ltic_fit(), run through ./harness; see README.md for where
every number comes from.

  python3 model.py [tau_us]      default tau 27000 us (the leak LB measured)
"""
import os, sys, subprocess
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
rng = np.random.default_rng(1)
# Code widths by (code mod 4) and their spread, from 88 750 logged readings of
# 30.09-01.10 (README.md): the ADC's own staircase around the lock point.
MW = np.array([2.39, 0.41, 1.04, 0.09]); MS = np.array([0.63, 0.08, 0.33, 0.05])
K0, K1 = 1000, 2800
ks = np.arange(K0, K1)
w = np.maximum(MW[ks % 4] + rng.normal(0, 1, len(ks)) * MS[ks % 4], 0.02)
w = (w.reshape(-1, 4) / w.reshape(-1, 4).sum(1, keepdims=True) * 4).ravel()
T = K0 - 0.5 + np.concatenate([[0], np.cumsum(w)])

N = int(os.environ.get('LTICSIM_N', '64'))       # LTIC_EDGE_N, from gpsdo_config.h via run.sh
N0 = int(os.environ.get('LTICSIM_N0', '16'))     # LTIC_OVERSAMPLE: LRM 0's analogRead()s
D = int(os.environ.get('LTICSIM_DROPS', '12'))   # LTIC_FIT_DROPS, from gpsdo_tasks.cpp via run.sh
STEP, CONV, SAMP = 1.40, 1.20, 0.65  # us: conversion to conversion, start to end, start to sample
CALL, SOFF = 54.5, 35.0              # us per analogRead(), its sample instant in it
ALPHA = 4.0 / 1004.0                 # the sampling capacitor's share of the 1 nF node
VREF = 1502.0                        # VREFINT, 1.21 V, in codes

def adc(v, sn):
    v = v + rng.normal(0, sn, np.shape(v))
    return ks[np.clip(np.searchsorted(T, v, side='right') - 1, 0, len(ks) - 1)]

def shared(X0, s0, tau, pre):
    """The node after the first conversion shared charge with a sampling
    capacitor that held `pre`, as seen from t = 0."""
    return X0 - ALPHA * (X0 * np.exp(-s0 / tau) - pre) * np.exp(s0 / tau)

def ideal(X0):
    return X0 - ALPHA * (X0 - VREF)            # what the line should read: precharged

def burst(X0, tau, sn, start=5.0, pre=None, p_isr=0.02):
    """LRM 1: N conversions, the first `start` us after the poll that saw the
    capture flag; the serial ports' and USB's interrupts may run (p_isr per
    conversion, 1-3 us), before a conversion starts or while it runs. pre: what
    the sampling capacitor held (VREFINT after the precharge). Returns codes,
    starts and lengths in TIM2 ticks, as the firmware records them."""
    a = rng.uniform(0.1, 0.3) + start; ta, tb, s = [], [], []
    for i in range(N):
        d = rng.uniform(1, 3) if rng.random() < p_isr else 0.0
        early = rng.random() < 0.5                    # between the CNT read and SWSTART
        go = a + (d if early else 0.0)
        ta.append(a); s.append(go + SAMP); tb.append(go + CONV + (0.0 if early else d))
        a = tb[-1] + (STEP - CONV)
    s = np.array(s)
    x = adc(shared(X0, s[0], tau, VREF if pre is None else pre) * np.exp(-s / tau), sn)
    t0 = np.floor(np.array(ta) * 10).astype(int); t1 = np.floor(np.array(tb) * 10).astype(int)
    return x, t0, t1 - t0

def median_read(X0, tau, sn, p_isr=0.05):
    """LRM 0, build 60: N0 analogRead()s from 50 us, interrupts on."""
    t = 50.0 + 3.0 + rng.uniform(-2, 2); s = []
    for i in range(N0):
        d = rng.uniform(2, 5) if rng.random() < p_isr else 0.0
        s.append(t + SOFF + (d if rng.random() < 0.5 else 0.0)); t += CALL + d
    s = np.array(s)
    x = adc(shared(X0, s[0], tau, VREF) * np.exp(-s / tau), sn)
    return np.sort(x)[N0 // 2]

def fit_c(bursts, gate=1, ref=0.0):
    """ltic_fit() on each (codes, starts, lengths); gate 1 = a burst taken at
    the edge (bend gate on), 0 = a late one; ref = the board's own bend, which
    the gate counts from (codes at the edge)."""
    exe = os.environ.get('LTICSIM_HARNESS', os.path.join(HERE, 'harness'))
    inp = '\n'.join(' '.join(map(str, [len(x), gate, ref] + list(x) + list(t) + list(d)))
                    for x, t, d in bursts) + '\n'
    out = subprocess.run([exe], input=inp, capture_output=True, text=True, check=True).stdout.split('\n')
    return [tuple(int(v) if i in (0, 4, 7) else v if i == 6 else float(v) for i, v in enumerate(l.split()))
            for l in out if l.strip()]

def line(F):
    return np.array([f[1] if f[0] else np.nan for f in F])

# The band LC measured on the author's board (LZO 1.8843 V, LNV 1041.1 ns/V,
# LRN 1665 ns): zero +/- 0.55 of the span, in codes - what the board's own bend
# is learned in (ltic_bend_track()).
BAND = ((1.8843 - 0.55 * 1665 / 1041.1) * 4096 / 3.3, (1.8843 + 0.55 * 1665 / 1041.1) * 4096 / 3.3)

def track(seq, ref=0.0, band=BAND):
    """ltic_bend_track() over a sequence of bursts (bend, level in codes),
    starting from ref: the board's own bend after each one."""
    exe = os.environ.get('LTICSIM_HARNESS', os.path.join(HERE, 'harness'))
    inp = 'R %f\n' % ref + ''.join('T %f %f %f %f\n' % (b, l, band[0], band[1]) for b, l in seq)
    out = subprocess.run([exe], input=inp, capture_output=True, text=True, check=True).stdout.split('\n')
    return [float(l.split()[0]) for l in out if l.strip()]

def follow(seq, ref=0.0, band=BAND):
    """ltic_bend_follow() over a sequence of bursts (build 71), the ring of
    the last bends empty at the start: the board's own bend after each one,
    and how many times it moved at once."""
    exe = os.environ.get('LTICSIM_HARNESS', os.path.join(HERE, 'harness'))
    inp = 'R %f\n' % ref + ''.join('F %f %f %f %f\n' % (b, l, band[0], band[1]) for b, l in seq)
    out = [l.split() for l in subprocess.run([exe], input=inp, capture_output=True, text=True,
                                             check=True).stdout.split('\n') if l.strip()]
    return [float(o[0]) for o in out], sum(int(o[1]) for o in out)

def late():
    return rng.uniform(45, 70)                        # wake-up, ADC start, VREFINT: 45-70 us

def run(tau):
    print('decay %.0f us' % tau)
    t7 = 53.0 + (N0 // 2 - 1) * CALL + SOFF          # where LRM 0's median sample falls
    for sn in (0.5, 1.0, 1.5):
        X = rng.uniform(2290, 2310, 3000)
        em = np.array([median_read(x, tau, sn) for x in X]) - ideal(X) * np.exp(-t7 / tau)
        ef = line(fit_c([burst(x, tau, sn) for x in X])) - ideal(X)
        print('  ADC noise %.1f LSB   median (LRM 0): sd %.2f LSB   line at the edge: sd %.2f LSB,'
              ' refused %d of %d' % (sn, em.std(), np.nanstd(ef), int(np.isnan(ef).sum()), len(ef)))
        if sn == 1.5: b0 = np.nanmean(ef)        # the model ADC's own offset, ~-0.8 LSB
    X = rng.uniform(2290, 2310, 1000)
    el = line(fit_c([burst(x, tau, 1.5, start=late()) for x in X], gate=0)) - ideal(X)
    en = line(fit_c([burst(x, tau, 1.5, pre=rng.uniform(VREF, x)) for x in X])) - ideal(X)
    print('  noise 1.5, late (from 45-70 us)   line: sd %.2f LSB, %+.2f LSB from the read at the edge'
          % (np.nanstd(el), np.nanmean(el) - b0))
    print('  noise 1.5, no VREFINT precharge   line: sd %.2f LSB, %+.2f LSB  (the sampling capacitor'
          ' left anywhere from VREFINT to the node)' % (np.nanstd(en), np.nanmean(en) - b0))
    xs = np.linspace(2298, 2302, 81); mm, ff = [], []
    for x in xs:
        mm.append(np.mean([median_read(x, tau, 1.0) for _ in range(40)]))
        ff.append(np.nanmean(line(fit_c([burst(x, tau, 1.0) for _ in range(40)]))))
    def lin(y, ref):
        p = np.polyfit(ref, y, 1); r = y - np.polyval(p, ref); return p[0], r.std()
    a = lin(np.array(mm), ideal(xs) * np.exp(-t7 / tau)); b = lin(np.array(ff), ideal(xs))
    print('  near the lock point (noise 1.0)   median: slope %.3f, nonlinearity %.2f LSB rms'
          '   line: slope %.3f, %.3f LSB rms' % (a + b))
    at_edge, late_ = [], []
    for sn in (0.2, 0.5, 1.0, 1.5, 2.0):
        X = rng.uniform(2200, 2400, 2000)
        Fe = fit_c([burst(x, tau, sn) for x in X])
        Fl = fit_c([burst(x, tau, sn, start=late()) for x in X], gate=0)
        at_edge.append('%d' % sum(1 for f in Fe if not f[0]))
        late_.append('%d' % sum(1 for f in Fl if not f[0]))
    print('  refused of 2000, noise 0.2/0.5/1.0/1.5/2.0 LSB: at the edge %s, late %s'
          % ('/'.join(at_edge), '/'.join(late_)))
    tk = burst(2300, tau, 0.0, p_isr=0.0)[1]; tm = tk.mean(); h = (tk[-1] - tk[0]) / 2.0
    c = 6.0 / (tm * tm - h * h / 3.0)
    B = [(adc(2300 * np.exp(-tk / 10.0 / tau) + c * (tk - tm) ** 2, 1.5), tk, np.full(N, 12))
         for _ in range(400)]
    print('  a bend worth 6 codes at the edge, noise 1.5: refused %d%% of the time'
          % round(100 * np.mean([not f[0] for f in fit_c(B)])))
    # The board's: every burst bends by ~-3.1 codes (70 bursts by LB, 04.10), and
    # its conversions scatter by ~2.1 codes from one to the next. Its own draws:
    # the figures above stay as they were.
    st = rng.bit_generator.state
    cb = -3.1 / (tm * tm - h * h / 3.0)
    B = [(adc(2300 * np.exp(-tk / 10.0 / tau) + cb * (tk - tm) ** 2, 2.1), tk, np.full(N, 12))
         for _ in range(2000)]
    print('  bent like the board\'s (-3.1 codes, noise 2.1): refused %.1f%% counted from none,'
          ' %.1f%% from its own bend' % (100 * np.mean([not f[0] for f in fit_c(B)]),
                                         100 * np.mean([not f[0] for f in fit_c(B, ref=-3.1)])))
    # Build 71. Every third conversion off by the same codes (a 10 MHz pickup on
    # Dan's board, 23-28.10: 6-33 codes): each burst's third chosen at random.
    out = []
    for off in (8.0, 15.0, 30.0):
        X = rng.uniform(2290, 2310, 1000); B = []
        for x in X:
            c, tt, d = burst(x, tau, 1.5); g = rng.integers(3)
            c = c.copy(); c[g::3] += int(round(off * rng.choice([-1, 1]))); B.append((c, tt, d))
        F = fit_c(B); e = line(F) - ideal(X)
        out.append('%.0f: within 1 LSB %d, left out %d, refused %d' % (
            off, int(np.sum(np.abs(e - b0) < 1.0)), sum(1 for f in F if f[7] > 0), int(np.isnan(e).sum())))
    print('  every third conversion off, of 1000 (noise 1.5) by %s' % '; by '.join(out))
    # The board's own bend moving with its level (26-27.10: -0.19 codes of bend
    # per code, 1.5 codes of scatter about that): a step takes the reading 80
    # codes down in 20 s and back over ten minutes. Refused here: a bend more
    # than 7.4 codes from the board's (the gate at its ~2.8 codes of noise).
    lv = np.concatenate([np.full(120, 2337.0), 2337.0 - 80.0 * np.minimum(np.arange(20) / 20.0, 1.0),
                         2337.0 - 80.0 * np.exp(-np.arange(900) / 200.0)])
    bs = -3.4 - 0.19 * (lv - 2337.0) + rng.normal(0, 1.5, len(lv))
    seq = list(zip(bs, lv))
    for name, refs in (('followed as in build 70', track(seq, -3.4)), ('with its median', follow(seq, -3.4)[0])):
        prev = np.concatenate([[-3.4], refs[:-1]])
        print('  a step that moves the bend (1040 s), %-24s refused %d' % (name, int(np.sum(np.abs(bs - prev) > 7.4))))
    still = rng.normal(-3.1, 3.0, 43200)
    print('  the bend still, 3 codes of scatter: moved at once %d times in 12 hours'
          % follow(list(zip(still, np.full(43200, 2337.0))), -3.1)[1])
    rng.bit_generator.state = st

def checks():
    ok = True
    tk = 52 + np.round(np.arange(N) * 14.0).astype(int)          # TIM2 ticks from the edge
    dk = np.full(N, 12)                                           # each conversion 1.2 us
    xs = np.round(2300 - 0.008 * tk).astype(int)                  # -0.08 codes per us
    clean = fit_c([(xs, tk, dk)])[0]
    def res(x, t=tk, d=dk, gate=1, ref=0.0): return fit_c([(x, t, d)], gate, ref)[0]
    def no(r, why): return r[0] == 0 and r[6] == why               # refused, and why (LB)
    def without(x, gone, d=dk):
        r = res(x, d=d)
        return r[0] == 1 and all(not (int(r[4]) >> g) & 1 for g in gone) and abs(r[1] - clean[1]) < 0.5
    def spikes(at, h):
        x = xs.copy(); x[at] += h; return x
    def sp_at(k): return [int(v) for v in np.linspace(3, N - 2, k).round()]
    tm = tk.mean(); h = (tk[-1] - tk[0]) / 2.0
    c = 6.0 / (tm * tm - h * h / 3.0)                             # a bend worth 6 codes at the edge
    bent = np.round(2300 - 0.008 * tk + c * (tk - tm) ** 2 + rng.normal(0, 0.5, N)).astype(int)
    leak = np.round(2300 * np.exp(-tk / 10.0 / 27000.0) + rng.normal(0, 0.5, N)).astype(int)
    st = rng.bit_generator.state                                  # the checks below leave
    c5 = -5.0 / (tm * tm - h * h / 3.0); c11 = -11.0 / (tm * tm - h * h / 3.0)   # the draws as they were
    own = np.round(2300 - 0.008 * tk + c5 * (tk - tm) ** 2 + rng.normal(0, 0.5, N)).astype(int)
    far = np.round(2300 - 0.008 * tk + c11 * (tk - tm) ** 2 + rng.normal(0, 0.5, N)).astype(int)
    rng.bit_generator.state = st
    rise5 = xs.copy(); rise5[:5] -= np.array([300, 200, 120, 60, 25])
    rise12 = xs.copy(); rise12[:12] -= np.linspace(400, 30, 12).astype(int)
    KD = min(D - 1, 18)                                           # the longest tail left out (see below)
    def rise_dec(k):                                              # a pulse dying away over k
        x = xs.copy(); x[:k] -= np.round(400 * np.exp(-np.arange(k) / (k / 3.0))).astype(int); return x
    top = np.round(4090 - 0.008 * tk + 20).astype(int)
    slow = dk.copy(); slow[[9, 40]] += 15                         # two conversions an interrupt hit
    late_tk = tk + 500                                            # from 55 us: carried 4x as far
    def thirds(at, hh):                                           # every third, from conversion #at
        x = xs.copy(); x[at::3] += hh; return x
    ALL = (1 << N) - 1
    t3 = thirds(1, 20); far3 = [i for i in sp_at(20) if i % 3 != 1][:10]; t3[far3] += 30
    lvl = [(-3.0, 2340.0)] * 100
    moved, nmoved = follow(lvl + [(7.0, 2290.0)] * 20)
    odd = follow(lvl + [(40.0, 2340.0)])[0]
    rail = follow(lvl + [(70.0, 3950.0)] * 600)[0]
    start = follow([(-8.0, 2340.0)] * 20)[0]
    for name, cond in (
            ('clean line read at the edge', clean[0] == 1 and abs(clean[1] - 2300) < 0.5),
            ('TIM2 stopped -> refused', no(res(xs, np.full(N, 500)), 'other')),
            ('%d conversions -> refused' % 15, no(fit_c([(xs[:15], tk[:15], dk[:15])])[0], 'few')),
            ('stretched conversions left out', without(spikes([9, 40], 25), [9, 40], d=slow)),
            ('20-code spike left out', without(spikes([10], 20), [10])),
            ('four spikes left out', without(spikes([5, 20, 35, 50], 20), [5, 20, 35, 50])),
            ('80/40/20 left out, refitted', without(spikes([7, 30, 52], [80, 40, 20]), [7, 30, 52])),
            # as many 30-code spikes as LTIC_FIT_DROPS lets go, spread over the burst,
            # and one more (build 70: 20, for a detector that picks up a ~23 kHz
            # source from outside the GPSDO; 12 from build 67, 8 before)
            ('%d spikes left out' % D, without(spikes(sp_at(D), 30), sp_at(D))),
            ('%d spikes -> refused' % (D + 1), no(res(spikes(sp_at(D + 1), 30)), 'off')),
            ('pulse still on: 5 left out', without(rise5, [0, 1, 2, 3, 4])),
            ('pulse still on: 12 -> refused', no(res(rise12), 'bend')),
            # one dying away is left out like the spikes while the drops reach
            # (build 67: up to 12 - build 66 refused 9 to 12), and past them refused.
            # With twenty drops (build 70) this model's tail is left out up to 18
            # conversions; from 19 on, the part of it still off the line when the
            # rest settles bends the line, and the bend refuses the burst before
            # the drops run out - refused either way.
            ('pulse dying over %d: left out' % KD, without(rise_dec(KD), list(range(KD)))),
            ('pulse dying over %d -> refused' % (D + 1),
             res(rise_dec(D + 1))[0] == 0 and res(rise_dec(D + 1))[6] in ('off', 'bend')),
            ('a 6-code bend -> refused', no(res(bent), 'bend')),
            ('...but not gated when late', res(bent, t=late_tk, gate=0)[0] == 1),
            ('a board\'s own 5-code bend passes', no(res(own), 'bend') and res(own, ref=-5.0)[0] == 1),
            ('...and 6 codes past it refused', no(res(far, ref=-5.0), 'bend')),
            ('the leak\'s own curve passes', res(leak)[0] == 1 and abs(res(leak)[5]) < 0.1),
            ('off the scale -> refused', no(res(top), 'other')),
            # The board's own bend (04.10, build 64): a railed detector's bursts
            # bend by +70 and must teach nothing; the board's -3.1 still must.
            ('railed bursts teach no bend', abs(track([(70.0, 3950.0)] * 600)[-1]) < 1e-6),
            ('...in-band ones still do', abs(track([(-3.1, 2340.0)] * 200)[-1] + 3.1) < 0.1),
            ('...also after 600 s railed', abs(track([(70.0, 3950.0)] * 600
                                                    + [(-3.1, 2340.0)] * 200)[-1] + 3.1) < 0.1),
            # Build 71: every third conversion off by the same few codes - a 10 MHz
            # pickup, when the conversions follow each other every 16 2/3 ticks -
            # is left out whole on the first line, not one by one, and costs no
            # drop; a third off by less is kept, and so are thirds all apart.
            ('every third 30 high: left out', without(thirds(0, 30), range(0, N, 3))
                                              and res(thirds(0, 30))[7] == 1),
            ('every third 8 low: left out', without(thirds(2, -8), range(2, N, 3))
                                            and res(thirds(2, -8))[7] == 3),
            ('every third 4 off: kept', res(thirds(1, 4))[7] == 0 and int(res(thirds(1, 4))[4]) == ALL),
            ('thirds +30/-15/0: none left out', res(thirds(0, 30) + thirds(1, -15) - xs)[7] == 0),
            ('a third 20 high, 10 spikes too', without(t3, list(range(1, N, 3)) + far3)
                                               and res(t3)[7] == 2),
            # The board's own bend moves with its level (build 71, 26-27.10): when
            # the last LTIC_BEND_WIN bursts' median is more than LTIC_BEND_MAX off,
            # it is taken at once; one odd burst still moves it by 1/32 at most.
            ('a bend that moves is followed', abs(moved[-1] - 7.0) < 0.1 and nmoved >= 1),
            ('...one odd burst is not', abs(odd[-1] - odd[-2]) <= 1.0 / 32 + 1e-6),
            ('...nor railed ones', rail[-1] == rail[99]),
            ('a board\'s -8 taken at the start', start[9] > -1.0 and abs(start[-1] + 8.0) < 0.1)):
        print('  %-32s %s' % (name, 'ok' if cond else 'FAIL')); ok &= bool(cond)
    return ok

if __name__ == '__main__':
    tau = float(sys.argv[1]) if len(sys.argv) > 1 else 27000.0
    print('checks'); good = checks()
    run(tau)
    sys.exit(0 if good else 1)
