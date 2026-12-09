#!/usr/bin/env python3
"""R6: walking-low wiring, serial start, TSM release and group independence."""
import argparse
import datetime as dt
import hashlib
import json
from pathlib import Path
import time
import uuid
import zipfile

from r6_analysis import analyse, need, self_test, TOP

A = (0x44,0x80,0xB0,0x90,0xA0)
CNT = (0x46,0x84,0xB2,0x94,0xA4)
OCR_A = (0x47,0x88,0xB3,0x98,0xA8)
OCR_B = (0x48,0x8A,0xB4,0x9A,0xAA)
PINS = ((0x2A,0x2B,64),(0x2A,0x2B,32),(0x24,0x25,2),(0x24,0x25,4),
        (0x24,0x25,8),(0x2A,0x2B,8),(0x2A,0x2B,4))
CASES = ('wiring','serial','sync-T3','sync-T4','mixed','hold-sync','hold-asy')


def hardware(output):
    from run_r5_1 import Run, OPENER, URL, utc
    from saleae import automation
    import re

    class R6(Run):
        def save(self):
            p=self.folder/'R6-report.json'; tmp=p.with_suffix('.tmp')
            tmp.write_text(json.dumps(self.data,indent=2,ensure_ascii=False),encoding='utf-8')
            tmp.replace(p)

        def mask(self,a,m,v):
            self.check('masked write',int(self.cmd(f'M {a} {m} {v}'),0),v,m)

        def guard(self):
            self.check('ASSR synchronous',self.read(0xB6),0)
            self.check('Timer0/1/2 powered',self.read(0x64),0,0x68)
            self.check('Timer3/4 powered',self.read(0x65),0,0x09)

        def begin(self):
            with OPENER.open(URL+'/',timeout=10) as f: html=f.read().decode('utf-8')
            m=re.search(r'const TOKEN="([A-Za-z0-9_-]+)"',html)
            need(m is not None,'No token');self.token=m.group(1)
            need(self.api(op='status').get('connected'),'Monitor not connected')
            self.check('identity',self.cmd('INFO'),'AVRPL/1 ATmega328PB 16000000')
            self.check('firmware',self.cmd('VERSION'),'0.1.1'); self.guard();self.preflight()

        def prepare_wiring(self):
            self.cmd('STOP'); self.cmd('MARK 0')
            self.wr(0x24,0);self.mask(0x2A,0x7C,0)
            self.wr(0x25,0x0E);self.wr(0x2B,0x7C)
            self.check('all tested PB pulled HIGH',self.read(0x23),0x0E,0x0E)
            self.check('all tested PD pulled HIGH',self.read(0x29),0x7C,0x7C)

        def wiring(self):
            self.cmd('MARK 1')
            for d,p,m in PINS:
                self.mask(p,m,0);self.mask(d,m,m);time.sleep(.035)
                self.check('PB walking LOW',self.read(0x23),0x0E^(m if d==0x24 else 0),0x0E)
                self.check('PD walking LOW',self.read(0x29),0x7C^(m if d==0x2A else 0),0x7C)
                self.mask(d,m,0);self.mask(p,m,m);time.sleep(.025)
            self.cmd('MARK 0')

        def setup(self,case):
            self.cmd('STOP');self.guard();self.cmd('MARK 0')
            self.check('hold all',int(self.cmd('H 3'),0),0x83)
            self.wr(0x25,0x0C);self.wr(0x2B,0x3C) # inactive B inputs and PD2 OCM port latch HIGH
            top=TOP
            wide=case.startswith('hold-'); cs=[5,5,7,5,5] if wide else [3,2,3,4,5] if case=='mixed' else [3,3,4,3,3]
            visible=4 if case=='sync-T4' else 3
            for n in range(5):
                b=A[n]+1; wgm=2 if n in (0,2) else 0
                self.wr(b,0 if n in (0,2) else 8)
                clear=0x80 if n<3 else (0x20 if n==visible else 0)
                toggle=0x40 if n<3 else (0x10 if n==visible else 0)
                self.wr(A[n],wgm|clear)
                if clear:self.cmd(f'F {n} {128 if n<3 else 64}')
                self.wr(A[n],wgm|toggle)
                self.wr(CNT[n],0);self.wr(OCR_A[n],top);self.wr(OCR_B[n],top)
                self.check('clear flags',int(self.cmd(f'C {0x35+n} {7 if n in (0,2) else 39}'),0),0,7)
            self.wr(0x24,0x0A);self.mask(0x2A,0x7C,0x44) # PB1 PB3; PD6 PD2 (+ MARK direction)
            self.check('active outputs PB LOW',self.read(0x23),0,0x0A)
            self.check('active outputs PD LOW',self.read(0x29),0,0x44)
            for n in range(5):
                self.wr(A[n]+1,(0 if n in (0,2) else 8)|(0 if case=='serial' else cs[n]))
            for n in range(5):self.check('held TCNT zero',self.read(CNT[n]),0)
            if case=='serial':self.cmd('L')
            return cs

        def test(self,case,cs):
            self.cmd('MARK 1')
            for n in range(5):self.check('prestart TCNT zero',self.read(CNT[n]),0)
            if case=='serial':
                for n in range(5):self.wr(A[n]+1,(0 if n in (0,2) else 8)|cs[n])
            else:self.cmd('L')
            self.check('released GTCCR',self.read(0x43),0)
            time.sleep(.35)
            for n in range(5):
                self.check('compare events on all five',self.read(0x35+n),6,7)
            self.cmd('MARK 0')
            if case.startswith('hold-'):
                g=1 if case=='hold-sync' else 2
                ids=(0,1,3,4) if g==1 else (2,)
                self.check('selected hold',int(self.cmd(f'H {g}'),0),0x80|g)
                self.cmd('MARK 1')
                old=[self.read(CNT[n]) for n in ids];time.sleep(.20)
                self.check('frozen counters', [self.read(CNT[n]) for n in ids],old)
                for n in ids:self.check('held CS unchanged',self.read(A[n]+1),cs[n],7)
                self.cmd('MARK 0');self.cmd('L')
                self.check('released GTCCR',self.read(0x43),0)
                self.cmd('MARK 1');time.sleep(.35);self.cmd('MARK 0')
                self.cmd('MARK 1');self.cmd(f'P {g}');self.check('reset self-clear',self.read(0x43),0)
                time.sleep(.35);self.cmd('MARK 0')
            for n in range(5):self.wr(A[n]+1,0 if n in (0,2) else 8)
            self.guard()

        def run_case(self,manager,device,case):
            print('\n--- '+case+' ---',flush=True)
            dest=self.folder/case;dest.mkdir()
            rec=dict(case=case,status='INCOMPLETE');self.data['captures'].append(rec);self.save()
            if case=='wiring':self.prepare_wiring();cs=None
            else:cs=self.setup(case)
            cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=2000000)
            timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=8.0))
            with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                err=None
                try:
                    time.sleep(.2)
                    if case=='wiring':self.wiring()
                    else:self.test(case,cs)
                except Exception as exc:
                    err=exc;rec['command_error']=str(exc);self.save()
                cap.wait();cap.save_capture(filepath=str(dest/'capture.sal'))
                cap.export_raw_data_csv(directory=str(dest),digital_channels=list(range(8)))
            rec['artifacts']={p.name:dict(bytes=p.stat().st_size,sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in (dest/'capture.sal',dest/'digital.csv')};self.save()
            if err:raise err
            self.cmd('STOP')
            rec['analysis']=analyse(dest/'digital.csv',case);rec['status']='PASS';self.save()
            print(case,json.dumps(rec['analysis']),flush=True)

    folder=output/(dt.datetime.now(dt.timezone.utc).strftime('%Y%m%dT%H%M%SZ')+'-'+uuid.uuid4().hex[:8]);folder.mkdir(parents=True)
    run=R6(folder);run.data.update(lab='NANO-03/R6',transport_revision='4788cd7ee9b0e6662249b3bbff339ba742227084',script_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),analysis_sha256=hashlib.sha256(Path(__file__).with_name('r6_analysis.py').read_bytes()).hexdigest(),helper_sha256=hashlib.sha256(Path(__file__).with_name('run_r5_1.py').read_bytes()).hexdigest());run.save()
    try:
        run.begin()
        with automation.Manager.connect(address='127.0.0.1',port=10430,connect_timeout_seconds=5) as manager:
            devs=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
            need(len(devs)==1,'Exactly one real Logic device')
            for c in CASES:run.run_case(manager,devs[0],c)
        run.cmd('STOP');run.data['status']='PASS_R6_SELECTED_TESTS'
    except Exception as exc:
        run.data.update(status='INCOMPLETE_OR_FAIL',error=str(exc));print('STOPPED:',exc,'\nNo automatic retry. Inspect/reset if needed.',flush=True)
    finally:
        run.data['finished_utc']=utc();run.save();archive=folder.with_suffix('.zip')
        with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob('*')):
                if p.is_file():z.write(p,p.relative_to(folder))
        print(run.data['status'],'\nRESULT_ARCHIVE:',archive,flush=True)
    return int(run.data['status']!='PASS_R6_SELECTED_TESTS')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);g=p.add_mutually_exclusive_group(required=True);g.add_argument('--run',action='store_true');g.add_argument('--self-test',action='store_true');p.add_argument('--output',type=Path,default=Path.home()/'Desktop'/'NANO'/'AVR-Peripheral-Lab'/'R6-runs');a=p.parse_args()
    self_test()
    if a.run:raise SystemExit(hardware(a.output))
