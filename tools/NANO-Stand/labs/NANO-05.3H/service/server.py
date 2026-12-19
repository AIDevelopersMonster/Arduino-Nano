"""NANO-05.3H: real UART/Logic 2 only. Synthetic tests are separate."""
import argparse, csv, datetime as dt, hashlib, json, re, secrets, shutil
import statistics, time, uuid, webbrowser, zipfile
from decimal import Decimal
from pathlib import Path
from http.server import HTTPServer, BaseHTTPRequestHandler
ROOT=Path(__file__).resolve().parents[1]
COURSE=ROOT.parents[1]
RESULTS=COURSE/"results"/"NANO-05.3H"
HOST="127.0.0.1:8769"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
VERSION="0.4.0-PWM-TOP"
INFO="AVRPWM/3 ATmega328PB 16000000"
RATE=2_000_000; DURATION=.30; GUARD_US=5000; CLOCK_BAND=.01
serial=list_ports=None
PINS={(0,"A"):("D6","PD6",0),(0,"B"):("D5","PD5",1),
      (1,"A"):("D9","PB1",2),(1,"B"):("D10","PB2",3),
      (2,"A"):("D11","PB3",4),(2,"B"):("D3","PD3",5),
      (3,"B"):("D2","PD2",6),(4,"B"):("D2","PD2",6)}
MODES={"F":"Fast PWM","P":"Phase Correct","C":"Phase and Frequency Correct"}
WGM8={"F":{"255":3,"ocr":7},"P":{"255":1,"ocr":5}}
WGM16={"F":{"255":5,"511":6,"1023":7,"icr":14,"ocr":15},
       "P":{"255":1,"511":2,"1023":3,"icr":10,"ocr":11},"C":{"icr":8,"ocr":9}}
CASES={}
def add(case,model,t,m,source,top,ocr,n,ch,title,com=2):
    CASES[case]=dict(case=case,model=model,timer=t,mode=m,source=source,top=top,ocr=ocr,n=n,compare_channel=ch,com=com,title=title)
add("H1","P1",0,"F","255",255,127,64,"A","Опорный сигнал")
add("H2","P2",0,"F","ocr",249,124,64,"B","Timer0 · 1 кГц, 50 %")
add("H2S","P2",0,"F","ocr",249,125,64,"B","Timer0 · OCR +1")
add("H3","P3",2,"F","ocr",249,124,32,"B","Timer2 · 2 кГц")
add("H3N","P3",2,"F","ocr",249,124,64,"B","Timer2 · N = 64")
add("H4","P4",1,"F","1023",1023,511,8,"A","Timer1 · фикс. 10 бит")
add("H4N9","P4",1,"F","511",511,255,8,"A","Timer1 · фикс. 9 бит")
add("H4N8","P4",1,"F","255",255,127,8,"A","Timer1 · фикс. 8 бит")
add("H5","P5",1,"F","icr",1999,999,8,"A","Timer1 · 1 кГц, 2 000 кодов")
add("H5B","P5",1,"F","icr",1999,999,8,"B","Timer1 · тот же период, канал B")
add("H6","P6",1,"F","icr",15999,7999,1,"A","Timer1 · 1 кГц, 16 000 кодов")
add("H6S","P6",1,"F","icr",15999,8000,1,"A","Timer1 · OCR +1 (62,5 нс)")
add("H7","P7",1,"F","ocr",15999,7999,1,"B","OCR1A задаёт TOP")
add("H8","P8",1,"P","icr",8000,4000,1,"A","Phase Correct · 1 кГц")
add("H8C","P8",1,"C","icr",8000,4000,1,"A","Phase & Frequency Correct · 1 кГц")
add("H9","P9",3,"C","icr",400,100,1,"B","Timer3 · D2, 20 кГц")
add("H9B","P9",4,"C","icr",400,100,1,"B","Timer4 · D2, 20 кГц")
add("H10","P10",1,"F","icr",362,181,1,"A","Цель 44,1 кГц · TOP = 362")
add("H10A","P10",1,"F","icr",361,180,1,"A","Соседний TOP = 361")
add("H10S","P10",1,"F","icr",362,180,1,"A","TOP = 362 · меньший OCR")
def need(ok,msg):
    if not ok: raise RuntimeError(msg)
