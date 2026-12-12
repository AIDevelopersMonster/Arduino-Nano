#!/usr/bin/env python3
"""KONTAKTS H6-R2 v0.1.0. No Flash writes. Run from accepted H6 installation.
Qualification and repetitions are fixed in advance; no hypothesis-based selection.
Python 3.9+, original H6 sources and pinned host dependencies required.
"""
import argparse, csv, datetime as dt, hashlib, importlib.util, json, pathlib
import shutil, subprocess, sys, time, traceback, zipfile
from decimal import Decimal
from fractions import Fraction

P = pathlib.Path
HEX = 'c13562a01537fc7489a6d342af05df62773038f336095b0efa5728a8f7d49efe'
MANIFEST = '1d177f1fe4b0a225a0e5fae61f4b5a738d5b2cb6797478ff2ffbcc635f52897a'
RATES = [2000000,4000000,8000000,12000000,16000000,24000000]
CHANNELS = list(range(8))  # Original Logic: AlwaysEnabled
DURATION = 1.0
FIELDS = 'mode period irq_count tail flags1 flags3 mask counter ocrA ocrB pins tccr1a tccr1b tccr3b loops'.split()

def need(ok,msg):
    if not ok: raise ValueError(msg)

def sha(p): return hashlib.sha256(P(p).read_bytes()).hexdigest()
def read(p): return json.loads(P(p).read_text(encoding='utf-8-sig'))
def save(p,x):
    p=P(p); tmp=p.with_suffix(p.suffix+'.tmp'); tmp.write_text(json.dumps(x,indent=2),encoding='utf-8'); tmp.replace(p)

def verified(root):
    p=root/'SOURCE-SHA256.json'; need(sha(p)==MANIFEST,'Wrong H6 manifest')
    for name,d in read(p).items(): need(sha(root/name)==d,'Source mismatch '+name)
    need(sha(root/'firmware/monitor.hex')==HEX,'Wrong reviewed HEX')
    need((root/'FLASH_VERIFIED_SHA256.txt').read_text(encoding='ascii').strip().lower()==HEX,'Flash receipt mismatch')
    spec=importlib.util.spec_from_file_location('accepted_h6',root/'service/h6.py'); h=importlib.util.module_from_spec(spec); spec.loader.exec_module(h)
    b=h.load_build(); f=read(root/'firmware/h6-build.json')
    need(f['hex_sha256']==HEX and f['status']=='FOREGROUND_MACHINE_CODE_PASS' and b['artifacts']['monitor.hex']==HEX,'Build receipt mismatch')
    return h,b

def uart_record(commands,mode):
    records=[]
    for a,b in zip(commands,commands[1:]):
        x=a.get('tx','').split(); y=b.get('rx','').split()
        if len(x)==3 and x[1:]==['PROBE',str(mode)] and y[:2]==[x[0],'OK']:
            vals=list(map(int,y[2:]));need(len(vals)==15,'UART fields');records.append(vals)
    need(len(records)==1,'Expected one PROBE reply');return records[0]

def metrics(r):
    n=r['irq_count']; m=r['loops']; w=65536+r['tail']; l=(21 if r['mode']&1 else 13)*m-1
    return dict(W=w,L=l,N=n,main_instructions=11*m-1,R167=w-l-8-167*n,R166=w-l-8-166*n,
                Ceff=float(Fraction(w-l-8,n)) if n else None,control_ok=abs(w-l-8)<=4 if not n else None,
                main_bound=11*m-1>=max(n-1,0))

def native(path,rate,device_id=None):
    with zipfile.ZipFile(path) as z:
        need(z.testzip() is None,'SAL CRC')
        d=json.loads(z.read('meta.json'))['data']; s=d['legacySettings']; dev=d['legacyDevice']
        need(dev['isSimulation'] is False,'Simulation prohibited')
        if device_id is not None: need(int(str(device_id),16)==int(dev['deviceId']),'API hexadecimal / SAL decimal device ID mismatch')
        need(s['sampleRate']['digital']==rate and not s['glitchFilter']['enabled'],'Native rate or glitch filter')
        need({x['index'] for x in s['enabledChannels'] if x['type']=='Digital'}==set(CHANNELS) and all(x['type']=='Digital' for x in s['enabledChannels']),'Native channels')
        return {'device_id':str(dev['deviceId']),'device_type':dev.get('deviceType'),'rate':rate,'channels':CHANNELS,'is_simulation':False,'glitch_filter':False}

