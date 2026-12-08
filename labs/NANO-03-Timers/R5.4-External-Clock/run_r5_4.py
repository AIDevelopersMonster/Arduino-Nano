#!/usr/bin/env python3
"""R5.4: Timer1 external clock via D11--1k--D5; no flash."""
import argparse
import bisect
import csv
import datetime as dt
import hashlib
import json
import math
from pathlib import Path
import statistics
import tempfile
import time
import uuid
import zipfile

CASES = ('rising', 'falling', 'periodic')
HOST = '5237c9c01949dff75c4fa81263f01f03e0678f45'
HELPER = '4788cd7ee9b0e6662249b3bbff339ba742227084'


def need(ok, message):
    if not ok:
        raise ValueError(message)


def analyse(path, case, observation):
    times, states = [], []
    edges = {1: [], 4: [], 7: []}
    with Path(path).open(encoding='utf-8-sig', newline='') as f:
        rows = csv.DictReader(f)
        cols = {k.strip().lower(): k for k in (rows.fieldnames or [])}
        names = ['time [s]'] + [f'channel {i}' for i in range(8)]
        need(all(n in cols for n in names), 'CSV columns missing')
        for row in rows:
            t = float(row[cols[names[0]]])
            v = tuple(int(row[cols[n]]) for n in names[1:])
            need(math.isfinite(t) and t >= 0 and (not times or t > times[-1]), 'Invalid CSV time')
            need(all(x in (0, 1) for x in v), 'Invalid digital level')
            if states:
                for ch in edges:
                    if v[ch] != states[-1][ch]:
                        edges[ch].append((t, v[ch]))
            times.append(t); states.append(v)
    need(bool(times) and states[0][7] == 0 and [v for _, v in edges[7]] == [1, 0, 1, 0], 'MARK sequence invalid')
    marks = [t for t, _ in edges[7]]
    a, b, c, d = marks
    need(times[-1] >= d, 'Incomplete capture')
    for t in marks:
        i = bisect.bisect_right(times, t)-1
        need(states[i][1] == states[i][4], 'Input/source disagree at MARK')
    i = bisect.bisect_right(times, a)-1
    need(states[i][1] == states[i][4] == 0, 'Initial signal not LOW')
    result = {'marker_s': marks, 'windows': []}
    selected = 0 if case == 'falling' else 1
    for lo, hi in ((a, b), (c, d)):
        inp = [(t, v) for t, v in edges[1] if lo < t < hi]
        src = [(t, v) for t, v in edges[4] if lo < t < hi]
        need(len(inp) == len(src) and bool(inp), 'Input/source transition count mismatch')
        need(all(v == w and abs(t-u) <= 2e-6 for (t,v),(u,w) in zip(inp,src)), 'Input/source edge mismatch')
        rises = sum(v == 1 for _, v in inp)
        falls = len(inp)-rises
        stats = dict(rising=rises, falling=falls, selected=rises if selected else falls,
                     max_sampled_skew_s=max(abs(t-u) for (t,_),(u,_) in zip(inp,src)))
        if case == 'periodic':
            r = [t for t, v in inp if v == 1]
            need(len(r) >= 3, 'Too few periodic edges')
            periods = [u-t for t,u in zip(r,r[1:])]
            mean = statistics.mean(periods)
            need(abs(1/mean/1000-1) <= .01 and all(abs(x-mean) <= .005*mean for x in periods), 'Source frequency/period mismatch')
            stats['frequency_hz'] = 1/mean
        else:
            expected = [1,0,1,0,1,0,1] if lo == a else [0,1,0,1]
            need([v for _,v in inp] == expected, 'Unexpected stepped waveform')
        result['windows'].append(stats)
    for ch in (1,4):
        need(not any(b <= t <= c or t == a or t >= d for t,_ in edges[ch] if a <= t <= times[-1]), 'Signal moved during stable boundary')
    n, m = [w['selected'] for w in result['windows']]
    if case == 'periodic':
        need(100 <= n <= 5000 and 50 <= m <= 5000, 'Pulse count outside experimental bounds')
    else:
        need((n,m) == ((3,2) if case == 'falling' else (4,2)), 'Wrong selected-edge count')
    expected = (observation['initial'] + n) & 0xffff
    need(observation['enabled_final'] == expected, 'Counter differs from physical selected-edge count')
    need(observation['disabled_final'] == expected, 'Stopped counter changed')
    expected_wrap = int(observation['initial'] + n >= 65536)
    need(observation['flags_enabled'] & 7 == expected_wrap and observation['flags_disabled'] & 7 == expected_wrap, 'Unexpected TIFR1 flags')
    result.update(expected_final=expected, overflow=bool(expected_wrap), selected_edge='falling' if selected==0 else 'rising')
    return result