def now(): return dt.datetime.now(dt.timezone.utc).isoformat()
def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def dump(path,obj): Path(path).write_text(json.dumps(obj,ensure_ascii=False,indent=2),encoding="utf-8")
def expected(case):
    import math
    e=CASES[case].copy();t,m,T,o,n,c,s,x=(e[k] for k in ("timer","mode","top","ocr","n","com","source","compare_channel"))
    wide=t not in (0,2);w=(WGM16 if wide else WGM8)[m][s]
    need((t,x) in PINS and (s!="ocr" or x=="B") and 3<=T<=(65535 if wide else 255) and 0<=o<=T and c in (2,3),"Invalid configuration")
    if s.isdigit():need(T==int(s),"Fixed TOP mismatch")
    divs=[1,8,32,64,128,256,1024] if t==2 else [1,8,64,256,1024]
    cs=divs.index(n)+1;P=T+1 if m=="F" else 2*T;H=o+1 if m=="F" else 2*o
    if c==3:H=P-H
    pin,portpin,ch=PINS[t,x];tick=n/16;port=portpin[1];mask=1<<int(portpin[2]);step=tick*(1 if m=="F" else 2)
    a=(c<<(6 if x=="A" else 4))|(w&3);b=((w&12)<<1)|cs
    addr=[0x44,0x80,0xB0,0x90,0xA0][t]
    reg=[dict(name=f"TCCR{t}A",data_addr=addr,width=8,value=a),dict(name=f"TCCR{t}B",data_addr=addr+1,width=8,value=b)]
    if not s.isdigit():reg.append(dict(name=f"ICR{t}" if s=="icr" else f"OCR{t}A",data_addr=addr+(6 if s=="icr" else 8 if wide else 3),width=16 if wide else 8,value=T))
    reg.append(dict(name=f"OCR{t}{x}",data_addr=addr+(8 if wide else 3)+((2 if wide else 1) if x=="B" else 0),width=16 if wide else 8,value=o))
    e.update(mode_name=MODES[m],pin=pin,portpin=portpin,oc=f"OC{t}{x}",channel=ch,output_channel=0 if x=="A" else 1,wgm=w,cs=cs,
             tccra=a,tccrb=b,ddrd_mask=mask if port=="D" else 0,ddrb_mask=mask if port=="B" else 0,port_latch=int(t>=3),
             period_ticks=P,high_ticks=H,tick_us=tick,period_us=P*tick,high_us=H*tick,low_us=(P-H)*tick,
             duty=H/P,frequency_hz=1e6/(P*tick),constant=1 if H==P else 0 if H==0 else None,
             codes=T+1,bits=math.log2(T+1),step_us=step,step_pp=100/(T+1 if m=="F" else T),
             source_name=f"OCR{t}A" if s=="ocr" else f"ICR{t}" if s=="icr" else f"Фикс. {T}",registers=reg,
             phase_origin="rising edge" if H not in (0,P) else "capture start")
    return e
def check_snap(reply,e=None):
    v=[int(x) for x in reply.split()]
    need(len(v)==14 and all(0<=x<=65535 for x in v),"Invalid SNAP")
    r=dict(zip("timer compare_channel tccra tccrb top ocr_readback ddr port timsk tcnt running_mask output_mask ddrd_mask ddrb_mask".split(),v))
    if e is None:
        need(v==[255,255]+[0]*12,f"STOP not confirmed: {r}")
    else:
        want=[e["timer"],e["output_channel"],e["tccra"],e["tccrb"],e["top"],e["ocr"],1,e["port_latch"],0]
        need(v[:9]==want and r["tcnt"]<=e["top"] and v[10:]==[1<<e["timer"],1<<e["timer"],e["ddrd_mask"],e["ddrb_mask"]],f"Readback differs: {r}")
    return r
