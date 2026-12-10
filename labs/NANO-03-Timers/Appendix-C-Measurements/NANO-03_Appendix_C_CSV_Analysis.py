#!/usr/bin/env python3
"""Offline teaching analyser for 8-channel Logic 2 digital CSV. No hardware I/O.
Results are derived from supplied bytes, not a certificate of physical origin.
Python 3.10+; timestamps must be nonnegative integral nanoseconds.
"""
import argparse
import bisect
import csv
import hashlib
import io
import json
from decimal import Decimal, InvalidOperation
from pathlib import Path
from statistics import median

NS = 1_000_000_000
HEADER = ['Time [s]'] + [f'Channel {i}' for i in range(8)]


def need(ok, message):
    if not ok:
        raise ValueError(message)


def parse(raw):
    """Change records, not uniformly sampled rows. Preserve all eight channels."""
    reader = csv.reader(io.StringIO(raw.decode('utf-8-sig'), newline=''))
    head = next(reader, None)
    need(head is not None and [x.strip().lower() for x in head] ==
         [x.lower() for x in HEADER], 'expected ordered Time [s], Channel 0..7')
    initial = old = None
    last = -1
    edges = [[] for _ in range(8)]
    count = 0
    for row in reader:
        need(len(row) == 9, 'wrong row width')
        try:
            t = Decimal(row[0]) * NS
            need(t.is_finite() and t >= 0 and t == t.to_integral_value(),
                 'invalid timestamp or sub-nanosecond precision')
            t = int(t)
        except (InvalidOperation, OverflowError) as exc:
            raise ValueError('invalid timestamp') from exc
        need(t > last, 'timestamps must increase strictly')
        need(all(v.strip() in ('0', '1') for v in row[1:]), 'nonbinary level')
        v = tuple(int(x) for x in row[1:])
        if old is None:
            initial, start = v, t
        else:
            for ch, (a, b) in enumerate(zip(old, v)):
                if a != b:
                    edges[ch].append((t, b))
        old, last = v, t
        count += 1
    need(count >= 2, 'empty or truncated trace')
    need(initial[7] == 0, 'initial MARK must be LOW')
    marks = edges[7]
    need(len(marks) > 0 and len(marks) % 2 == 0 and
         [v for _, v in marks] == [1, 0] * (len(marks)//2),
         'MARK windows incomplete')
    windows = [(marks[i][0], marks[i+1][0]) for i in range(0, len(marks), 2)]
    return dict(initial=initial, start=start, end=last, rows=count,
                edges=edges, windows=windows)


def level(trace, ch, t):
    es = trace['edges'][ch]
    i = bisect.bisect_right(es, (t, 1))
    return es[i-1][1] if i else trace['initial'][ch]


def clipped(trace, ch, lo, hi):
    return [(t, v) for t, v in trace['edges'][ch] if lo < t < hi]


def high_ns(trace, ch, lo, hi):
    v = level(trace, ch, lo)
    prev, total = lo, 0
    for t, new in clipped(trace, ch, lo, hi):
        total += (t-prev)*v
        prev, v = t, new
    return total + (hi-prev)*v


def analyse(raw, ch=6, mode='periodic', trim_ns=5_000_000,
            window=0, expected_hz=None, expected_duty=None,
            expected_envelope=None, threshold_ns=1_000_000):
    need(0 <= ch <= 6 and trim_ns >= 0 and threshold_ns > 0,
         'invalid channel/trim/threshold')
    need(mode in ('periodic', 'static', 'ocm'), 'unknown mode')
    for value in (expected_hz, expected_envelope):
        need(value is None or 0 < value < float('inf'), 'invalid nominal frequency')
    need(expected_duty is None or 0 <= expected_duty <= 100, 'invalid nominal duty')
    need(mode != 'static' or all(v is None for v in
         (expected_hz, expected_duty, expected_envelope)),
         'static mode does not accept frequency/duty criteria')
    need(mode == 'ocm' or expected_envelope is None,
         'envelope criterion only for OCM')
    tr = parse(raw)
    need(0 <= window < len(tr['windows']), 'invalid window index')
    need(mode == 'static' or len(tr['windows']) == 1,
         'periodic/OCM analysis requires exactly one complete MARK')
    a,b = tr['windows'][window]
    lo,hi = a+trim_ns,b-trim_ns
    need(lo < hi, 'window too short after trim')
    es = clipped(tr,ch,lo,hi)
    # Strictly interior edges. At boundary, level(t) is the post-edge state.
    out = dict(sha256=hashlib.sha256(raw).hexdigest(), bytes=len(raw),
               provenance='INPUT_BYTES_ONLY', mode=mode, rows=tr['rows'],
               channel=ch, windows=len(tr['windows']), window_index=window,
               marker_ns=[a,b], analysis_ns=[lo,hi], trim_ns=trim_ns,
               signal_edges=len(es), other_channel_edges={str(i):len(clipped(tr,i,lo,hi))
                   for i in range(7) if i!=ch},
               window_duty_percent=100*high_ns(tr,ch,lo,hi)/(hi-lo))
    if mode == 'static':
        need(not es, 'static window contains transitions')
        out.update(level=level(tr,ch,lo), status='MEASURED_STATIC')
        return out
    if mode == 'periodic':
        r = [t for t,v in es if v == 1]
        need(len(r) >= 3, 'fewer than two complete periods')
        f = [t for t,v in es if v == 0 and r[0] < t < r[-1]]
        d = [y-x for x,y in zip(r,r[1:])]
        need(len(f)==len(d) and all(x<y<z for x,y,z in zip(r,f,r[1:])),
             'falling-edge pairing invalid')
        elapsed = r[-1]-r[0]
        out.update(status='MEASURED', periods=len(d), frequency_hz=len(d)*NS/elapsed,
                   mean_period_ns=elapsed/len(d), median_period_ns=median(d),
                   min_period_ns=min(d),max_period_ns=max(d),
                   duty_percent=100*sum(y-x for x,y in zip(r,f))/elapsed)
    else:
        # Only for R7-like modulation with clearly separated short and long dwell.
        intervals = [(a,b-a,v) for (a,v),(b,_) in zip(es,es[1:])]
        need(all(d != threshold_ns for _,d,_ in intervals), 'ambiguous threshold interval')
        long = [(t,d,v) for t,d,v in intervals if d > threshold_ns]
        short = [(t,d,v) for t,d,v in intervals if d < threshold_ns]
        need(len(long)>=3 and len(short)>=2 and len({v for _,_,v in long})==1,
             'not a separated R7-like waveform')
        periods=[b[0]-a[0] for a,b in zip(long,long[1:])]
        out.update(status='MEASURED', frequency_hz=len(short)*NS/(2*sum(d for _,d,_ in short)),
                   envelope_hz=len(periods)*NS/sum(periods),
                   envelope_periods=len(periods),long_intervals=len(long),
                   short_intervals=len(short), long_level=long[0][2],
                   short_range_ns=[min(d for _,d,_ in short),max(d for _,d,_ in short)],
                   long_range_ns=[min(d for _,d,_ in long),max(d for _,d,_ in long)],
                   threshold_ns=threshold_ns,duty_percent=out['window_duty_percent'])
    checks={}
    if expected_hz is not None:
        out['relative_frequency_error']=out['frequency_hz']/expected_hz-1
        checks['frequency_1_percent']=abs(out['relative_frequency_error'])<=.01
    if expected_duty is not None:
        checks['duty_2_percentage_points']=abs(out['duty_percent']-expected_duty)<=2
    if expected_envelope is not None:
        need(mode=='ocm','envelope criterion only for OCM')
        checks['envelope_1_percent']=abs(out['envelope_hz']/expected_envelope-1)<=.01
    if checks:
        out.update(criteria=checks,criterion_status='PASS' if all(checks.values()) else 'FAIL')
    return out


def fixture(kind='periodic'):
    """Synthetic event CSV, not captured hardware. ns time grid."""
    ev={0:{},10_000_000:{7:1},50_000_000:{7:0},60_000_000:{}}
    def put(t,ch,v): ev.setdefault(t,{})[ch]=v
    if kind=='periodic':
        for t in range(11_000_000,50_000_000,1_000_000):
            put(t,6,1);put(t+500_000,6,0)
    elif kind=='static':put(5_000_000,6,1)
    elif kind=='ocm':
        for k in range(4):
            for t in range(11_000_000+k*10_000_000,16_000_000+k*10_000_000,100_000):
                put(t,6,1);put(t+50_000,6,0)
    output=io.StringIO(newline='');w=csv.writer(output);w.writerow(HEADER)
    v=[0]*8
    for t,changes in sorted(ev.items()):
        for ch,new in changes.items():v[ch]=new
        w.writerow([f'{t//NS}.{t%NS:09d}',*v])
    return output.getvalue().encode('utf-8')


def self_test():
    p=fixture(); s=fixture('static'); o=fixture('ocm')
    a=analyse(p,trim_ns=0,expected_hz=1000,expected_duty=50)
    need(a['periods']==38 and a['frequency_hz']==1000 and
         a['duty_percent']==50 and a['criterion_status']=='PASS', 'periodic fixture')
    need(analyse(s,mode='static',trim_ns=0)['level']==1, 'static fixture')
    a=analyse(o,mode='ocm',trim_ns=0,expected_hz=10000,expected_envelope=100,expected_duty=25)
    need(a['envelope_hz']==100 and a['frequency_hz']==10000 and
         a['long_level']==0 and a['criterion_status']=='PASS', 'OCM fixture')
    need(analyse(p,trim_ns=0,expected_hz=2000)['criterion_status']=='FAIL',
         'wrong nominal must fail criterion')
    rejects=[
        (p.replace(b'Channel 7',b'Other'),{}),
        (p.replace(b'0.011000000',b'0.010000000',1),{}),
        (p.replace(b'0.011000000',b'NaN',1),{}),
        (p.replace(b'0.011000000',b'0.0110000001',1),{}),
        (p.replace(b',1,1\r\n',b',2,1\r\n',1),{}),
        (p.split(b'0.050000000')[0],{}),
        (p,{'trim_ns':20_000_000}),
        (s,{'trim_ns':0}),
        (p,{'mode':'static','trim_ns':0}),
        (p,{'mode':'ocm','trim_ns':0}),
        (p,{'ch':7}),
        (p,{'window':2}),
    ]
    for i,(raw,kw) in enumerate(rejects,1):
        try:analyse(raw,**kw)
        except ValueError:pass
        else:raise AssertionError(f'negative case {i} accepted')
    print('SELF_TEST PASS: 4 positive/criterion checks + 12 expected rejections')


def main():
    p=argparse.ArgumentParser(description=__doc__)
    g=p.add_mutually_exclusive_group()
    g.add_argument('--self-test',action='store_true')
    g.add_argument('--csv',type=Path)
    g.add_argument('--fixture',choices=['periodic','static','ocm'])
    p.add_argument('--channel',type=int,default=6)
    p.add_argument('--mode',choices=['periodic','static','ocm'],default='periodic')
    p.add_argument('--trim-ns',type=int,default=5_000_000)
    p.add_argument('--window',type=int,default=0)
    p.add_argument('--expected-hz',type=float)
    p.add_argument('--expected-duty',type=float)
    p.add_argument('--expected-envelope',type=float)
    p.add_argument('--threshold-ns',type=int,default=1_000_000)
    p.add_argument('--output',type=Path,help='new output path only; never overwrite')
    a=p.parse_args()
    if not a.csv and not a.fixture:
        self_test();return 0
    try:
        if a.fixture:
            need(a.output is not None,'--fixture requires --output')
            with a.output.open('xb') as f:f.write(fixture(a.fixture))
            print('SYNTHETIC FIXTURE:',a.output);return 0
        raw=a.csv.read_bytes()
        result=analyse(raw,a.channel,a.mode,a.trim_ns,a.window,a.expected_hz,
                       a.expected_duty,a.expected_envelope,a.threshold_ns)
        result['input_file']=a.csv.name
        payload=json.dumps(result,indent=2,allow_nan=False)
        if a.output:
            with a.output.open('x',encoding='utf-8') as f:f.write(payload+'\n')
        print(payload)
        return int(result.get('criterion_status')=='FAIL')
    except (ValueError,OSError) as exc:
        print('NOT_VERIFIED:',exc);return 2


if __name__=='__main__':
    raise SystemExit(main())
