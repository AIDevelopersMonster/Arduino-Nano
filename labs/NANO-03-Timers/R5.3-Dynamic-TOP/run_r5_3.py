#!/usr/bin/env python3
"""R5.3: CTC4 live TOP change, physical transition capture, no flash."""
import argparse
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

OLD, NEW, DIV = 19999, 7999, 1024
TICK = DIV / 16_000_000
CASES = ('early', 'miss', 'restart')


def need(ok, message):
    if not ok:
        raise ValueError(message)


def analyse(path, case):
    marks, edges = [], []
    previous, first, last = None, None, None
    with Path(path).open(encoding='utf-8-sig', newline='') as f:
        rows = csv.DictReader(f)
        cols = {k.strip().lower(): k for k in (rows.fieldnames or [])}
        names = ['time [s]'] + [f'channel {i}' for i in range(8)]
        need(all(n in cols for n in names), 'CSV columns missing')
        for row in rows:
            t = float(row[cols[names[0]]])
            v = tuple(int(row[cols[n]]) for n in names[1:])
            need(math.isfinite(t) and t >= 0 and (last is None or t > last), 'Invalid time')
            need(all(x in (0, 1) for x in v), 'Invalid digital level')
            if previous is None:
                first = v
            else:
                if previous[7] != v[7]: marks.append((t, v[7]))
                if previous[2] != v[2]: edges.append((t, v[2]))
            last, previous = t, v
    need(first is not None and first[7] == 0 and [v for _, v in marks] == [1, 0, 1, 0], 'MARK sequence must be 0/1/0/1/0')
    start, lo, hi, end = [t for t, _ in marks]
    need(last >= end and start < lo < hi < end, 'Incomplete marker windows')
    before = [(t, v) for t, v in edges if start < t < lo]
    middle = [(t, v) for t, v in edges if lo <= t <= hi]
    after = [(t, v) for t, v in edges if hi < t < end]
    need(len(before) == 3 and not middle and len(after) >= 4, 'Expected 3 old edges, no bracket edge, >=4 new edges')
    need([v for _, v in before] == [1, 0, 1] and after[0][1] == 0, 'Unexpected OC latch sequence')
    def intervals(es):
        return [b[0]-a[0] for a, b in zip(es, es[1:])]
    old, new = intervals(before), intervals(after)
    old_h, new_h = statistics.mean(old), statistics.mean(new)
    for values, expected, mean in ((old, (OLD+1)*TICK, old_h), (new, (NEW+1)*TICK, new_h)):
        need(abs(mean/expected-1) <= .01, 'Steady-state frequency out of tolerance')
        need(all(abs(x-mean) <= .001*mean for x in values), 'Nonuniform steady intervals')
    need(abs(old_h/new_h/((OLD+1)/(NEW+1))-1) <= .002, 'Old/new interval ratio')
    gap = after[0][0]-before[-1][0]
    tick = new_h/(NEW+1)
    inferred_restart = None
    if case == 'restart':
        inferred_restart = after[0][0]-new_h
        need(lo-3*tick <= inferred_restart <= hi+3*tick, 'Restart not in marked bracket')
        need(gap < old_h+new_h+(hi-lo)+3*tick, 'Unbounded restart gap')
        expected = None
    else:
        expected = new_h if case == 'early' else (65536+NEW+1)*tick
        need(abs(gap-expected) <= max(3*tick, .001*expected), 'Transition gap differs from model')
    return dict(marker_s=[start,lo,hi,end], old_edges=before, new_edges=after,
                old_half_s=old_h, new_half_s=new_h, old_hz=1/(2*old_h), new_hz=1/(2*new_h),
                gap_s=gap, expected_gap_s=expected, gap_in_new_half_periods=gap/new_h,
                inferred_restart_s=inferred_restart, inferred_tick_s=tick)


def self_test():
    def fixture(path, case, bad=False):
        h1, h2 = (OLD+1)*TICK, (NEW+1)*TICK
        times = [1+h1*i for i in (1,2,3)]
        lo = times[-1]+(.2 if case=='early' else .78)
        hi = lo+.08
        t = times[-1]+(h2 if case=='early' else (65536+NEW+1)*TICK if case=='miss' else lo-times[-1]+.05+h2)
        if bad:t+=.05
        times += [t+h2*i for i in range(5)]
        end = times[-1]+.1
        events = [(0, None,0),(0.5,7,1),(lo,7,0),(hi,7,1),(end,7,0),(end+.1,None,0)]
        events += [(t,2,(i+1)%2) for i,t in enumerate(times)]
        bits=[0]*8
        with path.open('w',newline='',encoding='utf-8') as f:
            w=csv.writer(f);w.writerow(['Time [s]']+[f'Channel {i}' for i in range(8)])
            for t,ch,v in sorted(events):
                if ch is not None:bits[ch]=v
                w.writerow([f'{t:.9f}',*bits])
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)/'test.csv'
        for c in CASES:
            fixture(p,c);analyse(p,c)
        for c in ('early','miss'):
            fixture(p,c,True)
            try:analyse(p,c)
            except ValueError:pass
            else:raise AssertionError('Accepted wrong transition')
        p.write_text('Time [s],Channel 0\n0,0\n',encoding='utf-8')
        try:analyse(p,'early')
        except ValueError:pass
        else:raise AssertionError('Accepted incomplete CSV')
    print('SELF_TEST PASS: three synthetic cases, three negative tests')


