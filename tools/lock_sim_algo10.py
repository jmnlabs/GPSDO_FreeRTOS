"""LOCK-stage simulator for algorithm 10, v1.05 deadband vs v1.06 pair+slope.

Plant and loop constants are the MEASURED ones from the workshop board:
  K        = -379.4 uHz/LSB  -> 0.03794 ns/s of phase rate per LSB
  lsb_per_hz = 1/379.4e-6    = 2635.7
  range_ns = 1880 (LC)       -> deadband 47 ns, detector rails +/-940 ns
LOCK PID from ltic_autotune():  Kp=0, Kd=lsb_per_hz/2000/4, Ki=Kd/10
Step cap = lsb_per_hz*0.004 = 10.54 LSB.  Learning damp/feed-forward disabled
(g_lrn_damp=1, ff=0) so the comparison isolates the phase path.

Disturbance: the board's own frequency wander, modelled as a random walk in
phase RATE whose 1-sigma over one hour equals the drift figure quoted, plus a
constant offset of the same size at t=0. Detector noise: white, sigma 5 ns
(the resolution floor the firmware assumes) + 12 ns of sawtooth residual.
"""
import math, random

LSB_PER_HZ = 1.0/379.4e-6
K_NS       = 379.4e-6/10e6*1e9      # 0.03794 ns/s per LSB (magnitude)
RANGE_NS   = 1880.0
HALF       = RANGE_NS*0.5
KD         = (LSB_PER_HZ/2000.0)/4.0
KI         = (LSB_PER_HZ/2000.0)/40.0
CAP        = LSB_PER_HZ*0.004
SIG_N      = 13.0                    # 5 ns floor + sawtooth residual, rms
SIGMA_FLOOR= 5.0
POL        = -1.0   # PWM up -> phase rate down on this board

CAPMODE='slope'
KROOM=2.0
LAST_IV=[]; LAST_PWM=[]
def run(mode, LIV, drift, hours=6, seed=1, adaptive=True):
    rng = random.Random(seed)
    n   = int(hours*3600)
    # plant
    x    = 0.0                       # true phase, ns
    v    = drift                     # free-running phase rate, ns/s
    rw   = drift/math.sqrt(3600.0)   # per-second rw step -> 1 sigma per hour
    pwm  = 30000.0
    integ= pwm
    # pair-window state
    a_sum=b_sum=0.0; a_n=b_n=0; a_len=0; roll=0
    ms   = SIGMA_FLOOR**2
    prev=None; last_tick=None
    out=[]; ivs=[]; pwmtrace=[]
    for t in range(n):
        v += rng.gauss(0.0, rw)
        x += v - K_NS*(pwm-30000.0)          # PWM pulls the rate down
        if x >  HALF: x =  HALF
        if x < -HALF: x = -HALF
        meas = x + rng.gauss(0.0, SIG_N)
        out.append(x)
        # ---- sampler (v1.06 only, but harmless) ----
        p = int(meas)
        if prev is not None:
            dp = abs(p-prev)
            if dp < 300.0: ms += 0.002*(0.5*dp*dp - ms)
        prev = p
        b_sum += meas; b_n += 1
        sg = max(math.sqrt(ms), SIGMA_FLOOR)
        # ---- cadence ----
        period = LIV
        if mode=='pair' and adaptive and a_n>0 and b_n>0:
            bl = (t-roll) if roll else LIV
            sp = 0.5*(a_len+bl)
            if sp < 1.0: sp = float(LIV)
            sl = abs(b_sum/b_n - a_sum/a_n)/sp
            if sl > 1e-6:
                lim = int(KROOM*sg/sl)
                if lim < 5: lim = 5
                if lim < period: period = lim
        if last_tick is None:
            last_tick = t
            continue
        if (t - last_tick) < period: continue
        ivs.append(t-last_tick); last_tick = t
        # ---- correction ----
        slope_lsb = 0.0
        if mode=='deadband':
            p_eff = meas
            db = max(RANGE_NS/40.0, 6.0)
            if abs(p_eff) <= db: p_eff = 0.0
            else: p_eff -= db if p_eff>0 else -db
        else:
            p_eff = 0.0
            if b_n>0:
                blen = max((t-roll) if roll else period, 1)
                if a_n>0:
                    span = 0.5*(a_len+blen)
                    if span < 1.0: span = float(blen)
                    ma = a_sum/a_n; mb = b_sum/b_n
                    slope = (mb-ma)/span
                    sem_s = sg*math.sqrt(1.0/a_n+1.0/b_n)/span
                    mean  = mb
                    if abs(slope) > 3.0*sem_s:
                        slope_lsb = -POL*slope*(LSB_PER_HZ/100.0)*0.5
                        mean += slope*0.5*blen
                    sem = sg/math.sqrt(b_n)
                    if abs(mean) > 3.0*sem: p_eff = mean
                a_sum, a_n, a_len = b_sum, b_n, blen
                b_sum, b_n = 0.0, 0
                roll = t
        if not (p_eff == 0.0):
            integ += -POL*(KI*p_eff)
        integ += slope_lsb
        integ = min(max(integ,200.0),65300.0)
        u = integ - pwm - POL*KD*p_eff
        cap = CAP
        if CAPMODE=='period': cap = CAP*max(period/30.0,1.0)
        elif CAPMODE=='slope': cap = max(CAP, 4.0*abs(slope_lsb))
        elif CAPMODE=='both':  cap = max(CAP*max(period/30.0,1.0), 4.0*abs(slope_lsb))
        u = min(max(u,-cap),cap)
        pwm = min(max(pwm+u,200.0),65300.0); pwmtrace.append(pwm)
    global LAST_IV, LAST_PWM
    LAST_IV = ivs
    LAST_PWM = pwmtrace
    tail = out[len(out)//3:]
    rms  = math.sqrt(sum(q*q for q in tail)/len(tail))
    return rms, sum(tail)/len(tail), max(abs(q) for q in tail)

if __name__=='__main__':
    for drift in (0.547, 1.5):
        print(f"\n--- drift {drift} ns/s (rms over the last 4 h of 6, mean 3 seeds) ---")
        print(f"{'LIV':>5} {'deadband':>10} {'pair+slope':>11} {'pair mean':>10} {'pair peak':>10}")
        for LIV in (30,60,120,180,240,300,600):
            d = [run('deadband',LIV,drift,seed=s) for s in (1,2,3)]
            p = [run('pair',    LIV,drift,seed=s) for s in (1,2,3)]
            dr = sum(q[0] for q in d)/3
            pr = sum(q[0] for q in p)/3
            pm = sum(q[1] for q in p)/3
            pk = max(q[2] for q in p)
            print(f"{LIV:5d} {dr:10.1f} {pr:11.1f} {pm:10.1f} {pk:10.1f}")
