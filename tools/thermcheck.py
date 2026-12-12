#!/usr/bin/env python3
"""thermcheck.py - is anything in the loop coupled to the OCXO case temperature?

The BMP280 and the AHT20 sit on the OCXO can, so between them they are a
thermometer for the case. This asks whether the case temperature explains any of
what the loop does: the DETECTOR reading (dph), which would mean the ramp's zero
or slope is drifting and the loop is chasing a thermal lie, or the CONTROL demand
(PWM), which would mean the oscillator itself is moving and the loop is correctly
following it.

THREE THINGS THIS SCRIPT EXISTS TO GET RIGHT, because the naive version of this
analysis says "yes, strongly correlated" on data that contains nothing.

1. RESOLUTION. Both sensors report 0.1 C. Nothing is readable at 1 s. But the
   codes DITHER, so a block mean recovers resolution: 300 s of 0.1 C codes
   resolves about 0.001 C, and that is the whole reason this measurement is
   possible at all. Everything below is computed on block means.

2. TRENDS. Over a night the PWM rises with aging and the pressure falls with the
   weather. Correlating two monotone curves returns |r| near 1 and means nothing.
   A linear trend comes out of both series before anything is correlated.

3. THE NULL. Even detrended, both series are heavily autocorrelated, and two
   smooth curves correlate by construction. The p-value here is NOT the textbook
   one - it comes from CIRCULAR SHIFTS of one series against the other, which
   preserve the spectrum and the distribution exactly and destroy only the phase
   relation. On this data the shift null has sd 0.17 at 300 s blocks, so an r of
   0.3 is one and a half sigma, not the 0.004 that a t-test would report.

And one thing it cannot do: at the 30-100 s timescale where this loop's
correlated phase wander lives, a 0.1 C sensor has nothing to say. The script
reports the measured rate of case temperature change so the timescale argument
can be made with a number instead of a shrug.

Usage:  thermcheck.py <capture.log> [more captures...] [--block 300] [--skip 600]

--skip drops the first N seconds of the locked run: the loop is still bringing
the phase home there, and that motion is nothing to do with the weather.

One capture cannot answer this - see the +176 ns/C that a 1.9 h window with
0.31 C of span produced. Give it every capture you have and read the SIGNS.
"""
import re, sys, json, math
import numpy as np

K_NS_PER_LSB = 0.03195          # board constant: ns/s of frequency per PWM LSB

LEARN=re.compile(r'Learn: algo=(\d+) \([a-z_]+\) ph=(-?[\d.]+)ns f=(-?[\d.]+)ps/s sig=([\d.]+)ns R=([\d.]+)')
PWM  =re.compile(r'PWM:(\d+)\s+Vctl:([\d.]+)V\s+(\S+)')
ENV  =re.compile(r'BMP:([\d.]+)C ([\d.]+)hPa\s+AHT:([\d.]+)C ([\d.]+)%rH\s+'
                 r'INA:([\d.]+)V (\d+)mA\s+Vphase:([\d.]+)V dph:(-?[\d.]+)ns')
UP   =re.compile(r'^Up: (\d+)d (\d+):(\d+):(\d+)')

def parse(path):
    rows=[]; cur={}
    for ln in open(path, errors='replace'):
        m=UP.match(ln)
        if m:
            if {'dph','pwm','bmp'} <= cur.keys(): rows.append(cur)
            cur={'t':int(m.group(1))*86400+int(m.group(2))*3600+int(m.group(3))*60+int(m.group(4))}
            continue
        m=PWM.search(ln)
        if m: cur['pwm']=int(m.group(1)); cur['vctl']=float(m.group(2)); cur['state']=m.group(3); continue
        m=ENV.search(ln)
        if m:
            cur['bmp']=float(m.group(1)); cur['hpa']=float(m.group(2)); cur['aht']=float(m.group(3))
            cur['rh']=float(m.group(4)); cur['ina']=int(m.group(6))
            cur['vph']=float(m.group(7)); cur['dph']=float(m.group(8))
    if {'dph','pwm','bmp'} <= cur.keys(): rows.append(cur)
    return rows

