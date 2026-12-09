"""Strict digital CSV checks for NANO-03 R6 (seconds throughout)."""
import csv
import math
from statistics import median

ACTIVE = (0, 2, 4, 6)
SYNC = (0, 2, 6)
TOL = 2e-6
TOP = 124
CLOCK = 16_000_000
MIX_DIV = dict(zip(ACTIVE,(64,8,32,256)))

def nominal_period(case,ch):
    n = 1024 if case.startswith('hold-') else MIX_DIV[ch] if case=='mixed' else 64
    return 2*(TOP+1)*n/CLOCK


def need(ok, msg):
    if not ok:
        raise ValueError(msg)


def read_csv(path):
    edges = [[] for _ in range(8)]
    old = initial = None
    last = -1.0
    with open(path, encoding='utf-8-sig', newline='') as f:
        rows = csv.DictReader(f)
        cols = {k.strip().lower(): k for k in (rows.fieldnames or [])}
        names = [f'channel {i}' for i in range(8)]
        need(all(k in cols for k in ['time [s]'] + names), 'CSV columns')
        for row in rows:
            t = float(row[cols['time [s]']])
            v = tuple(int(row[cols[k]]) for k in names)
            need(math.isfinite(t) and t >= 0 and t > last, 'CSV time order')
            need(all(x in (0, 1) for x in v), 'CSV digital levels')
            if old is None:
                initial = v
            else:
                for i in range(8):
                    if v[i] != old[i]:
                        edges[i].append((t, v[i]))
            old, last = v, t
    need(initial is not None and initial[7] == 0, 'Initial MARK')
    return initial, edges


def analyse(path, case):
    initial, e = read_csv(path)
    hold = case in ('hold-sync', 'hold-asy')
    count = 4 if hold else 1
    need([v for _, v in e[7]] == [1, 0] * count, 'MARK sequence')
    w = [(e[7][i][0], e[7][i+1][0]) for i in range(0, 2*count, 2)]
    def within(ch, window):
        lo, hi = window
        return [(t, v) for t, v in e[ch] if lo < t < hi]
    def level(ch, t):
        return next((v for u, v in reversed(e[ch]) if u <= t), initial[ch])
    if case == 'wiring':
        pulses = []
        for ch in range(7):
            p = within(ch, w[0])
            need(level(ch,w[0][0]) == 1 and [v for _,v in p] == [0,1],
                 f'CH{ch} expected one LOW pulse')
            pulses.append([p[0][0],p[1][0]])
        need(all(a[1] < b[0] for a,b in zip(pulses,pulses[1:])), 'Wiring pulse order')
        return dict(windows=w, pulses=pulses)
    for ch in (1,3,5):
        need(not within(ch,(w[0][0],w[-1][1])), f'Unexpected CH{ch} activity')
    def periods(ch, window, reset=False):
        p = within(ch, window)
        r = [t for t,v in p if v==1]
        d = [b-a for a,b in zip(r,r[1:])]
        need(len(d)>=3, f'CH{ch} too few periods')
        m=median(d)
        need(abs(m/nominal_period(case,ch)-1)<=.01, f'CH{ch} nominal period')
        need(all(abs(v-m)<=TOL for v in d) if not reset else
             all(m-TOL<=v<=m+66e-6 for v in d) and sum(abs(v-m)>TOL for v in d)<=1,
             f'CH{ch} period discontinuity')
        f=[t for t,v in p if v==0 and r[0]<t<r[-1]]
        need(len(f)==len(d) and all(a<b<c for a,b,c in zip(r,f,r[1:])), 'Falling edge order')
        duty=sum(b-a for a,b in zip(r,f))/(r[-1]-r[0])
        need(abs(duty-.5)<=.02,'Duty criterion')
        return dict(periods=len(d), median_s=m, min_s=min(d),max_s=max(d),duty_percent=100*duty)
    first=[]
    for ch in ACTIVE:
        p=within(ch,w[0])
        need(level(ch,w[0][0])==0 and p and p[0][1]==1, f'CH{ch} initial LOW/rise')
        first.append(p[0][0])
    spread=max(first)-min(first)
    if case=='serial':
        need(all(b-a>.001 for a,b in zip(first,first[1:])), 'Serial start order/spread')
    elif case!='mixed':
        need(spread<=TOL,'Aligned first edges')
        ref=within(0,w[0]); end=w[0][1]
        for ch in ACTIVE[1:]:
            p=within(ch,w[0])
            need(abs(len(p)-len(ref))<=1 and all(v==u and abs(t-s)<=TOL for (t,v),(s,u) in zip(ref,p)), 'Aligned edge pairs')
            if len(p)!=len(ref):
                need(end-max(p[-1][0],ref[-1][0])<=TOL,'Unmatched aligned edge')
    out=dict(windows=w,first_rises_s=first,first_spread_s=spread,
             periods={str(ch):periods(ch,w[0]) for ch in ACTIVE})
    if hold:
        frozen=SYNC if case=='hold-sync' else (4,)
        free=tuple(ch for ch in ACTIVE if ch not in frozen)
        for ch in frozen:
            need(not within(ch,w[1]), f'CH{ch} not held')
        out['free_continuity']={str(ch):periods(ch,(w[0][0],w[-1][1])) for ch in free}
        out['released']={str(ch):periods(ch,w[2]) for ch in frozen}
        out['reset_window']={str(ch):periods(ch,(w[2][0],w[3][1]),True) for ch in frozen}
    return out



