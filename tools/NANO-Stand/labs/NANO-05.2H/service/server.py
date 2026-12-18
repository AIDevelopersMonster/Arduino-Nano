"""NANO-05.2H: real UART/Logic 2 only. Synthetic tests are separate."""
import argparse, csv, datetime as dt, hashlib, json, re, secrets, shutil
import statistics, time, uuid, webbrowser, zipfile
from decimal import Decimal
from pathlib import Path
from http.server import HTTPServer, BaseHTTPRequestHandler
ROOT=Path(__file__).resolve().parents[1]
COURSE=ROOT.parents[1]
RESULTS=COURSE/"results"/"NANO-05.2H"
HOST="127.0.0.1:8770"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
VERSION="0.3.0-PWM-MODES"
INFO="AVRPWM/2 ATmega328PB 16000000"
RATE=2_000_000; DURATION=.30; GUARD_US=5000; CLOCK_BAND=.01
serial=list_ports=None
PINS={0:("D6","OC0A",0),1:("D9","OC1A",2),2:("D11","OC2A",4),3:("D2","OC3B",6),4:("D2","OC4B",6)}
MODES={"F":"Fast PWM","P":"Phase Correct","C":"Phase and Frequency Correct"}
CASES={}
def add(p,t,top,ocr,n,com=2,update=False,suffix=""):
    for mode in ("F","P") if t in (0,2) else ("F","P","C"):
        case=f"H{p}{suffix}{mode}"
        CASES[case]=dict(case=case,model=f"P{p}",timer=t,mode=mode,top=top,ocr=ocr,n=n,com=com,update=update)
add(1,0,255,127,64);add(2,0,255,63,64);add(3,2,255,127,64)
add(4,1,255,127,64);add(5,1,200,50,64);add(6,1,255,63,64,update=True)
add(7,1,255,0,64);add(8,1,255,255,64);add(9,1,255,63,64,com=3)
add(10,3,511,255,8,suffix="A");add(10,4,511,255,8,suffix="B")
def need(ok,msg):
    if not ok: raise RuntimeError(msg)
def now(): return dt.datetime.now(dt.timezone.utc).isoformat()
def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def dump(path,obj): Path(path).write_text(json.dumps(obj,ensure_ascii=False,indent=2),encoding="utf-8")
def expected(case):
    e=CASES[case].copy();t,m,T,o,n,c=(e[k] for k in ("timer","mode","top","ocr","n","com"))
    w=(3 if m=="F" else 1) if t in (0,2) else {"F":14,"P":10,"C":8}[m]
    divs=[1,8,32,64,128,256,1024] if t==2 else [1,8,64,256,1024]
    cs=divs.index(n)+1;P=T+1 if m=="F" else 2*T;H=o+1 if m=="F" else 2*o
    if c==3:H=P-H
    pin,oc,ch=PINS[t];tick=n/16
    e.update(mode_name=MODES[m],pin=pin,oc=oc,channel=ch,wgm=w,cs=cs,
             tccra=(c<<(4 if t>=3 else 6))|(w&3),tccrb=((w&12)<<1)|cs,
             period_ticks=P,high_ticks=H,tick_us=tick,period_us=P*tick,high_us=H*tick,
             duty=H/P,frequency_hz=1e6/(P*tick),constant=1 if H==P else 0 if H==0 else None)
    if e["update"]:
        e.update(next_ocr=191,write_tick=96,model_first_rise={"F":256,"P":320,"C":448}[m],
                 model_transition_high={"F":192,"P":382,"C":254}[m],
                 new_high_ticks=192 if m=="F" else 382)
    return e
def check_snap(reply,e=None,updated=False):
    v=[int(x) for x in reply.split()]
    need(len(v)==12 and all(0<=x<=65535 for x in v),"Invalid SNAP")
    r=dict(zip("timer tccra tccrb top ocr_readback ddr port timsk tcnt running_mask output_mask marker".split(),v))
    if e is None:
        need(v==[255,0,0,0,0,0,0,0,0,0,0,0],f"STOP not confirmed: {r}")
    else:
        want=[e["timer"],e["tccra"],e["tccrb"],e["top"],e["next_ocr"] if updated else e["ocr"],1,0,0]
        need(v[:8]==want and r["tcnt"]<=e["top"] and v[9:]==[1<<e["timer"],1<<e["timer"],int(updated)],f"Readback differs: {r}")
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
MON=Monitor();BUILD=None;CURRENT=None
def load_build():
    b=json.loads((ROOT/"firmware/build-info.json").read_text(encoding="utf-8-sig"))
    need(b["schema"]=="NANO-05.2H/build/1" and b["version"]==VERSION,"Wrong build manifest")
    for name,digest in b["artifacts"].items():need(sha(ROOT/"firmware"/name)==digest,"Changed artifact: "+name)
    for name,digest in b["source_files"].items():need(sha(ROOT/name)==digest,"Changed source: "+name)
    need((ROOT/"FLASH_VERIFIED_SHA256.txt").read_text().strip().lower()==b["artifacts"]["monitor.hex"],"Missing matching flash receipt")
    return b