def longest_locked(rows, gap=5):
    """The longest run of consecutive tracking seconds. HOLD and ARM are dropped:
    while the loop is not steering, PWM is not a demand and dph is not nulled."""
    k=[x for x in rows if x.get('state')=='KAL']
    if len(k)<600: return []
    t=np.array([x['t'] for x in k],float)
    br=np.where(np.diff(t)>gap)[0]
    segs=np.split(np.arange(len(t)), br+1)
    s=max(segs,key=len)
    return [k[i] for i in s]

def blocks(rows, W):
    t=np.array([x['t'] for x in rows],float)
    keys=[k for k in ('dph','pwm','vctl','bmp','aht','hpa','rh','ina','vph') if k in rows[0]]
    cols={k:np.array([x[k] for x in rows],float) for k in keys}
    out={k:[] for k in keys}; tc=[]
    t0=math.floor(t[0]/W)*W
    while t0 < t[-1]:
        m=(t>=t0)&(t<t0+W)
        if m.sum() >= 0.7*W:
            tc.append(t0+W/2)
            for k in keys: out[k].append(cols[k][m].mean())
        t0+=W
    out={k:np.array(v) for k,v in out.items()}; out['t']=np.array(tc)
    return out

def detrend(t,x,deg=1): return x-np.polyval(np.polyfit(t,x,deg),t)

def shift_test(a,b,nsur=3000,seed=7):
    """r(a,b) and where it falls in the circular-shift null. See note 3."""
    rng=np.random.default_rng(seed)
    a=(a-a.mean())/a.std(); b=(b-b.mean())/b.std(); n=len(a)
    r0=float((a*b).mean())
    null=np.array([float((np.roll(a,int(k))*b).mean()) for k in rng.integers(1,n,nsur)])
    return r0, float((np.abs(null)>=abs(r0)).mean()), float(null.std())

def one(path, W=300, skip=600, quiet=False):
    rows=parse(path)
    if not rows: return None
    k=longest_locked(rows)
    if k and skip>0:
        t0=k[0]['t']; k=[x for x in k if x['t']>=t0+skip]
    if len(k)<3600: 
        if not quiet: print("%-40s  no tracking run of 1 h" % path.split('/')[-1])
        return None
    B=blocks(k,W)
    t=B['t']
    if len(t)<12: return None
    span=B['bmp'].max()-B['bmp'].min()
    if span>10:                      # a sensor glitch, not a temperature
        if not quiet: print("%-40s  sensor glitch (span %.0f C) - skipped" % (path.split('/')[-1],span))
        return None
    Td=detrend(t,B['bmp']); Pd=detrend(t,B['pwm']); Dd=detrend(t,B['dph'])
    if Td.std()<1e-4: return None
    rP,pP,sP=shift_test(Td,Pd); rD,pD,sD=shift_test(Td,Dd)
    res=dict(name=path.split('/')[-1], hours=(t[-1]-t[0])/3600.0, dT=span, n=len(t),
             sens_agree=float(np.corrcoef(B['bmp'],B['aht'])[0,1]),
             oven_agree=float(np.corrcoef(B['bmp'],B['ina'])[0,1]),
             slope_pwm=float(np.polyfit(Td,Pd,1)[0]), slope_dph=float(np.polyfit(Td,Dd,1)[0]),
             r_pwm=rP, p_pwm=pP, null_pwm=sP, r_dph=rD, p_dph=pD, null_dph=sD)
    res['frac_per_C']=res['slope_pwm']*K_NS_PER_LSB*1e-9
    # how fast the case can actually move, for the timescale argument
    B9=blocks(k,900)
    if len(B9['t'])>3:
        rate=np.abs(np.diff(B9['bmp'])/np.diff(B9['t']))
        res['max_dTdt_C_per_h']=float(rate.max()*3600)
    return res

