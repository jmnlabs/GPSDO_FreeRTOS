#!/usr/bin/env python3
"""mkplant.py - reconstruct a loopsim plant from a tuner capture.

    pwm_required = pwm_applied + (d phase/dt) / K          [LSB]

with K = 0.03195 ns/s per PWM LSB, measured on this board. See the header of
loopsim.cpp for the derivation and for why the SIGN must be checked per board
rather than assumed: the reconstruction works for either polarity, but only one
of them yields a plausible oscillator - the other demands far faster motion to
explain the same data. This script computes both and reports them, and refuses
to guess when they are close.

THE SLOPE IS FITTED, NOT DIFFERENCED. The detector's white noise is ~2.6 ns;
differencing consecutive readings would put ~115 LSB of noise into a required
control that really moves a few LSB in hours, and the resulting plant would
demand violent control for reasons that are nothing to do with the oscillator.
So the slope comes from a centred least-squares line over WIN seconds, whose
noise is sigma*sqrt(12/WIN^3) - 0.02 LSB at WIN=600, against a plant range of
several LSB.

Usage:  mkplant.py <capture.log> <out.csv> [--win 600] [--skip 900]
        --skip drops the pull-in, where the loop's own motion dominates.
"""
import re, sys, math, statistics as S

K = 0.03195          # ns/s of phase per PWM LSB

def parse(path):
    rows, cur = [], None
    for ln in open(path, errors='replace'):
        ln = ln.rstrip('\r\n')
        m = re.search(r'Up: (\d+)d (\d+):(\d+):(\d+)', ln)
        if m:
            if cur and 'pwm' in cur and 'dph' in cur: rows.append(cur)
            d,h,mi,s = map(int, m.groups()); cur = {'t': d*86400+h*3600+mi*60+s}
            continue
        if cur is None: continue
        if ln.startswith('PWM:'):
            cur['pwm'] = float(re.search(r'PWM:(\d+)', ln).group(1))
            m2 = re.search(r'V\s+(\S+)\s*$', ln); cur['state'] = m2.group(1) if m2 else '?'
        m = re.search(r'dph:(-?[\d.]+)ns', ln)
        if m: cur['dph'] = float(m.group(1))
        m = re.search(r'qErr=(-?[\d.]+)ns', ln)
        if m: cur['qerr'] = float(m.group(1))
    if cur and 'pwm' in cur and 'dph' in cur: rows.append(cur)
    return rows

def slope(y, i, half):
    """least-squares slope of y over [i-half, i+half], x in seconds"""
    a, b = max(0, i-half), min(len(y), i+half+1)
    n = b-a
    xs = [k-(a+b-1)/2.0 for k in range(a, b)]
    sxx = sum(x*x for x in xs)
    return sum(xs[k]*y[a+k] for k in range(n))/sxx

def main():
    src, out = sys.argv[1], sys.argv[2]
    win  = int(sys.argv[sys.argv.index('--win')+1])  if '--win'  in sys.argv else 600
    skip = int(sys.argv[sys.argv.index('--skip')+1]) if '--skip' in sys.argv else 900
    rows = parse(src)
    t0 = rows[0]['t']
    rows = [r for r in rows if r['t']-t0 >= skip]
    # contiguity: the reconstruction assumes one row per second
    gaps = sum(1 for i in range(1, len(rows)) if rows[i]['t'] != rows[i-1]['t']+1)
    ph  = [r['dph'] for r in rows]
    pwm = [r['pwm'] for r in rows]
    half = win//2
    sl = [slope(ph, i, half) for i in range(len(ph))]     # ns/s
    # AND THE APPLIED PWM IS SMOOTHED TOO, over the same window.
    #
    # The identity d(phase)/dt = -(applied - required)*K holds instantaneously,
    # but `applied` is an INTEGER on this board: the loop writes whole LSBs and
    # the sub-LSB part lives in the 24-bit timer, which the capture does not log.
    # Reconstructing from the integer therefore hands the loop's own dither
    # straight to the plant - the first attempt at this produced a required
    # control stepping 0.14 LSB/s, which is the dither exactly, and left the two
    # polarities indistinguishable because the real signal was buried under it.
    # Since `required` is smooth by assumption (it is an oscillator, not a
    # controller), smoothing both sides over the same window is the estimator
    # the identity licenses.
    def box(y, i, h):
        a, b = max(0, i-h), min(len(y), i+h+1)
        return sum(y[a:b])/(b-a)
    pwm = [box(pwm, i, half) for i in range(len(pwm))]
    for sign, name in ((+1.0, 'as written'), (-1.0, 'opposite')):
        req = [pwm[i] + sign*sl[i]/K for i in range(len(ph))]
        d = [abs(req[i+1]-req[i]) for i in range(len(req)-1)]
        print(f"  sign {name:10s}: range {max(req)-min(req):7.3f} LSB   "
              f"|d| mean {S.mean(d):.5f}  max {max(d):.5f} LSB/s")
    reqs = {}
    for sign in (+1.0, -1.0):
        r = [pwm[i] + sign*sl[i]/K for i in range(len(ph))]
        reqs[sign] = (max(r)-min(r), r)
    a, b = reqs[+1.0][0], reqs[-1.0][0]
    forced = None
    if '--sign' in sys.argv: forced = float(sys.argv[sys.argv.index('--sign')+1])
    if forced is not None:
        sign = forced
        print(f"  sign FORCED to {sign:+.0f} by the caller")
    elif min(a, b) > 0.7*max(a, b):
        # AND A WELL-CONTROLLED CAPTURE CANNOT ANSWER THIS, which is worth
        # stating rather than working around. The polarity separates the two
        # reconstructions only through the slope term; a loop that holds the
        # phase near zero has almost no slope, so `required` comes out close to
        # `applied` whichever sign is used. The 26.08 capture could decide it
        # (3.3 LSB against 8.6) because that loop was worse. The answer is a
        # board property, not a per-capture one: pass --sign once it is known,
        # and re-derive it only on a board whose EFC wiring differs.
        sys.exit("the two polarities are within 30% of each other - this capture "
                 "cannot determine the sign (the loop held the phase too well). "
                 "Pass --sign +1 or --sign -1 from a capture that could, and say "
                 "in the commit which one that was.")
    else:
        sign = +1.0 if a < b else -1.0
    req = reqs[sign][1]
    print(f"  chosen: sign {'as written' if sign>0 else 'opposite'} "
          f"(the gentler oscillator), {len(req)} rows, {gaps} timestamp gaps")
    with open(out, 'w') as f:
        f.write("pwm_req,qerr\n")
        for i, r in enumerate(rows):
            f.write(f"{req[i]:.4f},{r.get('qerr', 0.0):.1f}\n")
    print(f"  wrote {out}")

main()