def stop():
    global CURRENT
    MON.request("STOP");r=check_snap(MON.request("SNAP"));CURRENT=None;return r
def configure(case):
    global CURRENT
    e=expected(case);stop()
    cmd="APPLY {timer} {wgm} {n} {top} {ocr} {com}".format(**e)
    try:
        r=check_snap(MON.request(cmd),e)
        time.sleep(.025)
        r2=check_snap(MON.request("SNAP"),e)
    except Exception as exc:
        if MON.ser:
            try:stop()
            except Exception as stop_exc:raise RuntimeError(f"Configure failed: {exc}; STOP unconfirmed: {stop_exc}") from exc
        raise
    CURRENT=case
    return {"case":case,"initial_readback":r,"settled_readback":r2}
def write_update(e):
    v=list(map(int,MON.request("UPDATE").split()))
    need(len(v)==3 and v[2]==191 and 96<=v[0]<=v[1]<=97,"Write timing not confirmed")
    return {"tcnt_before":v[0],"tcnt_after":v[1],"ocr_readback":v[2],"note":"Readback is written OCR; internal transfer is inferred only from physical output."}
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
def analyze(path,e,rate):
    channels=[e["channel"]]+([7] if e["update"] else [])
    ch,end,rows=parse_csv(path,rate,channels);us=1e6/rate;guard=round(GUARD_US/us);sig=ch[e["channel"]]
    result=dict(origin="PHYSICAL_CSV",channel=e["channel"],sample_rate=rate,sample_step_us=us,csv_rows=rows,
                last_csv_timestamp_s=end/rate,transitions=len(sig)-1,initial_level=sig[0][1],
                edges_preview=[[t*us,s] for t,s in sig[:60]],requested_capture_s=DURATION,
                predefined_start_guard_us=GUARD_US,
                note="Raw CSV retained. The fixed prefix is excluded from steady-state acceptance, NEVER interpreted as trigger cause.")
    if e["constant"] is not None:
        # Constant cases require the expected level across the ENTIRE capture; no prefix exclusion.
        need(len(sig)==1 and sig[0][1]==e["constant"],"Constant output mismatch / transitions")
        return dict(result,status="PASS_CONSTANT_TIMED_CAPTURE",level=e["constant"],
                    note="Timed SAL completed. Edge CSV alone does not establish duration when only initial row is present.")
    c=cycles(sig);prefix=[x for x in c if x[0]<guard]
    result["prefix"]=classify_prefix(prefix,e,rate)
    if not e["update"]:
        actual=[x for x in c if x[0]>=guard]
        return dict(result,status="PASS_STEADY_SELECTED_WINDOW",measurement=metrics(actual,e,rate,e["duty"],100))
    mark=ch[7]
    need(len(mark)==2 and mark[0]==(0,0) and mark[1][1]==1,"Expected exactly one D7 rising marker")
    mt=mark[1][0];P=e["period_us"];margin=round(2*P/us)
    pre=[x for x in c if x[0]>=guard and x[1]<mt-margin]
    post=[x for x in c if x[0]>=mt+margin]
    old=metrics(pre,e,rate,e["duty"],10);new=metrics(post,e,rate,e["new_high_ticks"]/e["period_ticks"],60)
    # First complete pulse after write marker. No inference from UART timestamps.
    state=next(s for t,s in reversed(sig) if t<=mt)
    need(state==0,"Expected OC LOW at write marker")
    after=[(t,s) for t,s in sig[1:] if t>mt]
    need(len(after)>=2 and after[0][1]==1 and after[1][1]==0,"Missing transition pulse after marker")
    r,f=after[0][0],after[1][0]
    ratio=old["period_us"]["mean"]/P
    tick=e["tick_us"]*ratio
    delay=(r-mt)*us;width=(f-r)*us
    want_delay=(e["model_first_rise"]-e["write_tick"])*tick
    want_width=e["model_transition_high"]*tick
    tol_delay=2*tick+2*us;tol_width=2*us*(1+e["model_transition_high"]/e["period_ticks"])+.002*want_width
    need(abs(delay-want_delay)<=tol_delay,f"Marker-to-rise mismatch: {delay} vs {want_delay} us")
    need(abs(width-want_width)<=tol_width,f"Transition pulse width mismatch: {width} vs {want_width} us")
    return dict(result,status="PASS_TRANSITION_PATTERN",old_steady=old,new_steady=new,marker_us=mt*us,
        first_rise_after_marker_us=r*us,first_fall_after_marker_us=f*us,
        marker_to_rise_us=delay,expected_marker_to_rise_us=want_delay,transition_high_us=width,
        expected_transition_high_us=want_width,tolerance_marker_us=tol_delay,tolerance_width_us=tol_width,
        note="Physical marker and PWM edges support the predicted transfer pattern; active OCR register is not directly observed.")