class Monitor:
    def __init__(self):self.ser=None;self.seq=0;self.log=[];self.info=None
    def close(self):
        if self.ser:
            self.ser.close();self.ser=None
    def connect(self,port,probe=False):
        self.close(); self.log=[]
        need(port in {p.device for p in list_ports.comports()},"COM port not enumerated")
        self.ser=serial.Serial(baudrate=38400,timeout=.1,write_timeout=1)
        self.ser.port=port;self.ser.dtr=False;self.ser.rts=False
        try:
            self.ser.open();time.sleep(2.5);self.ser.reset_input_buffer()
            self.info={"info":self.request("INFO"),"version":self.request("VERSION")}
            if not probe:
                need(self.info=={"info":INFO,"version":VERSION},"Wrong firmware — no mutation")
                self.request("STOP")
                check_snap(self.request("SNAP"))
            return self.info
        except Exception:
            self.close();raise
    def request(self,cmd):
        need(self.ser is not None,"UART disconnected")
        need(isinstance(cmd,str) and re.fullmatch(r"[A-Z0-9 ]{1,80}",cmd),"Invalid command")
        self.seq=self.seq%65535+1;s=str(self.seq)
        self.log.append({"utc":now(),"tx":s+" "+cmd})
        try:
            self.ser.write((s+" "+cmd+"\n").encode("ascii"));self.ser.flush()
            end=time.monotonic()+3;buf=bytearray()
            while time.monotonic()<end:
                b=self.ser.read(1)
                if not b:continue
                if b!=b"\n":
                    buf.extend(b);need(len(buf)<=1024,"Oversized reply");continue
                raw=buf.decode("ascii").strip();self.log.append({"utc":now(),"rx":raw})
                p=raw.split(" ",2)
                need(len(p)>=2 and p[0]==s,"Unmatched sequence")
                if p[1]=="ERR":raise ValueError(raw)
                need(p[1]=="OK","Invalid reply")
                return p[2] if len(p)>2 else ""
            raise TimeoutError("UART timeout")
        except Exception as exc:
            self.close()
            raise RuntimeError(f"No automatic retry. UART closed; hardware state unknown, reset board: {exc}") from exc
MON=Monitor();BUILD=None;CURRENT=None;LAST_SNAP=None
def load_build():
    b=json.loads((ROOT/"firmware/build-info.json").read_text(encoding="utf-8-sig"))
    need(b["schema"]=="NANO-05.3H/build/1" and b["version"]==VERSION,"Wrong build manifest")
    for name,digest in b["artifacts"].items():need(sha(ROOT/"firmware"/name)==digest,"Changed artifact: "+name)
    for name,digest in b["source_files"].items():need(sha(ROOT/name)==digest,"Changed source: "+name)
    need((ROOT/"FLASH_VERIFIED_SHA256.txt").read_text().strip().lower()==b["artifacts"]["monitor.hex"],"Missing matching flash receipt")
    return b
def stop():
    global CURRENT,LAST_SNAP
    MON.request("STOP");r=check_snap(MON.request("SNAP"));CURRENT=None;LAST_SNAP=r;return r
def configure(case):
    global CURRENT,LAST_SNAP
    e=expected(case);stop()
    cmd="APPLY {timer} {wgm} {n} {top} {ocr} {com} {output_channel}".format(**e)
    try:
        r=check_snap(MON.request(cmd),e)
        time.sleep(.025)
        r2=check_snap(MON.request("SNAP"),e)
    except Exception as exc:
        if MON.ser:
            try:stop()
            except Exception as stop_exc:raise RuntimeError(f"Configure failed: {exc}; STOP unconfirmed: {stop_exc}") from exc
        raise
    CURRENT=case;LAST_SNAP=r2
    return {"case":case,"initial_readback":r,"settled_readback":r2}
def parse_csv(path,rate,channels):
    changes={k:[] for k in channels};prev=None;last=-1;rows=0
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        rd=csv.reader(f);header=next(rd)
        need(header[0]=="Time [s]" and len(set(header))==len(header),"Unexpected CSV header")
        cols=[header.index("Channel "+str(k)) for k in channels]
        for r in rd:
            need(len(r)==len(header),"Invalid CSV row size")
            q=Decimal(r[0])*rate
            need(q.is_finite(),"Invalid timestamp");t=int(q.to_integral_value())
            need(abs(q-t)<=Decimal(".15") and t>=last,"Timestamp outside sample grid")
            need(all(v in ("0","1") for v in r[1:]),"Non-digital CSV")
            values=tuple(int(r[j]) for j in cols)
            if prev is None:need(t==0,"Missing initial sample")
            for i,ch in enumerate(channels):
                if prev is None or prev[i]!=values[i]:
                    need(prev is None or t>last,"Contradictory samples")
                    changes[ch].append((t,values[i]))
            prev=values;last=t;rows+=1
    need(rows>0,"Empty CSV");return changes,last,rows