def hardware(output):
    from run_r5_1 import Run, utc
    from saleae import automation
    class R53(Run):
        def __init__(self, folder):
            self.folder=folder;self.token=None
            self.data=dict(lab='NANO-03/R5.3',required_host_revision='5237c9c01949dff75c4fa81263f01f03e0678f45',
                           transport_revision='4788cd7ee9b0e6662249b3bbff339ba742227084',started_utc=utc(),
                           status='INCOMPLETE',events=[],checks=[],captures=[])
            self.save()
        def save(self):
            p=self.folder/'R5.3-report.json';tmp=p.with_suffix('.tmp')
            tmp.write_text(json.dumps(self.data,indent=2,ensure_ascii=False),encoding='utf-8');tmp.replace(p)
        def setup(self):
            self.cmd('STOP');self.cmd('MARK 0')
            self.check('hold sync group',int(self.cmd('H 1'),0),0x81)
            self.wr(0x81,8);self.wr(0x80,128);self.cmd('F 1 128')
            self.wr(0x84,0);self.wr(0x88,OLD);self.wr(0x8a,1999)
            self.check('clear flags',int(self.cmd('C 54 39'),0),0,7)
            self.wr(0x80,64);self.check('DDRB',int(self.cmd('M 36 2 2'),0),2)
            self.wr(0x81,13);self.check('held TCNT',self.read(0x84),0)
        def transition(self,case):
            self.cmd('MARK 1');t0=time.monotonic();self.cmd('L')
            deadline=t0+3*(OLD+1)*TICK+(.20 if case=='early' else .78)
            time.sleep(max(0,deadline-time.monotonic()))
            self.cmd('MARK 0');t=time.monotonic();pre=self.read(0x84)
            self.check('pre-write counter band',1000<=pre<=5000 if case=='early' else 10000<=pre<=15000,True)
            self.check('no overflow before change',self.read(0x36),0,1)
            if case=='restart':
                self.wr(0x81,8);stopped=self.read(0x84)
                self.check('stopped in old cycle',pre<=stopped<OLD-128,True)
                self.check('stopped counter stable',self.read(0x84),stopped)
                self.wr(0x88,NEW);self.wr(0x84,0)
                self.check('clear flags before restart',int(self.cmd('C 54 39'),0),0,7)
                self.check('hold restart',int(self.cmd('H 1'),0),0x81)
                self.wr(0x81,13);self.check('held restart count',self.read(0x84),0);self.cmd('L')
                post=stopped
            else:
                self.wr(0x88,NEW);post=self.read(0x84)
                self.check('monotonic live bracket',pre<=post and post<(NEW-128 if case=='early' else OLD-128),True)
                self.check('bounded live transaction',time.monotonic()-t<.25,True)
            self.cmd('MARK 1')
            return dict(pre=pre,post_or_stopped=post,host_start_monotonic=t0,bracket_host_elapsed_s=time.monotonic()-t)
        def run_case(self,manager,device,case):
            self.setup();dest=self.folder/case;dest.mkdir()
            rec=dict(case=case,status='INCOMPLETE');self.data['captures'].append(rec);self.save()
            cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=2000000)
            timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=15.0))
            with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                error=None
                try:
                    time.sleep(.2);rec['transition']=self.transition(case);self.save()
                    time.sleep(max(0,rec['transition']['host_start_monotonic']+12-time.monotonic()))
                    self.cmd('MARK 0')
                except Exception as e:
                    error=e;rec['command_error']=str(e);self.save()
                cap.wait();cap.save_capture(filepath=str(dest/'capture.sal'))
                cap.export_raw_data_csv(directory=str(dest),digital_channels=list(range(8)))
            rec['artifacts']={p.name:dict(bytes=p.stat().st_size,sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in (dest/'capture.sal',dest/'digital.csv')};self.save()
            if error:raise error
            self.wr(0x81,8)
            self.check('TOP retained',self.read(0x88),NEW)
            self.check('TCNT bounded after change',self.read(0x84)<=NEW,True)
            flags=self.read(0x36);rec['tifr']=flags
            self.check('OCF A and B; overflow only on miss',flags,7 if case=='miss' else 6,7)
            self.cmd('STOP')
            rec['analysis']=analyse(dest/'digital.csv',case);rec['status']='PASS';self.save()
            print(case, 'gap_s=',rec['analysis']['gap_s'],'TIFR=',hex(flags),flush=True)
    folder=output/(dt.datetime.now(dt.timezone.utc).strftime('%Y%m%dT%H%M%SZ')+'-'+uuid.uuid4().hex[:8]);folder.mkdir(parents=True)
    r=R53(folder)
    try:
        r.preflight()
        with automation.Manager.connect(address='127.0.0.1',port=10430,connect_timeout_seconds=5) as manager:
            devices=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
            need(len(devices)==1,'Exactly one physical Logic device required')
            for c in CASES:r.run_case(manager,devices[0],c)
        r.cmd('STOP');r.data['status']='PASS_R5_3_SELECTED_TESTS'
    except Exception as e:
        r.data['status']='INCOMPLETE_OR_FAIL';r.data['error']=str(e)
        print('STOPPED:',e,'\nNo automatic retry. Inspect/reset if MCU state is unknown.',flush=True)
    finally:
        r.data['finished_utc']=utc();r.save();archive=folder.with_suffix('.zip')
        with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob('*')):
                if p.is_file():z.write(p,p.relative_to(folder))
        print(r.data['status'],'\nRESULT_ARCHIVE:',archive,flush=True)
    return int(r.data['status']!='PASS_R5_3_SELECTED_TESTS')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);g=parser.add_mutually_exclusive_group(required=True)
    g.add_argument('--self-test',action='store_true');g.add_argument('--run',action='store_true')
    parser.add_argument('--output',type=Path,default=Path.home()/'Desktop'/'NANO'/'AVR-Peripheral-Lab'/'R5.3-runs')
    a=parser.parse_args()
    if a.self_test:self_test()
    else:raise SystemExit(hardware(a.output))