def one(folder,case,manager,device,automation):
    e=expected(case);d=folder/case;d.mkdir()
    r=dict(case=case,expected=e,mcu_status="NOT_RUN",physical_status="NOT_RUN",errors=[])
    start=len(MON.log)
    try:
        r["apply"]=configure(case)
        r["mcu_status"]="PASS"
        cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=RATE)
        cap_cfg=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=DURATION))
        with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=cap_cfg) as cap:
            start_capture=now()
            update_error=None
            if e["update"]:
                time.sleep(.055) # timed capture already requested; marker proves presence in the recording
                try:r["write_readback"]=write_update(e)
                except Exception as exc:update_error=str(exc)
            cap.wait()
            r["timed_capture"]={"start_wait_utc":start_capture,"complete_utc":now(),"duration_requested_s":DURATION,
                "sample_rate":RATE,"channels":list(range(8)),"glitch_filter":"not configured","trigger":"timed capture; D7 marker for H6"}
            cap.save_capture(filepath=str(d/"capture.sal"))
            cap.export_raw_data_csv(directory=str(d),digital_channels=list(range(8)))
            if update_error:raise RuntimeError(update_error)
        r["after_capture"]=check_snap(MON.request("SNAP"),e,e["update"])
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
        global CURRENT
        if self.headers.get("Host")!=HOST or self.path!="/api" or self.headers.get("Origin")!=ORIGIN or self.headers.get("X-Lab-Token")!=TOKEN or self.headers.get("Content-Type")!="application/json":
            self.js({"error":"Rejected"},403);return
        try:
            n=int(self.headers.get("Content-Length","0"));need(0<n<=4096,"Invalid length")
            d=json.loads(self.rfile.read(n));need(isinstance(d,dict),"Expected object")
            op=d.get("op")
            if op=="status":r={"connected":MON.ser is not None,"identity":MON.info,"case":CURRENT,"ports":[p.device for p in list_ports.comports()],"cases":[expected(k) for k in CASES],"sample_rate":RATE}
            elif op=="connect":
                if MON.ser:stop()
                CURRENT=None
                r=MON.connect(d.get("port"))
            elif op=="stop":r=stop()
            elif op=="apply":
                case=d.get("case");need(case in CASES,"Unknown case");r=configure(case)
            elif op=="update":
                need(CURRENT in CASES and CASES[CURRENT]["update"],"Select/apply an H6 case first");r=write_update(expected(CURRENT))
            elif op=="run":
                case=d.get("case");need(case in CASES,"Unknown case");r=archive_run([case])
            else:raise ValueError("Invalid operation")
            self.js({"ok":True,"result":r})
        except Exception as exc:self.js({"ok":False,"error":str(exc)},400)
def main():
    global serial,list_ports,RATE,BUILD,RESULTS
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
        if a.port:MON.connect(a.port)
        if a.batch:
            need(a.port and len(set(a.cases))==len(a.cases),"Port and unique case list required")
            out=archive_run(a.cases)
            return 0 if out["report"]["status"]=="PASS_SELECTED_SCOPE" else 2
        srv=HTTPServer(("127.0.0.1",8770),Handler)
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
