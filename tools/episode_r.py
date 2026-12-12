#!/usr/bin/env python3
"""episode_r.py - does R stay flat through an episode recovery?

The R/Sf estimators are frozen while the loop is commanding motion ("moving"),
and since build 37 that guard measures the commanded rate with KC rather than
KT - see the note at its site. The guard was shipped on the argument, because
the simulator's plants contain cold starts rather than the episode recoveries
real GPS produces. This is where the measurement can still come from.

If the guard works, R is FLAT across an episode boundary: the loop's own nulling
motion does not enter the estimator. If it bumps, the guard is letting the
transient in, and the size of the bump is how much.

Usage:  episode_r.py <capture.log> [--cut 5] [--win 61] [--skip 900]
"""
import re, sys, statistics as S

def parse(path):
    rows, cur = [], None
    for ln in open(path, errors='replace'):
        ln = ln.rstrip('\r\n')
        m = re.search(r'Up: (\d+)d (\d+):(\d+):(\d+)', ln)
        if m:
            if cur and 'dph' in cur and 'R' in cur: rows.append(cur)
            d,h,mi,s = map(int, m.groups()); cur = {'t': d*86400+h*3600+mi*60+s}
            continue
        if cur is None: continue
        m = re.search(r'dph:(-?[\d.]+)ns', ln)
        if m: cur['dph'] = float(m.group(1))
        m = re.search(r'Learn: algo=13 .*R=([\d.]+)', ln)
        if m: cur['R'] = float(m.group(1))
        m = re.search(r'Vctl:[\d.]+V\s+(\S+)', ln)
        if m: cur['state'] = m.group(1)
    if cur and 'dph' in cur and 'R' in cur: rows.append(cur)
    return rows

def main():
    a = sys.argv
    cut  = float(a[a.index('--cut')+1])  if '--cut'  in a else 5.0
    win  = int(a[a.index('--win')+1])    if '--win'  in a else 61
    skip = int(a[a.index('--skip')+1])   if '--skip' in a else 900
    rows = parse(a[1])
    t0 = rows[0]['t']
    rows = [r for r in rows if r['t']-t0 >= skip]
    if len(rows) < 2*win: sys.exit("too short after --skip")
    d = [r['dph'] for r in rows]
    h = win//2
    dev = [abs(d[i]-S.median(d[max(0,i-h):min(len(d),i+h+1)])) for i in range(len(d))]
    quiet = [dev[i] < cut for i in range(len(d))]
    # episode = a run of not-quiet; report R before / during / after each
    eps, i = [], 0
    while i < len(d):
        if not quiet[i]:
            j = i
            while j < len(d) and not quiet[j]: j += 1
            if j-i >= 3: eps.append((i, j-1))
            i = j
        else: i += 1
    print(f"{len(eps)} episodes (deviation >= {cut} ns, window {win} s), "
          f"{100*sum(1 for q in quiet if not q)/len(quiet):.1f}% of seconds")
    if not eps: return
    W = 120
    bumps = []
    for a0, b0 in eps:
        pre  = [rows[k]['R'] for k in range(max(0,a0-W), a0)          if True]
        dur  = [rows[k]['R'] for k in range(a0, b0+1)]
        post = [rows[k]['R'] for k in range(b0+1, min(len(rows), b0+1+W))]
        if len(pre) < 30 or len(post) < 30: continue
        bump = max(dur+post) - S.mean(pre)
        bumps.append(bump)
    if not bumps:
        print("no episode had enough quiet either side to score"); return
    bumps.sort()
    print(f"scored {len(bumps)} of them; R excursion above the pre-episode mean [ns]:")
    print(f"   median {bumps[len(bumps)//2]:+.3f}   90th pct {bumps[int(0.9*len(bumps))]:+.3f}"
          f"   worst {bumps[-1]:+.3f}")
    print("   FLAT (guard holding) if the median is within the R quantisation, "
          "~0.01 ns; a bump of 0.1 ns or more is the guard letting the")
    print("   nulling transient into the estimator.")
    Rs = [r['R'] for r in rows]
    print(f"   R over the whole window: mean {S.mean(Rs):.3f}  sd {S.pstdev(Rs):.3f}  "
          f"min {min(Rs):.3f}  max {max(Rs):.3f}")

main()