def self_test():
    from pathlib import Path
    from tempfile import TemporaryDirectory
    def fixture(path, case, bad=''):
        hold=case.startswith('hold-')
        init=[1]*7+[0]
        if case!='wiring':
            for ch in ACTIVE:init[ch]=0
        ev={0:{i:v for i,v in enumerate(init)}}
        def put(t,ch,v):ev.setdefault(t,{})[ch]=v
        windows=[(100000,500000)]
        if hold:windows += [(550000,850000),(900000,1250000),(1280000,1600000)]
        for lo,hi in windows:put(lo,7,1);put(hi,7,0)
        if case=='wiring':
            for ch in range(7):
                t=150000+40000*ch
                put(t,ch,0);put(t+20000,ch,1)
            if bad=='coupled':put(150000,1,0);put(170000,1,1)
        else:
            frozen=SYNC if case=='hold-sync' else (4,)
            for j,ch in enumerate(ACTIVE):
                first=150000+(10000*j if case=='serial' else 0)
                if bad=='skew' and ch==6:first+=10
                step=round(nominal_period(case,ch)*500000)
                if bad=='mixed-frequency' and ch==2:step*=2
                level=0
                if hold and ch in frozen:
                    ts=list(range(first,530000,step))+list(range(880000,1700000,step))
                    shift=200 if bad=='reset' else 40
                    ts=[t+(shift if t>=1320000 else 0) for t in ts]
                    if bad=='unheld' and ch==frozen[0]:ts.insert(len(range(first,530000,step)),700000)
                else:
                    ts=list(range(first,1700000 if hold else 600000,step))
                    if hold and bad=='missing' and ch not in frozen:ts=[t for t in ts if not 700000<=t<716000]
                for t in ts:level^=1;put(t,ch,level)
        if bad=='marker':put(450000,7,0);put(460000,7,1)
        with path.open('w',encoding='utf-8',newline='') as f:
            w=csv.writer(f);w.writerow(['Time [s]']+[f'Channel {i}' for i in range(8)])
            v=init[:]
            for t,updates in sorted(ev.items()):
                for ch,x in updates.items():v[ch]=x
                w.writerow([f'{t/1e6:.9f}',*v])
    cases=('wiring','serial','sync-T3','sync-T4','mixed','hold-sync','hold-asy')
    negatives=(('wiring','coupled'),('sync-T3','skew'),('hold-sync','unheld'),('hold-asy','missing'),('hold-sync','reset'),('serial','marker'),('mixed','mixed-frequency'))
    with TemporaryDirectory() as d:
        p=Path(d)/'synthetic.csv'
        for c in cases:fixture(p,c);analyse(p,c)
        for c,bad in negatives:
            fixture(p,c,bad)
            try:analyse(p,c)
            except ValueError:pass
            else:raise AssertionError('Expected rejection: '+bad)
    print('SELF_TEST PASS: 7 positive and 7 negative synthetic CSV tests',flush=True)
