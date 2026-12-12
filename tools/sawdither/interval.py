"""
Alan's own sentence, taken literally: "if qErr says the pulse is early, then I
know the true value is somewhere between 0 and qErr."

Each second gives an INTERVAL for the true phase, not a point:
    pulse in the upper bin  ->  theta >= -q
    pulse in the lower bin  ->  theta <  -q
Intersect the intervals and the answer is squeezed from both sides. This
converges far faster than averaging, because it uses WHERE the sawtooth was,
not just which side it fell on.
"""
import math, random

Q = 25.0


def bin_of(x):
    return math.floor(x / Q)


def sawtooth(k, A, period):
    ph = (k % period) / period
    return A * (2.0 * ph - 1.0)


def interval_run(theta_fn, n, A, period, jitter=0.0, bad_rate=0.0,
                 window=None, seed=1):
    """Returns (lo, hi) after n seconds. window = forget bounds older than this."""
    rnd = random.Random(seed)
    los, his = [], []
    for k in range(n):
        theta = theta_fn(k)
        q = sawtooth(k, A, period)
        meas_q = q
        if jitter:
            q = q + rnd.gauss(0.0, jitter)
        if bad_rate and rnd.random() < bad_rate:
            meas_q = rnd.uniform(-A, A)     # a mispaired / stale qErr
        b = bin_of(theta + q)
        lo = b * Q - meas_q
        hi = lo + Q
        los.append((k, lo)); his.append((k, hi))
        if window:
            los = [x for x in los if k - x[0] < window]
            his = [x for x in his if k - x[0] < window]
    return max(l for _, l in los), min(h for _, h in his)


A, P = 10.4, 47.3
print("=" * 74)
print("INTERVAL INTERSECTION, static phase, sawtooth +/-10.4 ns, period 47.3 s")
print("=" * 74)
print("      N |  bracket width |   centre error   (fraction estimator ~ A/sqrt(N))")
for n in (30, 100, 300, 1000, 3000, 10000):
    for theta in (3.7,):
        lo, hi = interval_run(lambda k: theta, n, A, P)
        print("  %5d |   %8.3f ns  |   %+7.3f ns        %6.3f ns"
              % (n, hi - lo, (lo + hi) / 2 - theta, A / math.sqrt(n)))

print()
print("=" * 74)
print("WITH THE OSCILLATOR DRIFTING (0.01 ns/s = 1e-11 uncorrected)")
print("A stale bound describes an old phase, so the bracket eventually INVERTS")
print("(lo > hi) - which is itself the signal that the window is too long.")
print("=" * 74)
drift = 0.01
for window in (None, 64, 256, 1024):
    lo, hi = interval_run(lambda k: 3.7 + drift * k, 2000, A, P, window=window)
    tag = "all history" if window is None else "%4d s window" % window
    print("  %-14s after 2000 s: bracket %+8.3f .. %+8.3f  (width %+8.3f)"
          "   true now %+6.2f"
          % (tag, lo, hi, hi - lo, 3.7 + drift * 2000))

print()
print("=" * 74)
print("ROBUSTNESS: 1 bad qErr in 1000 (mispaired or stale), static phase")
print("=" * 74)
for bad in (0.0, 0.001, 0.01):
    widths = []
    errs = []
    for s in range(20):
        lo, hi = interval_run(lambda k: 3.7, 1000, A, P, bad_rate=bad, seed=s)
        widths.append(hi - lo)
        errs.append((lo + hi) / 2 - 3.7)
    print("  bad rate %5.3f: width %+8.3f .. %+8.3f   worst centre error %+7.3f"
          % (bad, min(widths), max(widths), max(abs(e) for e in errs)))

print()
print("=" * 74)
print("SAME, but with 2 ns rms of receiver jitter the qErr does NOT describe")
print("(the ruler is only as good as the pulse it measures)")
print("=" * 74)
for j in (0.0, 0.5, 2.0):
    widths, errs = [], []
    for s in range(20):
        lo, hi = interval_run(lambda k: 3.7, 1000, A, P, jitter=j, seed=s)
        widths.append(hi - lo); errs.append((lo + hi) / 2 - 3.7)
    print("  jitter %4.1f ns: width %+8.3f .. %+8.3f   worst centre error %+7.3f"
          % (j, min(widths), max(widths), max(abs(e) for e in errs)))