def self_test():
    def fixture(path, case, bad=False):
        events = {0:{},100000:{7:1},900000:{7:0},1100000:{7:1},1900000:{7:0},2000000:{}}
        level = 0
        for start,count,step in ((200000,7,50000),(1200000,4,50000)) if case!='periodic' else ((200000,800,500),(1200000,400,500)):
            for i in range(count):
                level ^= 1
                events.setdefault(start+i*step,{}).update({1:level,4:level})
        if bad:
            events[200000][1] ^= 1
        bits = [0]*8
        with path.open('w',newline='',encoding='utf-8') as f:
            w=csv.writer(f);w.writerow(['Time [s]']+[f'Channel {i}' for i in range(8)])
            for t,updates in sorted(events.items()):
                for ch,v in updates.items():bits[ch]=v
                w.writerow([f'{t/1e6:.9f}',*bits])
    def obs(case):
        initial = 10000 if case=='periodic' else 65533
        n = {'rising':4,'falling':3,'periodic':400}[case]
        final = (initial+n)&65535
        return dict(initial=initial,enabled_final=final,disabled_final=final,
                    flags_enabled=int(initial+n>=65536),flags_disabled=int(initial+n>=65536))
    def rejects(fn):
        try:fn()
        except ValueError:return
        raise AssertionError('Expected rejection')
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)/'test.csv'
        for c in CASES:
            fixture(p,c);analyse(p,c,obs(c))
        fixture(p,'rising',True);rejects(lambda:analyse(p,'rising',obs('rising')))
        fixture(p,'falling');bad=obs('falling');bad['enabled_final']=1;rejects(lambda:analyse(p,'falling',bad))
        fixture(p,'periodic');bad=obs('periodic');bad['disabled_final']+=1;rejects(lambda:analyse(p,'periodic',bad))
        p.write_text('Time [s],Channel 0\n0,0\n',encoding='utf-8');rejects(lambda:analyse(p,'rising',obs('rising')))
    print('SELF_TEST PASS: 3 positive and 4 negative synthetic CSV tests')