def stats(v):return {"count":len(v),"min":min(v),"max":max(v),"mean":statistics.mean(v)}
def cycles(ch):
    # First CSV sample is an initial level, never an actual edge.
    edges=ch[1:];rises=[t for t,s in edges if s==1];falls=[t for t,s in edges if s==0];j=0;out=[]
    for a,b in zip(rises,rises[1:]):
        while j<len(falls) and falls[j]<=a:j+=1
        fs=[]
        while j<len(falls) and falls[j]<b:fs.append(falls[j]);j+=1
        out.append((a,b,fs))
    return out
def metrics(c,e,rate,duty,min_count):
    us=1e6/rate;P=e["period_us"];tol_p=P*CLOCK_BAND+2*us;tol_h=2*us*(1+duty)
    need(len(c)>=min_count,f"Only {len(c)} complete cycles, need {min_count}")
    need(all(len(fs)==1 for _,_,fs in c),"Missing or extra falling edge")
    per=[(b-a)*us for a,b,fs in c];high=[(fs[0]-a)*us for a,b,fs in c]
    errors=[{"rise_us":a*us,"period_us":p,"high_us":h} for (a,b,fs),p,h in zip(c,per,high) if abs(p-P)>tol_p or abs(h-p*duty)>tol_h]
    need(not errors,f"Steady waveform outside tolerances; first={errors[:3]}")
    return dict(period_us=stats(per),high_us=stats(high),duty_percent=stats([100*h/p for h,p in zip(high,per)]),
                frequency_hz=stats([1e6/p for p in per]),tolerance_period_us=tol_p,tolerance_width_us=tol_h)
def classify_prefix(c,e,rate):
    us=1e6/rate;P=e["period_us"];d=e["duty"];bad=[]
    for a,b,f in c:
        period=(b-a)*us;high=(f[0]-a)*us if len(f)==1 else None
        if high is None or abs(period-P)>P*CLOCK_BAND+2*us or abs(high-period*d)>2*us*(1+d):
            bad.append({"rise_us":a*us,"period_us":period,"high_us":high})
    return {"excluded_complete_cycles":len(c),"out_of_tolerance":bad}
def analysis_grid(e,rate):
    sample_us=1e6/rate
    # Conservative engineering criterion, not a proof of instrument accuracy.
    return dict(sample_step_us=sample_us,step_us=e["step_us"],samples_per_ocr_step=e["step_us"]/sample_us,
                step_grid="MORE_THAN_4_SAMPLES" if e["step_us"]>4*sample_us else "STEP_NOT_RESOLVED",
                note="A steady waveform pass does not prove a one-code change. Compare H2/H2S or H6/H6S after considering quantization, clock scale and instrument uncertainty.")
def view_edges(sig,e,rate,end):
    us=1e6/rate;guard=round(GUARD_US/us)
    if e["constant"] is not None:
        return dict(origin="PHYSICAL_CSV",alignment="capture_start",start_us=0,
                    duration_us=min(2.2*e["period_us"],DURATION*1e6),
                    edges=[[t*us,s] for t,s in sig if t*us<=2.2*e["period_us"]])
    # Rise aligned after a predeclared 5 ms guard. Keep actual sample timestamps unscaled.
    rises=[t for t,s in sig[1:] if s==1 and t>=guard]
    if len(rises)<3:return None
    t0=rises[0];duration=min(2.2*e["period_us"],(end-t0)*us)
    edge=[[round((t-t0)*us,9),s] for t,s in sig if t0<=t<=t0+duration/us][:120]
    return dict(origin="PHYSICAL_CSV",alignment="first_rise_after_guard",start_us=t0*us,duration_us=duration,edges=edge)