def waveform(path,rate,r):
    last=-1; prev=None; edges=[]; rises=[]; falls=[]; pre=None
    with P(path).open(encoding='utf-8-sig',newline='') as f:
        rows=csv.reader(f);need(next(rows)==['Time [s]']+['Channel '+str(i) for i in CHANNELS],'CSV header')
        for row in rows:
            need(len(row)==9,'CSV width'); x=Decimal(row[0])*rate; need(x.is_finite(),'Time value');t=int(x.to_integral_value());need(abs(x-t)<=Decimal('.15') and t>=last,'Time grid/order')
            v=list(map(int,row[1:]));need(all(a in (0,1) for a in v),'Digital level'); st=(v[2],v[3])
            if prev is None:need(t==0 and st[1]==0,'Initial level');initial=st[0]
            elif st!=prev:
                need(t>last,'Contradictory samples')
                if st[0]!=prev[0]:edges.append((t,st[0]))
                if st[1]>prev[1]:rises.append(t)
                if st[1]<prev[1]:falls.append(t)
            prev=st;last=t
    need(prev==(int(bool(r['pins']&2)),0),'Final level')
    if initial:
        need(len(edges)>2 and edges[0][1]==0 and edges[1][1]==1 and edges[1][0]-edges[0][0]>=rate*.001 and (not rises or rises[0]>=edges[1][0]),'Ambiguous preamble');pre=edges.pop(0)[0]
    e=[t for t,v in edges];E=len(e);n=r['irq_count'];w=65536+r['tail'];p=int(bool(r['flags1']&2))
    need(E>=2 and edges[0][1]==1 and len(rises)==len(falls)==n,'Counts')
    need(all(a<b and (i==0 or falls[i-1]<a) for i,(a,b) in enumerate(zip(rises,falls))),'Pulse order')
    need(not rises or rises[0]>=e[0],'Early ISR');need(abs(E-w//64)<=2,'Reference count vs window')
    es=e[-1]-e[0];ratio=bounds=None
    if n>1:
        rs=rises[-1]-rises[0];k=Fraction(64*(E-1),n-1);ratio=float(k*Fraction(rs,es));bounds=[float(k*Fraction(rs-1,es+1)),float(k*Fraction(rs+1,es-1))]
    width=[(b-a)*1e6/rate for a,b in zip(rises,falls)]
    gaps=[(b-a)*1e6/rate for a,b in zip(e,e[1:])]
    return dict(E=E,pulses=n,pending=p,merged=E-n-p if r['mode']>=2 else None,
                timer_delta=w-(64*E+r['counter']),rise_spacing_cycles=ratio,quantization_bounds=bounds,
                marker_mean_us=sum(width)/n if n else None,marker_minmax_us=[min(width),max(width)] if n else None,
                reference_minmax_us=[min(gaps),max(gaps)],reference_mean_us=es*1e6/rate/(E-1),excluded_preamble_tick=pre,
                capture_span_seconds=last/rate,edge_ticks=e,rise_ticks=rises,fall_ticks=falls)

def worker(root,port,rate,mode,dst):
    dst=P(dst); rpt={'rate':rate,'mode':mode,'status':'STARTED','stage':'verify','commands':[]};save(dst/'trial.json',rpt)
    h=None;mon=None;err=None;stage='verify';stop_ok=False;capture_closed=False
    try:
        h,b=verified(root);import serial;from serial.tools import list_ports;from saleae import automation
        h.serial=serial;h.list_ports=list_ports;mon=h.Monitor();stage='serial_connect';mon.connect(port);stage='stop';mon.request('STOP');time.sleep(.15)
        stage='logic_connect'
        with automation.Manager.connect(address='127.0.0.1',port=10430,connect_timeout_seconds=5) as mgr:
            dev=[d for d in mgr.get_devices(include_simulation_devices=False) if not d.is_simulation];need(len(dev)==1,'Exactly one physical Logic device required')
            rpt['device_id']=str(dev[0].device_id);cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=CHANNELS,digital_sample_rate=rate)
            timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=DURATION))
            stage='capture_start'
            with mgr.start_capture(device_id=dev[0].device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                time.sleep(.25);stage='probe';v=list(map(int,mon.request('PROBE '+str(mode)).split()));need(v==uart_record(mon.log,mode),'UART mismatch')
                r=h.decode(v,mode);rpt['record']=r;rpt['metrics']=metrics(r);rpt['commands']=mon.log;save(dst/'trial.json',rpt);need(r['record_status']=='PASS','MCU record invalid')
                stage='capture_wait';cap.wait();stage='sal_save';cap.save_capture(filepath=str(dst/'capture.sal'));stage='csv_export';cap.export_raw_data_csv(directory=str(dst),digital_channels=CHANNELS);stage='capture_close'
            stage='manager_close'
        capture_closed=True;stage='native';rpt['native']=native(dst/'capture.sal',rate,rpt['device_id']);stage='waveform';rpt['wave']=waveform(dst/'digital.csv',rate,rpt['record'])
        need(.9<=rpt['wave']['capture_span_seconds']<=1.4,'Timed capture span outside declared guard band')
        # Eligibility is transport/provenance/count integrity, not the value of R or Ceff.
        rpt['status']='ACQUIRED'
    except Exception as e:
        err=str(e);rpt['error']=err;rpt['traceback']=traceback.format_exc();rpt['status']='STOP_REQUIRED'
    finally:
        if mon is not None:
            if mon.ser:
                try:mon.request('STOP');stop_ok=True
                except Exception as e:rpt['stop_error']=str(e)
            rpt['commands']=mon.log;mon.close()
        rpt['stage']=stage;rpt['stop_ack']=stop_ok
        if err is not None and stop_ok:
            # Known ReadTimeout: a different predeclared trial may start after clean serial STOP.
            if stage in ('capture_start','capture_wait') and 'ReadTimeout' in err and (stage=='capture_start' or rpt.get('record',{}).get('record_status')=='PASS'):rpt['status']='ACQUISITION_FAILED'
            elif capture_closed and stage in ('native','waveform'):rpt['status']='DATA_REJECTED'
        if not stop_ok:rpt['status']='STOP_REQUIRED'
        rpt['artifacts']={p.name:{'bytes':p.stat().st_size,'sha256':sha(p)} for p in dst.iterdir() if p.name!='trial.json' and p.is_file() and p.suffix!='.tmp'}
        save(dst/'trial.json',rpt)
    return 0 if rpt['status']=='ACQUIRED' else 2 if rpt['status'] in ('ACQUISITION_FAILED','DATA_REJECTED') else 3

def repeat_plan(high):
    if high==RATES[0]:return [(high,[0,1,2,3]),(high,[1,0,3,2]),(high,[0,1,2,3])]
    return [(RATES[0],[0,1,2,3]),(high,[1,0,3,2]),(high,[0,1,2,3]),(RATES[0],[1,0,3,2]),(RATES[0],[0,1,2,3]),(high,[1,0,3,2])]

def run(root,port):
    h,b=verified(root);stamp=dt.datetime.now(dt.timezone.utc).strftime('%Y%m%dT%H%M%S%fZ');dst=root/'r2-results'/stamp;dst.mkdir(parents=True)
    me=P(__file__).resolve();shutil.copy2(me,dst/'run_r2.py');(dst/'build').mkdir()
    for n in ('build-info.json','h6-build.json',*b['artifacts']):shutil.copy2(root/'firmware'/n,dst/'build'/n)
    out={'protocol':'H6-R2-v0.1.0','script_sha256':sha(me),'hex_sha256':HEX,'source_manifest_sha256':MANIFEST,'duration_s':DURATION,'channels':CHANNELS,'qualification_plan':[[r,m] for r in RATES for m in (0,2)],'attempts':[],'status':'INCOMPLETE'}
    def trial(stage,rate,mode):
        d=dst/f'{len(out["attempts"])+1:02d}-{stage}-{rate}-{mode}';d.mkdir();entry={'stage':stage,'rate':rate,'mode':mode,'folder':d.name,'status':'STARTED'};out['attempts'].append(entry);save(dst/'summary.json',out)
        cmd=[sys.executable,'-I',str(me),'--root',str(root),'--port',port,'--worker',str(rate),str(mode),str(d)]
        try:p=subprocess.run(cmd,cwd=root,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=45);(d/'console.log').write_bytes(p.stdout);entry['returncode']=p.returncode
        except subprocess.TimeoutExpired as e:
            (d/'console.log').write_bytes(e.output or b'');entry['status']='TIMEOUT';save(dst/'summary.json',out);raise RuntimeError('Worker timeout: stop; inspect/reset before further acquisition')
        r=read(d/'trial.json');need(r['rate']==rate and r['mode']==mode,'Worker mismatch');entry['status']=r['status'];entry['metrics']=r.get('metrics');entry['wave_summary']={k:v for k,v in r.get('wave',{}).items() if not k.endswith('_ticks')};entry['device_id']=r.get('device_id');entry['error']=r.get('error');save(dst/'summary.json',out)
        print(stage,rate,mode,entry['status'],entry.get('metrics'),flush=True)
        need((p.returncode,r['status']) in ((0,'ACQUIRED'),(2,'ACQUISITION_FAILED'),(2,'DATA_REJECTED')),'Uncertain instrument or UART state; stop')
        ids={a['device_id'] for a in out['attempts'] if a.get('device_id')};need(len(ids)<=1,'Device changed; stop')
        return r['status']=='ACQUIRED'
    try:
        good=[]
        for rate in RATES:
            a=trial('qual',rate,0);b=trial('qual',rate,2)
            if a and b:good.append(rate)
        out['qualified_rates']=good;need(RATES[0] in good,'2 MS/s baseline not qualified')
        hi=max(good);out['selected_rate']=hi;out['repeat_plan']=repeat_plan(hi);save(dst/'summary.json',out)
        results=[]
        for i,(rate,modes) in enumerate(out['repeat_plan'],1):
            for mode in modes:results.append(trial('rep'+str(i),rate,mode))
        out['status']='COMPLETE_ALL_PLANNED' if all(results) else 'COMPLETE_WITH_ACQUISITION_FAILURES'
    except (Exception,KeyboardInterrupt) as e:
        out['error']=str(e);out['status']='STOPPED_INCOMPLETE';print(str(e),file=sys.stderr)
    finally:
        save(dst/'summary.json',out);archive=dst.with_suffix('.zip')
        with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(dst.rglob('*')):
                if p.is_file():z.write(p,p.relative_to(dst))
        print('R2_ARCHIVE='+str(archive),flush=True)
    return 0 if out['status']=='COMPLETE_ALL_PLANNED' else 2

def self_test():
    a=dict(mode=2,irq_count=396,loops=41,tail=740);b=dict(mode=3,irq_count=395,loops=39,tail=860);c=dict(mode=0,irq_count=0,loops=5042,tail=17)
    need(metrics(a)['R166']==metrics(b)['R166']==0 and metrics(a)['R167']==-396 and metrics(b)['R167']==-395 and metrics(c)['control_ok'],'Accounting test')
    need(len(repeat_plan(24000000))==6 and len(repeat_plan(2000000))==3,'Plan test')
    need(uart_record([{'tx':'4 PROBE 2'},{'rx':'4 OK '+' '.join(['0']*15)}],2)==[0]*15,'UART test')
    print('H6-R2 SELFTEST PASS (synthetic only)')

def main():
    p=argparse.ArgumentParser();p.add_argument('--root',type=P,default=P.cwd());p.add_argument('--port',default='COM4');p.add_argument('--self-test',action='store_true');p.add_argument('--worker',nargs=3,help=argparse.SUPPRESS);a=p.parse_args();root=a.root.resolve()
    if a.self_test:self_test();return 0
    if a.worker:return worker(root,a.port,int(a.worker[0]),int(a.worker[1]),a.worker[2])
    self_test();return run(root,a.port)
if __name__=='__main__':raise SystemExit(main())