def hardware(output):
    from run_r5_1 import Run, utc
    from saleae import automation
    class R54(Run):
        def __init__(self,folder):
            self.folder=folder;self.token=None
            self.data=dict(lab='NANO-03/R5.4',required_host_revision=HOST,transport_revision=HELPER,
                           started_utc=utc(),status='INCOMPLETE',events=[],checks=[],captures=[])
            self.save()
        def save(self):
            p=self.folder/'R5.4-report.json';tmp=p.with_suffix('.tmp')
            tmp.write_text(json.dumps(self.data,indent=2,ensure_ascii=False),encoding='utf-8');tmp.replace(p)
        def pin(self,level):
            self.check('OC2A PB3',self.read(0x23),level*8,8)
            self.check('T1 PD5',self.read(0x29),level*32,32)
        def setup(self,case):
            self.cmd('STOP');self.cmd('MARK 0')
            self.check('Timer0 COM disconnected',self.read(0x44),0,0xf0)
            self.check('Timer0 clock stopped',self.read(0x45),0,7)
            self.check('PD5 input',self.read(0x2a),0,32)
            self.check('PD5 no pull-up',self.read(0x2b),0,32)
            self.check('Timer1/2 power enabled',self.read(0x64),0,0x48)
            self.wr(0xb1,0);self.wr(0xb0,0x82);self.cmd('F 2 128')
            self.wr(0xb2,0);self.wr(0xb3,249);self.wr(0xb4,124);self.wr(0xb0,0x42)
            self.check('PB3 output',int(self.cmd('M 36 8 8'),0),8)
            time.sleep(.02);self.pin(0)
            self.cmd('F 2 128');time.sleep(.02);self.pin(1)
            self.cmd('F 2 128');time.sleep(.02);self.pin(0)
            # Loopback verified at both levels before enabling external count.
            self.wr(0x80,0);self.wr(0x81,0);self.wr(0x88,1000);self.wr(0x8a,2000)
            initial=10000 if case=='periodic' else 65533
            self.wr(0x84,initial)
            self.check('clear flags',int(self.cmd('C 54 39'),0),0,7)
            self.wr(0x81,6 if case=='falling' else 7)
            self.check('stable enable',self.read(0x84),initial)
            return initial
        def stable_count(self):
            first=self.read(0x84);time.sleep(.025)
            self.check('counter stable with no edges',self.read(0x84),first)
            return first
        def pulses(self,case,initial):
            self.cmd('MARK 1')
            count=initial;level=0;steps=[]
            for i in range(7):
                self.cmd('F 2 128');time.sleep(.02);level^=1;self.pin(level)
                if level==(0 if case=='falling' else 1):count=(count+1)&65535
                actual=self.read(0x84);flags=self.read(0x36)
                self.check(f'enabled step {i+1}',actual,count)
                self.check(f'enabled TOV {i+1}',flags,int(count<initial),7)
                steps.append(dict(window=1,step=i+1,level=level,tcnt=actual,tifr=flags))
            final=self.stable_count();f1=self.read(0x36);self.cmd('MARK 0')
            self.wr(0x81,0);self.check('stable stop',self.read(0x84),final)
            self.cmd('MARK 1')
            for i in range(4):
                self.cmd('F 2 128');time.sleep(.02);level^=1;self.pin(level)
                actual=self.read(0x84);flags=self.read(0x36)
                self.check(f'disabled step {i+1}',actual,final)
                self.check(f'disabled TOV {i+1}',flags,f1&7,7)
                steps.append(dict(window=2,step=i+1,level=level,tcnt=actual,tifr=flags))
            stopped=self.stable_count();f2=self.read(0x36);self.cmd('MARK 0')
            return dict(initial=initial,enabled_final=final,disabled_final=stopped,flags_enabled=f1,flags_disabled=f2,steps=steps)
        def periodic(self,initial):
            self.cmd('MARK 1');self.wr(0xb1,3);time.sleep(.45);self.wr(0xb1,0);time.sleep(.03)
            final=self.stable_count();f1=self.read(0x36);self.cmd('MARK 0')
            self.wr(0x81,0);self.check('stable stop',self.read(0x84),final)
            self.cmd('MARK 1');self.wr(0xb1,3);time.sleep(.25);self.wr(0xb1,0);time.sleep(.03)
            stopped=self.stable_count();f2=self.read(0x36);self.cmd('MARK 0')
            return dict(initial=initial,enabled_final=final,disabled_final=stopped,flags_enabled=f1,flags_disabled=f2)
        def run_case(self,manager,device,case):
            print('\n--- '+case+' ---',flush=True)
            initial=self.setup(case);dest=self.folder/case;dest.mkdir()
            rec=dict(case=case,status='INCOMPLETE');self.data['captures'].append(rec);self.save()
            cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=2000000)
            timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=8.0))
            with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                error=None
                try:
                    time.sleep(.2)
                    rec['observation']=self.periodic(initial) if case=='periodic' else self.pulses(case,initial)
                    self.save()
                except Exception as e:
                    error=e;rec['command_error']=str(e);self.save()
                cap.wait();cap.save_capture(filepath=str(dest/'capture.sal'))
                cap.export_raw_data_csv(directory=str(dest),digital_channels=list(range(8)))
            rec['artifacts']={p.name:dict(bytes=p.stat().st_size,sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in (dest/'capture.sal',dest/'digital.csv')};self.save()
            if error:raise error
            self.check('receiver disabled',self.read(0x81),0,7)
            self.check('source disabled',self.read(0xb1),0,7)
            self.cmd('STOP')
            rec['analysis']=analyse(dest/'digital.csv',case,rec['observation']);rec['status']='PASS';self.save()
            print(case,json.dumps(rec['analysis'],ensure_ascii=False),flush=True)
    folder=output/(dt.datetime.now(dt.timezone.utc).strftime('%Y%m%dT%H%M%SZ')+'-'+uuid.uuid4().hex[:8]);folder.mkdir(parents=True)
    run=R54(folder)
    try:
        run.preflight()
        with automation.Manager.connect(address='127.0.0.1',port=10430,connect_timeout_seconds=5) as manager:
            devices=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
            need(len(devices)==1,'Exactly one physical Logic device required')
            for c in CASES:run.run_case(manager,devices[0],c)
        run.cmd('STOP');run.data['status']='PASS_R5_4_SELECTED_TESTS'
    except Exception as e:
        run.data['status']='INCOMPLETE_OR_FAIL';run.data['error']=str(e)
        print('STOPPED:',e,'\nNo automatic retry. Inspect/reset if MCU state is unknown.',flush=True)
    finally:
        run.data['finished_utc']=utc();run.save();archive=folder.with_suffix('.zip')
        with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob('*')):
                if p.is_file():z.write(p,p.relative_to(folder))
        print(run.data['status'],'\nRESULT_ARCHIVE:',archive,flush=True)
    return int(run.data['status']!='PASS_R5_4_SELECTED_TESTS')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    g=parser.add_mutually_exclusive_group(required=True)
    g.add_argument('--self-test',action='store_true');g.add_argument('--run',action='store_true')
    parser.add_argument('--output',type=Path,default=Path.home()/'Desktop'/'NANO'/'AVR-Peripheral-Lab'/'R5.4-runs')
    args=parser.parse_args()
    if args.self_test:self_test()
    else:raise SystemExit(hardware(args.output))
