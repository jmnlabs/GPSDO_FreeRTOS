"""
Alan Cashin's detector, simulated.

Gated counter at 40 MHz: a uniform quantiser of step q = 25 ns. The receiver's
sawtooth (qErr) is the only thing dithering it. Two questions:

  1. Does plain averaging of the quantised readings give the true phase?
     (Alan's "equal number of late and early" assumption.)
  2. What is the transfer function of his proposal — steer the phase so the
     SIGN of qErr predicts which side of a count boundary the pulse lands?
"""
import math, random

Q = 25.0            # ns, one 40 MHz count


def quantise(x):
    """Gated counter: the count reached before the pulse. Bin centre reported."""
    return math.floor(x / Q) * Q + Q / 2.0


def sawtooth(k, A, period):
    """u-blox qErr: a ramp sweeping +/-A, repeating every `period` seconds.
    Deterministic, which is the point — it is not noise, it is a known ramp."""
    ph = (k % period) / period
    return A * (2.0 * ph - 1.0)


def run(theta, A, n, period=47.0, jitter=0.0, uniform=False, phase0=0):
    """theta = true phase offset from a count boundary [ns]."""
    late = 0
    ssum = 0.0
    for i in range(n):
        k = i + phase0
        q = random.uniform(-A, A) if uniform else sawtooth(k, A, period)
        if jitter:
            q += random.gauss(0.0, jitter)
        phi = theta + q
        ssum += quantise(phi)
        if phi >= 0.0:
            late += 1
    return ssum / n, late / n


random.seed(7)

print("=" * 72)
print("1. PLAIN AVERAGE of the quantised reading, vs the true phase.")
print("   The average is unbiased only if the dither spans a WHOLE count.")
print("=" * 72)
for A, label in ((10.4, "u-blox 6, ~+/-10.4 ns  (2A = 20.8 ns, 4.2 ns short)"),
                 (12.5, "exactly one count      (2A = 25.0 ns)"),
                 (25.0, "two counts             (2A = 50.0 ns)")):
    worst = 0.0
    rows = []
    for theta in (-10, -5, -2, 0, 2, 5, 10):
        m, _ = run(float(theta), A, 40000, uniform=True)
        err = m - theta
        worst = max(worst, abs(err))
        rows.append("%+3d->%+6.2f" % (theta, err))
    print("  %-46s worst bias %5.2f ns" % (label, worst))
    print("     err by theta:", "  ".join(rows))

print()
print("=" * 72)
print("2. FRACTION LATE, Alan's idea. Predicted: frac - 1/2 = theta / 2A")
print("=" * 72)
for A in (10.4, 12.5):
    print("  sawtooth +/-%.1f ns:" % A)
    for theta in (-8, -4, -1, 0, 1, 4, 8):
        _, f = run(float(theta), A, 200000, uniform=True)
        est = (f - 0.5) * 2.0 * A
        print("     theta %+5.1f ns -> frac %.4f -> estimate %+6.2f ns  (err %+5.2f)"
              % (theta, f, est, est - theta))

print()
print("=" * 72)
print("3. NOISE of the fraction estimator: sigma ~= A / sqrt(N)")
print("=" * 72)
A = 10.4
for n in (100, 1000, 10000):
    ests = []
    for trial in range(200):
        _, f = run(0.0, A, n, uniform=True)
        ests.append((f - 0.5) * 2.0 * A)
    mean = sum(ests) / len(ests)
    sd = math.sqrt(sum((e - mean) ** 2 for e in ests) / (len(ests) - 1))
    print("  N = %6d s:  sigma %5.3f ns   (A/sqrt(N) = %5.3f)  mean %+6.3f"
          % (n, sd, A / math.sqrt(n), mean))