def analyze(path,e,rate):
    ch,end,rows=parse_csv(path,rate,[e["channel"]]);us=1e6/rate;guard=round(GUARD_US/us);sig=ch[e["channel"]]
    result=dict(origin="PHYSICAL_CSV",channel=e["channel"],sample_rate=rate,sample_step_us=us,csv_rows=rows,
                last_csv_timestamp_s=end/rate,transitions=len(sig)-1,initial_level=sig[0][1],
                requested_capture_s=DURATION,predefined_start_guard_us=GUARD_US,
                grid=analysis_grid(e,rate),preview=view_edges(sig,e,rate,end),
                note="Raw CSV retained. The fixed prefix is excluded from stationary acceptance; its anomalies do not establish a trigger cause.")
    if e["constant"] is not None:
        need(len(sig)==1 and sig[0][1]==e["constant"],"Constant output mismatch / transitions")
        return dict(result,status="PASS_CONSTANT_TIMED_CAPTURE",level=e["constant"],
                    note="Timed SAL completed. Edge CSV alone does not establish duration when only initial row is present.")
    c=cycles(sig)
    result["prefix"]=classify_prefix([x for x in c if x[0]<guard],e,rate)
    actual=[x for x in c if x[0]>=guard]
    return dict(result,status="PASS_STEADY_SELECTED_WINDOW",measurement=metrics(actual,e,rate,e["duty"],100))
def pair_report(cases):
    by={r["case"]:r for r in cases};out=[]
    for base,plus in (("H2","H2S"),("H6","H6S")):
        if not all(k in by for k in (base,plus)):continue
        a,b=by[base],by[plus];e=expected(base);step=e["step_us"];sample_us=1e6/RATE
        item=dict(base=base,plus=plus,theoretical_width_delta_us=step,sample_step_us=sample_us,
                  status="NOT_EVALUATED")
        if all(r.get("physical_status","").startswith("PASS_STEADY") and not r["errors"] for r in (a,b)):
            def norm(r):
                m=r["measurement"]["measurement"]
                return e["period_us"]*m["high_us"]["mean"]/m["period_us"]["mean"]
            delta=norm(b)-norm(a);item["normalized_width_delta_us"]=delta
            # This is a conservative screening bound, not calibrated metrology.
            margin=4*sample_us
            item["comparison_bound_us"]=margin
            item["status"]=("STEP_NOT_RESOLVED" if step<=margin else
                "STEP_CHANGE_OBSERVED_WITHIN_GRID" if delta>margin and abs(delta-step)<=margin else "STEP_CHANGE_NOT_CONFIRMED")
        out.append(item)
    return out
def one(folder,case,manager,device,automation):
    e=expected(case);d=folder/case;d.mkdir()
    r=dict(case=case,expected=e,mcu_status="NOT_RUN",physical_status="NOT_RUN",errors=[])
    start=len(MON.log);channels=[e["channel"]]
    try:
        r["apply"]=configure(case)
        r["mcu_status"]="PASS"
        cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=channels,digital_sample_rate=RATE)
        cap_cfg=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=DURATION))
        with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=cap_cfg) as cap:
            start_capture=now();cap.wait()
            r["timed_capture"]={"start_wait_utc":start_capture,"complete_utc":now(),"duration_requested_s":DURATION,
                "sample_rate":RATE,"channels":channels,"glitch_filter":"not configured","trigger":"timed capture"}
            cap.save_capture(filepath=str(d/"capture.sal"))
            cap.export_raw_data_csv(directory=str(d),digital_channels=channels)
        r["after_capture"]=check_snap(MON.request("SNAP"),e)
        # Separate preview from acceptance: rejected captures may still be inspected.
        ch,end,rows=parse_csv(d/"digital.csv",RATE,channels)
        r["preview"]=view_edges(ch[e["channel"]],e,RATE,end)
        r["measurement"]=analyze(d/"digital.csv",e,RATE);r["physical_status"]=r["measurement"]["status"]
    except Exception as exc:r["errors"].append(str(exc));r["physical_status"]="FAIL_OR_INCOMPLETE"
    finally:
        if MON.ser:
            try:r["final_stop"]=stop()
            except Exception as exc:r["errors"].append("STOP unconfirmed: "+str(exc))
        else:r["errors"].append("UART disconnected; STOP unconfirmed; reset board")
        r["commands"]=MON.log[start:]
        dump(d/"uart.json",r["commands"])
        r["artifacts"]={p.name:{"sha256":sha(p),"bytes":p.stat().st_size} for p in d.iterdir() if p.is_file()}
        dump(d/"report.json",r)
    return r
