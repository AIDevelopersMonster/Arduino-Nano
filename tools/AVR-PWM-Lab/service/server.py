"""KONTAKTS NANO-05.1H. One UART/Logic 2 owner; no synthetic fallback."""
import argparse, csv, datetime as dt, hashlib, json, re, secrets, shutil
import statistics, time, uuid, webbrowser, zipfile
from decimal import Decimal
from pathlib import Path
from http.server import HTTPServer, BaseHTTPRequestHandler

ROOT=Path(__file__).resolve().parents[1]
HOST="127.0.0.1:8770"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
VERSION="0.2.0-PWM"
INFO="AVRPWM/1 ATmega328PB 16000000"
CS={1:1,8:2,64:3,256:4,1024:5}
# Preserve H numbering in the original hardware plan. H5 is split; H9/H10
# close P3/P10 coverage. H8 checks STOP after an active H1.
CASES={
 "H1":(64,127,2,1,"P1: 50%"),
 "H2":(64,63,2,1,"P2: 25%"),
 "H3":(64,63,3,1,"P4: инверсия"),
 "H4":(64,0,2,1,"P5: минимальный импульс"),
 "H5A":(64,255,2,1,"P6: постоянный HIGH"),
 "H5B":(64,255,3,1,"P9: постоянный LOW"),
 "H6":(8,127,2,1,"P7: предделитель /8"),
 "H7":(64,127,2,0,"P8: выход отключён"),
 "H8":(64,127,2,1,"STOP после H1"),
 "H9":(64,191,2,1,"P3: 75%"),
 "H10":(64,128,2,1,"P10: один шаг"),
}
RATE=2_000_000; DURATION=0.30; CLOCK_BAND=.01
serial=list_ports=None
def need(ok,msg):
    if not ok: raise RuntimeError(msg)
def now(): return dt.datetime.now(dt.timezone.utc).isoformat()
def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def dump(path,obj): Path(path).write_text(json.dumps(obj,ensure_ascii=False,indent=2),encoding="utf-8")
def expected(case):
    n,o,c,d,label=CASES[case]
    h=o+1 if c==2 else 255-o
    tick=n/16
    return dict(case=case,label=label,n=n,ocr=o,com=c,ddr=d,
        tick_us=tick,period_us=256*tick,high_us=h*tick,duty=h/256,
        frequency_hz=16_000_000/(n*256),constant=(1 if h==256 else 0 if h==0 else None),
        output_asserted=bool(d and case!="H8"))
def check_snap(reply,e,stopped=False):
    v=[int(x) for x in reply.split()]
    need(len(v)==7 and all(0<=x<=255 for x in v),"Invalid SNAP fields")
    r=dict(zip("tccr0a tccr0b ocr0a ddrd6 portd6 timsk0 tcnt0".split(),v))
    actual=[r[k] for k in ("tccr0a","tccr0b","ddrd6","portd6","timsk0")]
    want=[0,0,0,0,0] if stopped else [e["com"]*64+3,CS[e["n"]],e["ddr"],0,0]
    need(actual==want and (stopped or r["ocr0a"]==e["ocr"]),f"Readback differs: {r}")
    if stopped:need(r["tcnt0"]==0,"STOP counter nonzero")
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
MON=Monitor();BUILD=None
def load_build():
    b=json.loads((ROOT/"firmware/build-info.json").read_text(encoding="utf-8-sig"))
    for name,digest in b["artifacts"].items():need(sha(ROOT/"firmware"/name)==digest,"Changed artifact: "+name)
    for name,digest in b["source_files"].items():need(sha(ROOT/name)==digest,"Changed source: "+name)
    need((ROOT/"FLASH_VERIFIED_SHA256.txt").read_text().strip().lower()==b["artifacts"]["monitor.hex"],"Missing matching flash receipt")
    return b
def stats(v):
    return {"count":len(v),"min":min(v),"max":max(v),"mean":statistics.mean(v)}
def parse_csv(path,rate):
    prev=None;last=-1;changes=[];rows=0
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        rd=csv.reader(f)
        header=next(rd)
        # Standard Logic 2 digital CSV; select CH0 by actual header.
        need(header[0]=="Time [s]" and "Channel 0" in header and len(set(header))==len(header),"Unexpected CSV header")
        col=header.index("Channel 0")
        for r in rd:
            need(len(r)==len(header),"Invalid CSV row size")
            q=Decimal(r[0])*rate
            need(q.is_finite(),"Invalid timestamp")
            t=int(q.to_integral_value());need(abs(q-t)<=Decimal(".15") and t>=last,"Timestamp outside sample grid")
            need(all(v in ("0","1") for v in r[1:]),"Non-digital CSV")
            state=int(r[col]);rows+=1
            if prev is None:need(t==0,"Missing initial sample");changes.append((t,state))
            elif state!=prev:need(t>last,"Contradictory samples");changes.append((t,state))
            last=t;prev=state
    need(rows>0,"Empty CSV")
    return changes,last,rows