print()
print("=" * 72)
print("4. THE REAL SAWTOOTH is a ramp, not a random draw. A window that does")
print("   not span whole cycles samples the ramp unevenly and the null shifts.")
print("=" * 72)
A = 10.4
for period in (47.0, 300.0):
    for n in (100, 300, 1000, 3000):
        errs = []
        for start in range(0, 400, 37):
            _, f = run(0.0, A, n, period=period, phase0=start)
            errs.append((f - 0.5) * 2.0 * A)
        spread = max(errs) - min(errs)
        print("  sawtooth period %5.0f s, window %5d s: estimate spans %5.2f ns"
              " (worst |bias| %4.2f)  cycles = %5.1f"
              % (period, n, spread, max(abs(e) for e in errs), n / period))

print()
print("=" * 72)
print("5. NULL ROBUSTNESS: is the null still right if qErr is NOT uniform?")
print("   Triangular and Gaussian qErr, theta = 0.")
print("=" * 72)


def run_shape(theta, n, shape, A):
    late = 0
    for _ in range(n):
        if shape == "tri":
            q = (random.uniform(-A, A) + random.uniform(-A, A)) / 2.0
        elif shape == "gauss":
            q = random.gauss(0.0, A / 2.0)
        else:
            q = random.uniform(-A, A)
        if theta + q >= 0.0:
            late += 1
    return late / n


for shape in ("uniform", "tri", "gauss"):
    f0 = run_shape(0.0, 400000, shape, 10.4)
    f1 = run_shape(1.0, 400000, shape, 10.4)
    slope = (f1 - f0) / 1.0
    print("  %-8s: frac at theta=0 is %.4f (want 0.5000); slope %.4f /ns"
          "  -> gain 1/slope = %5.2f ns per unit fraction"
          % (shape, f0, slope, 1.0 / slope))

print()
print("=" * 72)
print("6. THE SHAPE OF THE AVERAGED READING across a whole count.")
print("   theta swept from one boundary (0) to the next (25 ns).")
print("=" * 72)
for A in (10.4, 12.5):
    print("  sawtooth +/-%.1f ns  (2A = %.1f ns vs one count = 25 ns)" % (A, 2 * A))
    line = []
    for t10 in range(0, 26, 2):
        theta = float(t10)
        m, _ = run(theta, A, 120000, uniform=True)
        line.append("%4.1f:%+6.2f" % (theta, m - theta))
    print("     theta:err  " + "  ".join(line[:7]))
    print("                " + "  ".join(line[7:]))

print()
print("=" * 72)
print("7. PLAIN AVERAGE driven by the REAL ramp over partial cycles.")
print("   theta = 0 (on a boundary), so any error here is the ramp, not the")
print("   quantiser shape.")
print("=" * 72)
for period in (47.0, 300.0):
    for n in (100, 300, 1000, 3000):
        errs = []
        for start in range(0, 400, 37):
            m, _ = run(0.0, 10.4, n, period=period, phase0=start)
            errs.append(m)
        print("  period %5.0f s, window %5d s: averaged reading spans %6.2f ns"
              "  worst %6.2f  (cycles %5.1f)"
              % (period, n, max(errs) - min(errs), max(abs(e) for e in errs),
                 n / period))

print()
print("=" * 72)
print("8. DOES SUBTRACTING qErr PER SAMPLE HELP? mean and sd of")
print("   Q(theta+q)  versus  Q(theta+q) - q,   sawtooth +/-10.4 ns.")
print("=" * 72)
A = 10.4
print("   theta |    raw mean   sd   |  qErr-corrected mean   sd")
for theta in (0.0, 4.0, 8.0, 12.5, 16.0):
    raw, cor = [], []
    for _ in range(200000):
        q = random.uniform(-A, A)
        m = quantise(theta + q)
        raw.append(m)
        cor.append(m - q)
    for lst in (raw, cor):
        pass
    def ms(v):
        mu = sum(v) / len(v)
        sd = math.sqrt(sum((x - mu) ** 2 for x in v) / (len(v) - 1))
        return mu, sd
    mr, sr = ms(raw)
    mc, sc = ms(cor)
    print("   %5.1f | %+8.2f %6.2f  | %+8.2f %6.2f"
          % (theta, mr - theta, sr, mc - theta, sc))