def archive_run(cases):
    need(MON.ser is not None,"MCU connection required")
    f=RESULTS/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    f.mkdir(parents=True);b=f/"build";b.mkdir()
    for name in ("build-info.json",*BUILD["artifacts"]):shutil.copy2(ROOT/"firmware"/name,b/name)
    shutil.copy2(ROOT/"FLASH_VERIFIED_SHA256.txt",b)
    source=b/"source";source.mkdir()
    for name in BUILD["source_files"]:
        target=source/name;target.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(ROOT/name,target)
    launcher=COURSE/"Start-Nano.ps1"
    if launcher.is_file():shutil.copy2(launcher,b/"Start-Nano.ps1")
    report=dict(origin="HARDWARE_CANDIDATE",started_utc=now(),requested_cases=cases,selected_port=MON.ser.port,
                identity=MON.info,build=BUILD,requested_sample_rate=RATE,requested_capture_duration_s=DURATION,
                cases=[],errors=[],note="Firmware identity + matching local upload receipt; not a new binary readback.")
    begin=len(MON.log)
    try:
        from saleae import automation
        with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as m:
            devices=[d for d in m.get_devices(include_simulation_devices=False) if not d.is_simulation]
            need(len(devices)==1,"Exactly one physical Logic 2 device required")
            report["device_id"]=devices[0].device_id
            for case in cases:
                r=one(f,case,m,devices[0],automation);report["cases"].append(r)
                # Independent cases: preserve failure, continue only if confirmed safe STOP.
                if not MON.ser or "final_stop" not in r:break
    except Exception as exc:report["errors"].append(str(exc))
    finally:
        if MON.ser:
            try:stop()
            except Exception as exc:report["errors"].append("Final STOP: "+str(exc))
        report["finished_utc"]=now();report["commands"]=MON.log[begin:]
        good=len(report["cases"])==len(cases) and not report["errors"] and all(not r["errors"] and r["mcu_status"]=="PASS" and r["physical_status"].startswith("PASS") for r in report["cases"])
        report["status"]="PASS_SELECTED_SCOPE" if good else "INCOMPLETE_OR_FAIL"
        report["paired_step_checks"]=pair_report(report["cases"])
        report["physical_status_counts"]={k:sum(r["physical_status"]==k for r in report["cases"]) for k in sorted({r["physical_status"] for r in report["cases"]})}
        dump(f/"summary.json",report)
        files=[p for p in sorted(f.rglob("*")) if p.is_file()]
        (f/"SHA256SUMS.txt").write_text("".join(f"{sha(p)}  {p.relative_to(f).as_posix()}\n" for p in files),encoding="utf-8")
        z=f.with_suffix(".zip")
        with zipfile.ZipFile(z,"w",compression=zipfile.ZIP_DEFLATED) as out:
            for p in sorted(f.rglob("*")):
                if p.is_file():out.write(p,p.relative_to(f))
        print(report["status"],"RESULT_ARCHIVE="+str(z),flush=True)
    return {"archive":str(z),"report":report}