def analyze(path,e,rate):
    ch,end,rows=parse_csv(path,rate);us=1e6/rate
    base=dict(origin="PHYSICAL_CSV",channel=0,sample_rate=rate,sample_step_us=us,
              csv_rows=rows,last_csv_timestamp_s=end/rate,transitions=len(ch)-1,
              initial_level=ch[0][1],requested_capture_s=DURATION,
              edges_preview=[[t*us,s] for t,s in ch[:50]])
    if not e["output_asserted"]:
        return dict(base,status="PIN_LEVEL_NOT_ASSERTED",reason="DDR or STOP: pin electrical level not inferred")
    if e["constant"] is not None:
        need(len(ch)==1 and ch[0][1]==e["constant"],"Constant output mismatch / transitions")
        # Edge export may have only its initial row. Timed SAL is retained.
        # No claims about independently confirmed CSV endpoint.
        return dict(base,status="PASS_NO_TRANSITIONS_IN_TIMED_CAPTURE",level=e["constant"],
            note="Timed capture completed; CSV endpoint does not independently establish full time span if only one row.")
    edges=ch[1:] # omit initial sample (not a measured edge)
    rises=[t for t,s in edges if s==1]
    falls=[t for t,s in edges if s==0]
    periods=[];highs=[];duties=[];j=0
    for a,b in zip(rises,rises[1:]):
        while j<len(falls) and falls[j]<=a:j+=1
        need(j<len(falls) and a<falls[j]<b,"Incomplete/interleaved high pulse")
        period=(b-a)*us;high=(falls[j]-a)*us
        need(not (j+1<len(falls) and falls[j+1]<b),"Extra falling edge")
        periods.append(period);highs.append(high);duties.append(high/period)
    need(len(periods)>=100,"Less than 100 complete measured periods")
    tp=2*us+e["period_us"]*CLOCK_BAND
    need(all(abs(x-e["period_us"])<=tp for x in periods),"Period outside nominal ±1% + 2 samples")
    need(all(abs(h-p*e["duty"])<=2*us*(1+e["duty"]) for h,p in zip(highs,periods)),"Duty/width outside edge quantization tolerance")
    return dict(base,status="PASS_SELECTED_WAVEFORM",period_us=stats(periods),high_us=stats(highs),
                low_us=stats([p-h for p,h in zip(periods,highs)]),
                duty_percent=stats([100*u for u in duties]),frequency_hz=stats([1e6/p for p in periods]),
                tolerance_period_us=tp,tolerance_width_us=2*us*(1+e["duty"]),
                note="Nominal clock band not calibration; only steady-state waveform measured.")
def one(folder,case,manager,device,automation):
    e=expected(case);d=folder/case;d.mkdir()
    r=dict(case=case,expected=e,mcu_status="NOT_RUN",physical_status="NOT_RUN",errors=[])
    start=len(MON.log)
    try:
        MON.request("STOP")
        cmd=f'PWM0 APPLY {e["n"]} {e["ocr"]} {e["com"]} {e["ddr"]}'
        r["apply_readback"]=check_snap(MON.request(cmd),e)
        # Capture settled operation only, not the OCR double-buffer transition.
        time.sleep(.025)
        if case=="H8":MON.request("STOP")
        r["before_capture"]=check_snap(MON.request("SNAP"),e,case=="H8")
        r["mcu_status"]="PASS"
        cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),
                digital_sample_rate=RATE) # default no glitch filter
        capture_cfg=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=DURATION))
        with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=capture_cfg) as cap:
            start_capture=now(); cap.wait()
            r["timed_capture"]={"start_wait_utc":start_capture,"complete_utc":now(),"duration_requested_s":DURATION,
                "sample_rate":RATE,"channels":list(range(8)),"glitch_filter":"not configured"}
            cap.save_capture(filepath=str(d/"capture.sal"))
            cap.export_raw_data_csv(directory=str(d),digital_channels=list(range(8)))
        r["after_capture"]=check_snap(MON.request("SNAP"),e,case=="H8")
        r["measurement"]=analyze(d/"digital.csv",e,RATE)
        r["physical_status"]=r["measurement"]["status"]
    except Exception as exc:r["errors"].append(str(exc));r["physical_status"]="FAIL_OR_INCOMPLETE"
    finally:
        if MON.ser:
            try:
                MON.request("STOP")
                r["final_stop"]=check_snap(MON.request("SNAP"),e,True)
            except Exception as exc:r["errors"].append("STOP unconfirmed: "+str(exc))
        r["commands"]=MON.log[start:]
        dump(d/"uart.json",r["commands"])
        r["artifacts"]={p.name:{"sha256":sha(p),"bytes":p.stat().st_size} for p in d.iterdir() if p.is_file()}
        dump(d/"report.json",r)
    return r
