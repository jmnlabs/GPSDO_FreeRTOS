#!/usr/bin/env python3
"""bench.py - score loop configurations over every night plant and several seeds.

run.sh answers "did this change help on this plant"; this answers "how does
configuration A compare with B across all the plants we have", with the numbers
a GPSDO is judged by rather than phase sd alone:

  sd, max   true phase: standard deviation and largest excursion [ns]
  act       DAC activity: mean |change of the applied control| per second [LSB]
  worst     largest single change of the applied control [LSB]
  A10..A1000  overlapping ADEV of the true phase at 10/30/100/300/1000 s
  dsd       sd of the phase as the DETECTOR sees it (its slow error included,
            its white noise not) - what a bench log is scored against

Each plant row is the mean over the seeds; GEOMEAN is the geometric mean over
the plants, so no single plant dominates.

  bench.py build [tag]                 compile loopsim against this tree's
                                       gpsdo_algorithms.cpp into a temp dir
  bench.py run [tag] name:algo[:K=V,...] ... [--seeds N] [--plants a,b] [--hw]

  e.g.  bench.py build && bench.py run a11:11 a12:12 a12old:12:LOOPSIM_MM=0 \\
            a13:13 a13old:13:LOOPSIM_KT=100,LOOPSIM_KC=33 \\
            a13wander:13:LOOPSIM_DNOISE=2.6,LOOPSIM_DTAU=45

Every LOOPSIM_* knob of loopsim.cpp can be given per configuration. The
detector noise is 2.45 ns white unless a knob says otherwise.

Without --plants a run uses the four plants build 60 was scored on.

--hw scores the way a board's log is scored, in the scenario that reproduced
the board's own runs (build 61, see README): the 29.09 algo-11 night (0929a11)
unless --plants says otherwise; LOOPSIM_RWFM=0.1, LOOPSIM_DNOISE=1.5 and
LOOPSIM_DTAU=45 unless the shell or a configuration sets them; 2.04 ns white.
Columns: sd and 64-s mean (slow) of the logged phase (det plus white noise),
its ADEV at 256/1024/4096 s, whole-LSB PWM changes per hour, mean |change| per
second, true phase sd. The white noise added for scoring is a fresh draw, not
the one the loop acted on (the dump does not carry it): the sd is the same,
the slow part and the ADEV come out slightly pessimistic for a fast loop.
"""
import os, sys, subprocess, shutil, tempfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
TREE = os.path.abspath(os.path.join(HERE, '..', '..'))
BINS = os.path.join(tempfile.gettempdir(), 'gpsdo_bench')
# plant file, seconds skipped before scoring (the pull-in the capture began with)
PLANTS = {
    '0826a11': ('20260826_algo11.csv', 1800),
    '0826a12': ('20260826_algo12.csv', 1800),
    '0903a13': ('20260903_algo13_night.csv', 1800),
    '0927':    ('20260927_algo12_mf3_night.csv', 3600),
    '0929a11': ('20260929_algo11_night.csv', 3600),
}
TAUS = [10, 30, 100, 300, 1000]
DEFAULT_PLANTS = ['0826a11', '0826a12', '0903a13', '0927']
HW_ENV = {'LOOPSIM_RWFM': '0.1', 'LOOPSIM_DNOISE': '1.5', 'LOOPSIM_DTAU': '45'}
HW_WHITE = 2.04
HW_TAUS = [256, 1024, 4096]


def build(tag):
    d = os.path.join(BINS, 'bin_' + tag)
    shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    stub = os.path.join(d, 'stub')
    shutil.copytree(os.path.join(TREE, 'tools', 'hostcheck', 'stub'), stub)
    # The arm model needs the event bit the firmware sets; hostcheck's stub
    # discards it.
    p = os.path.join(stub, 'FreeRTOS.h'); s = open(p).read()
    old = "static inline EventBits_t xEventGroupSetBits(EventGroupHandle_t,EventBits_t){return 0;}"
    new = ("extern unsigned long g_sim_evt;\nstatic inline EventBits_t xEventGroupSetBits"
           "(EventGroupHandle_t,EventBits_t b){ g_sim_evt |= (unsigned long)b; return 0;}")
    assert old in s, 'hostcheck stub changed: update bench.py'
    open(p, 'w').write(s.replace(old, new))
    sk = os.path.join(TREE, 'GPSDO_FreeRTOS')
    fl = ['g++', '-std=gnu++17', '-fpermissive', '-w', '-O2', '-I' + sk, '-I' + stub]
    subprocess.run(fl + ['-c', os.path.join(sk, 'gpsdo_algorithms.cpp'), '-o', os.path.join(d, 'a.o')], check=True)
    subprocess.run(fl + ['-c', os.path.join(HERE, 'loopsim.cpp'), '-o', os.path.join(d, 'l.o')], check=True)
    subprocess.run(['g++', os.path.join(d, 'l.o'), os.path.join(d, 'a.o'), '-o', os.path.join(d, 'loopsim')], check=True)
    print('built', os.path.join(d, 'loopsim'))