class Handler(BaseHTTPRequestHandler):
    def send(self,status,data,mime):
        self.send_response(status);self.send_header("Content-Type",mime);self.send_header("Content-Length",str(len(data)));self.send_header("Cache-Control","no-store");self.send_header("X-Content-Type-Options","nosniff");self.send_header("X-Frame-Options","DENY");self.end_headers();self.wfile.write(data)
    def js(self,obj,status=200): self.send(status,json.dumps(obj,ensure_ascii=False).encode(),"application/json; charset=utf-8")
    def do_GET(self):
        if self.headers.get("Host")!=HOST or self.path!="/":self.js({"error":"Rejected"},403);return
        html=(ROOT/"web/index.html").read_text(encoding="utf-8").replace("__SESSION_TOKEN__",TOKEN)
        self.send(200,html.encode(),"text/html; charset=utf-8")
    def do_POST(self):
        global CURRENT,LAST_SNAP
        if self.headers.get("Host")!=HOST or self.path!="/api" or self.headers.get("Origin")!=ORIGIN or self.headers.get("X-Lab-Token")!=TOKEN or self.headers.get("Content-Type")!="application/json":
            self.js({"error":"Rejected"},403);return
        try:
            n=int(self.headers.get("Content-Length","0"));need(0<n<=4096,"Invalid length")
            d=json.loads(self.rfile.read(n));need(isinstance(d,dict),"Expected object")
            op=d.get("op")
            if op=="status":
                if MON.ser:
                    try:LAST_SNAP=check_snap(MON.request("SNAP"),expected(CURRENT) if CURRENT else None)
                    except Exception:
                        MON.close();CURRENT=None;LAST_SNAP=None
                        raise
                r={"connected":MON.ser is not None,"identity":MON.info if MON.ser else None,"case":CURRENT if MON.ser else None,"readback":LAST_SNAP if MON.ser else None,"port":MON.ser.port if MON.ser else None,"ports":[p.device for p in list_ports.comports()],"cases":[expected(k) for k in CASES],"sample_rate":RATE}
            elif op=="connect":
                if MON.ser:stop()
                CURRENT=None;LAST_SNAP=None
                r=MON.connect(d.get("port"))
                LAST_SNAP=check_snap(MON.request("SNAP"))
            elif op=="stop":r=stop()
            elif op=="apply":
                case=d.get("case");need(case in CASES,"Unknown case");r=configure(case)
            elif op=="run":
                case=d.get("case");need(case in CASES,"Unknown case");r=archive_run([case])
            elif op=="pair":
                case=d.get("case");need(case in ("H2","H6"),"Pair H2 or H6 required");r=archive_run([case,case+"S"])
            else:raise ValueError("Invalid operation")
            self.js({"ok":True,"result":r})
        except Exception as exc:self.js({"ok":False,"error":str(exc)},400)
def main():
    global serial,list_ports,RATE,BUILD,RESULTS,LAST_SNAP
    p=argparse.ArgumentParser()
    p.add_argument("--port");p.add_argument("--open",action="store_true");p.add_argument("--probe",action="store_true")
    p.add_argument("--batch",action="store_true");p.add_argument("--cases",nargs="+",choices=list(CASES),default=list(CASES))
    p.add_argument("--rate",type=int,default=2_000_000);p.add_argument("--results",type=Path)
    p.add_argument("--list",action="store_true")
    a=p.parse_args()
    if a.list:print(json.dumps([expected(k) for k in CASES],ensure_ascii=False,indent=2));return 0
    need(2_000_000<=a.rate<=100_000_000,"Sample rate range");RATE=a.rate
    if a.results:RESULTS=a.results.resolve()
    import serial
    from serial.tools import list_ports
    if a.probe:
        need(a.port,"--port required")
        try:print(json.dumps(MON.connect(a.port,probe=True),ensure_ascii=False))
        finally:MON.close()
        return 0
    BUILD=load_build();srv=None
    try:
        if a.port:
            MON.connect(a.port);LAST_SNAP=check_snap(MON.request("SNAP"))
        if a.batch:
            need(a.port and len(set(a.cases))==len(a.cases),"Port and unique case list required")
            out=archive_run(a.cases)
            return 0 if out["report"]["status"]=="PASS_SELECTED_SCOPE" else 2
        srv=HTTPServer(("127.0.0.1",8769),Handler)
        print(ORIGIN,flush=True)
        if a.open:webbrowser.open(ORIGIN)
        srv.serve_forever()
    except KeyboardInterrupt:return 130
    finally:
        if MON.ser:
            try:stop()
            except Exception as exc:print("STOP unconfirmed:",exc)
        MON.close()
        if srv:srv.server_close()
if __name__=="__main__":raise SystemExit(main())