def main(argv):
    W=300; skip=600; paths=[]
    i=0
    while i < len(argv):
        if argv[i]=='--block': W=int(argv[i+1]); i+=2
        elif argv[i]=='--skip': skip=int(argv[i+1]); i+=2
        else: paths.append(argv[i]); i+=1
    if not paths:
        print(__doc__); return 1
    R=[r for r in (one(p,W,skip) for p in paths) if r]
    if not R: print("nothing usable"); return 1
    print("block %d s, first %d s of each locked run dropped;  p from circular shifts, NOT from a t-test\n" % (W,skip))
    print("%-34s %5s %5s | %8s %7s %6s | %8s %7s %6s | %8s"%(
        "capture","hrs","dT_C","dph/C","r","p","PWM/C","r","p","sensors"))
    for r in R:
        print("%-34s %5.1f %5.2f | %+8.2f %+7.3f %6.3f | %+8.2f %+7.3f %6.3f | %+6.3f"%(
            r['name'][:34], r['hours'], r['dT'], r['slope_dph'], r['r_dph'], r['p_dph'],
            r['slope_pwm'], r['r_pwm'], r['p_pwm'], r['sens_agree']))
    sd=np.array([r['slope_dph'] for r in R]); sp=np.array([r['slope_pwm'] for r in R])
    good=np.abs(sd)<50
    print("\nSIGNS ARE THE TEST. A real coefficient of the hardware repeats; noise does not.")
    print("  dph/C : %d negative, %d positive, median %+0.2f ns/C   (%d outliers past |50| dropped)"%(
        (sd[good]<0).sum(),(sd[good]>0).sum(),np.median(sd[good]),(~good).sum()))
    print("  PWM/C : %d negative, %d positive, median %+0.2f LSB/C = %+0.1e /C"%(
        (sp<0).sum(),(sp>0).sum(),np.median(sp),np.median(sp)*K_NS_PER_LSB*1e-9))
    n=len(R); hits=sum(1 for r in R if r['p_dph']<0.05)
    print("  p<0.05 on dph in %d of %d captures; %0.1f expected by chance at this many tests."%(n and hits,n,0.05*n))

    # POOLED, on the captures that can actually carry the question: a slope needs
    # both a lever (span) and a length (hours). Short windows with small dT are
    # what produce the +176 ns/C headlines.
    Q=[r for r in R if r['hours']>=3.0 and r['dT']>=0.5]
    if len(Q)>=4:
        w=np.array([r['dT']*math.sqrt(r['hours']) for r in Q])
        rng=np.random.default_rng(5)
        print("\nPOOLED over the %d captures with >=3 h and >=0.5 C (weighted by dT*sqrt(hours)):"%len(Q))
        for lab,key,unit,scale in (("dph",'slope_dph',"ns/C",1.0),("PWM",'slope_pwm',"LSB/C",1.0)):
            v=np.array([r[key] for r in Q])
            est=float((v*w).sum()/w.sum())
            bs=np.array([float(np.average(v[i],weights=w[i])) for i in rng.integers(0,len(v),(4000,len(v)))])
            lo,hi=np.percentile(bs,[2.5,97.5])
            extra=""
            if key=='slope_pwm':
                extra="  =  %+0.1e .. %+0.1e /C"%(lo*K_NS_PER_LSB*1e-9,hi*K_NS_PER_LSB*1e-9)
            print("  %-4s %+7.2f %s   95%% CI %+0.2f .. %+0.2f%s"%(lab,est,unit,lo,hi,extra))
        print("  A confidence interval that straddles zero is the answer: not 'no effect', but")
        print("  'smaller than this board can show', and the interval is the number to quote.")
    if 'max_dTdt_C_per_h' in R[0]:
        mx=max(r['max_dTdt_C_per_h'] for r in R)
        print("\nTIMESCALE. Fastest case temperature rate seen: %.2f C/hour = %.4f C in 37 s"%(mx,mx*37/3600))
        print("  A 2.5 ns phase excursion in 37 s needs 6.7e-11 of frequency. At 1e-10/C that is 0.7 C")
        print("  inside 37 s. The case cannot do that; nothing thermal lives at this loop's timescale.")
    return 0

if __name__=='__main__':
    sys.exit(main(sys.argv[1:]))