def adev(x, m):
    x = x * 1e-9; n = len(x)
    if n < 3 * m:
        return float('nan')
    d = x[2 * m:] - 2 * x[m:n - m] + x[:n - 2 * m]
    return float(np.sqrt(np.mean(d * d) / (2.0 * m * m)))


def one(binp, plant, skip, algo, env, seed):
    fd, dump = tempfile.mkstemp(suffix='.csv'); os.close(fd)
    e = dict(os.environ, LOOPSIM_SKIP=str(skip), LOOPSIM_DUMP=dump); e.update(env)
    subprocess.run([binp, plant, str(algo), '2.45', str(seed)], env=e, capture_output=True, text=True)
    d = np.genfromtxt(dump, delimiter=',', names=True); os.unlink(dump)
    ph = d['phase'][skip:]; da = np.abs(np.diff(d['pwm'][skip:]))
    dsd = d['det'][skip:].std() if 'det' in d.dtype.names else float('nan')
    return np.array([ph.std(), np.max(np.abs(ph)), da.mean(), da.max()]
                    + [adev(ph, t) for t in TAUS] + [dsd])


def one_hw(binp, plant, skip, algo, env, seed):
    fd, dump = tempfile.mkstemp(suffix='.csv'); os.close(fd)
    e = dict(HW_ENV); e.update(os.environ); e.update(LOOPSIM_SKIP=str(skip), LOOPSIM_DUMP=dump); e.update(env)
    subprocess.run([binp, plant, str(algo), str(HW_WHITE), str(seed)], env=e, capture_output=True, text=True)
    d = np.genfromtxt(dump, delimiter=',', names=True); os.unlink(dump)
    x = d['det'][skip:] + np.random.default_rng(seed).normal(0.0, HW_WHITE, len(d) - skip)
    slow = np.convolve(x, np.ones(64) / 64.0, 'valid')
    dp = np.abs(np.diff(np.round(d['pwm'][skip:])))
    return np.array([x.std(), slow.std()] + [adev(x, t) for t in HW_TAUS]
                    + [(dp > 0).sum() * 3600.0 / len(x), dp.mean(), d['phase'][skip:].std()])


def run(tag, specs, seeds, plants, hw=False):
    binp = os.path.join(BINS, 'bin_' + tag, 'loopsim')
    if not os.path.exists(binp):
        sys.exit('no %s: run "bench.py build %s" first' % (binp, tag))
    if hw:
        print('%-14s %-8s %6s %6s ' % ('config', 'plant', 'dph sd', 'slow')
              + ' '.join('%8s' % ('A%d' % t) for t in HW_TAUS) + '  chg/h    act  true sd')
        row = lambda n, p, r: print('%-14s %-8s %6.2f %6.2f ' % (n, p, r[0], r[1])
                                    + ' '.join('%8.2e' % v for v in r[2:5])
                                    + ' %6.0f %6.3f %8.2f' % (r[5], r[6], r[7]))
    else:
        print('%-14s %-8s %6s %6s %6s %5s ' % ('config', 'plant', 'sd', 'max', 'act', 'worst')
              + ' '.join('%8s' % ('A%d' % t) for t in TAUS) + '    dsd')
        row = lambda n, p, r: print('%-14s %-8s %6.2f %6.1f %6.3f %5.1f ' % (n, p, r[0], r[1], r[2], r[3])
                                    + ' '.join('%8.2e' % v for v in r[4:-1]) + ' %6.2f' % r[-1])
    fn = one_hw if hw else one
    for spec in specs:
        parts = spec.split(':'); name, algo = parts[0], int(parts[1])
        env = dict(kv.split('=', 1) for kv in parts[2].split(',')) if len(parts) > 2 and parts[2] else {}
        allr = []
        for pk in plants:
            f, skip = PLANTS[pk]
            r = np.mean([fn(binp, os.path.join(HERE, 'plant', f), skip, algo, env, s)
                         for s in range(1, seeds + 1)], axis=0)
            allr.append(r); row(name, pk, r)
        if len(allr) > 1:
            row(name, 'GEOMEAN', np.exp(np.mean(np.log(np.array(allr)), axis=0)))


if __name__ == '__main__':
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == 'build':
        build(a[1] if len(a) > 1 else 'tree')
    elif a[0] == 'run':
        a = a[1:]; seeds = 3; plants = list(DEFAULT_PLANTS); hw = '--hw' in a
        if hw:
            a.remove('--hw'); plants = ['0929a11']
        if '--seeds' in a:
            i = a.index('--seeds'); seeds = int(a[i + 1]); del a[i:i + 2]
        if '--plants' in a:
            i = a.index('--plants'); plants = a[i + 1].split(','); del a[i:i + 2]
        tag = 'tree'
        if a and ':' not in a[0]:
            tag = a.pop(0)
        run(tag, a, seeds, plants, hw)
    else:
        sys.exit(__doc__)