def archive_run(cases):
    need(MON.ser is not None,"MCU connection required")
    f=ROOT/"runs"/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    f.mkdir(parents=True)
    b=f/"build";b.mkdir()
    for name in ("build-info.json",*BUILD["artifacts"]):shutil.copy2(ROOT/"firmware"/name,b/name)
    shutil.copy2(ROOT/"FLASH_VERIFIED_SHA256.txt",b)
    for name in ("SOURCE_REVISION.txt","SOURCE_SHA256.txt","host-freeze.txt"):
        if (ROOT/name).is_file():shutil.copy2(ROOT/name,b)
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
                if r["errors"] or r["mcu_status"]!="PASS":break
    except Exception as exc:report["errors"].append(str(exc))
    finally:
        # Cases already stop on exit. Use one final STOP only if connected and
        # transport known, including failure before first case.
        if MON.ser:
            try:MON.request("STOP");check_snap(MON.request("SNAP"),expected("H1"),True)
            except Exception as exc:report["errors"].append("Final STOP: "+str(exc))
        report["finished_utc"]=now()
        report["commands"]=MON.log[begin:]
        good=len(report["cases"])==len(cases) and not report["errors"] and all(not r["errors"] and r["mcu_status"]=="PASS" for r in report["cases"])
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
    def js(self,obj,status=200):self.send(status,json.dumps(obj,ensure_ascii=False).encode(),"application/json; charset=utf-8")
    def do_GET(self):
        if self.headers.get("Host")!=HOST or self.path!="/":self.js({"error":"Rejected"},403);return
        html=(ROOT/"web/index.html").read_text(encoding="utf-8").replace("__SESSION_TOKEN__",TOKEN)
        self.send(200,html.encode(),"text/html; charset=utf-8")
    def do_POST(self):
        if self.headers.get("Host")!=HOST or self.path!="/api" or self.headers.get("Origin")!=ORIGIN or self.headers.get("X-Lab-Token")!=TOKEN or self.headers.get("Content-Type")!="application/json":
            self.js({"error":"Rejected"},403);return
        try:
            n=int(self.headers.get("Content-Length","0"));need(0<n<=4096,"Invalid length")
            d=json.loads(self.rfile.read(n));need(isinstance(d,dict),"Expected object")
            op=d.get("op")
            if op=="status":r={"connected":MON.ser is not None,"identity":MON.info,"ports":[p.device for p in list_ports.comports()],"cases":[expected(k) for k in CASES],"sample_rate":RATE}
            elif op=="connect":r=MON.connect(d.get("port"))
            elif op=="stop":MON.request("STOP");r=check_snap(MON.request("SNAP"),expected("H1"),True)
            elif op=="run":
                case=d.get("case");need(case in CASES,"Unknown case")
                r=archive_run([case])
            else:raise ValueError("Invalid operation")
            self.js({"ok":True,"result":r})
        except Exception as exc:self.js({"ok":False,"error":str(exc)},400)
def main():
    global serial,list_ports,RATE,BUILD
    p=argparse.ArgumentParser()
    p.add_argument("--port");p.add_argument("--open",action="store_true");p.add_argument("--probe",action="store_true")
    p.add_argument("--batch",action="store_true");p.add_argument("--cases",nargs="+",choices=list(CASES),default=list(CASES))
    p.add_argument("--rate",type=int,default=2_000_000)
    a=p.parse_args()
    need(2_000_000<=a.rate<=100_000_000,"Sample rate range");RATE=a.rate
    import serial
    from serial.tools import list_ports
    if a.probe:
        need(a.port,"--port required")
        try:print(json.dumps(MON.connect(a.port,probe=True),ensure_ascii=False))
        finally:MON.close()
        return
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
            try:MON.request("STOP")
            except Exception as exc:print("STOP unconfirmed:",exc)
        MON.close()
        if srv:srv.server_close()
if __name__=="__main__":raise SystemExit(main())
