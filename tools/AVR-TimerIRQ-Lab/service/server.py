"""NANO-04.4H local instrument owner. No simulated readings."""
import argparse, csv, datetime as dt, hashlib, json, re, secrets, time, uuid, webbrowser, zipfile
from pathlib import Path
from http.server import HTTPServer, BaseHTTPRequestHandler
from contextlib import ExitStack
from decimal import Decimal
import tempfile

ROOT=Path(__file__).resolve().parents[1]
HOST="127.0.0.1:8767"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
SOURCES=[{"code":1,"timer":2,"kind":"COMPA","bit":1,"vector":7},{"code":2,"timer":2,"kind":"COMPB","bit":2,"vector":8},{"code":3,"timer":2,"kind":"OVF","bit":0,"vector":9},{"code":4,"timer":1,"kind":"CAPT","bit":5,"vector":10},{"code":5,"timer":1,"kind":"COMPA","bit":1,"vector":11},{"code":6,"timer":1,"kind":"COMPB","bit":2,"vector":12},{"code":7,"timer":1,"kind":"OVF","bit":0,"vector":13},{"code":8,"timer":0,"kind":"COMPA","bit":1,"vector":14},{"code":9,"timer":0,"kind":"COMPB","bit":2,"vector":15},{"code":10,"timer":0,"kind":"OVF","bit":0,"vector":16},{"code":11,"timer":3,"kind":"CAPT","bit":5,"vector":32},{"code":12,"timer":3,"kind":"COMPA","bit":1,"vector":33},{"code":13,"timer":3,"kind":"COMPB","bit":2,"vector":34},{"code":14,"timer":3,"kind":"OVF","bit":0,"vector":35},{"code":15,"timer":4,"kind":"CAPT","bit":5,"vector":41},{"code":16,"timer":4,"kind":"COMPA","bit":1,"vector":42},{"code":17,"timer":4,"kind":"COMPB","bit":2,"vector":43},{"code":18,"timer":4,"kind":"OVF","bit":0,"vector":44}]
RATE=2000000
serial=list_ports=None

class Monitor:
    def __init__(self): self.ser=None; self.seq=0; self.log=[]
    def close(self):
        if self.ser:
            self.ser.close();self.ser=None
    def connect(self,port):
        if port not in {p.device for p in list_ports.comports()}: raise ValueError("COM not enumerated")
        self.close();self.log=[]
        self.ser=serial.Serial(port,38400,timeout=.1,write_timeout=1)
        try:
            time.sleep(2.5);self.ser.reset_input_buffer()
            if self.request("INFO")!="AVRTIRQ/1 ATmega328PB 16000000" or self.request("VERSION")!="0.1.0":
                raise ValueError("Wrong firmware")
            self.request("STOP")
        except Exception:
            self.close();raise
        return self.snapshot()
    def request(self,cmd):
        if not self.ser: raise RuntimeError("Monitor disconnected")
        if not isinstance(cmd,str) or len(cmd)>80 or not re.fullmatch(r"[A-Z0-9a-fxX ]+",cmd): raise ValueError("Invalid command")
        self.seq=self.seq%65535+1; seq=str(self.seq)
        self.log.append({"utc":dt.datetime.now(dt.timezone.utc).isoformat(),"tx":seq+" "+cmd})
        try:
            self.ser.write((seq+" "+cmd+"\n").encode("ascii"));self.ser.flush()
            end=time.monotonic()+3; buf=bytearray()
            while time.monotonic()<end:
                b=self.ser.read(1)
                if not b:continue
                if b!=b"\n":
                    buf.extend(b)
                    if len(buf)>2048:raise RuntimeError("Reply too long")
                    continue
                reply=buf.decode("ascii").strip();self.log.append({"rx":reply})
                parts=reply.split(" ",2)
                if len(parts)<2 or parts[0]!=seq:raise RuntimeError("Sequence mismatch")
                if parts[1]=="ERR":raise ValueError(reply)
                if parts[1]!="OK":raise RuntimeError("Invalid reply")
                return parts[2] if len(parts)>2 else ""
            raise TimeoutError("No matching reply")
        except (serial.SerialException,TimeoutError,UnicodeError,RuntimeError) as e:
            self.close();raise RuntimeError("State unknown; no automatic retry. Reset board. "+str(e)) from e
    def snapshot(self):
        v=list(map(int,self.request("SNAP").split()))
        if len(v)!=52:raise RuntimeError("Invalid snapshot")
        return dict(I=v[0],configured=v[1],overflow=v[2],order_len=v[3],
                    timers=[dict(zip(("TIMSK","TIFR","TCNT","OCRA","OCRB","ICR"),v[4+n*6:10+n*6])) for n in range(5)],
                    counts=v[34:52])

MON=Monitor()
ACTIVE=None
LAST=None

def need(ok,msg):
    if not ok: raise RuntimeError(msg)

def order():
    v=list(map(int,MON.request("ORDER").split()))
    need(len(v)>=2 and len(v)==v[0]+2 and v[1] in (0,1) and all(1<=n<=18 for n in v[2:]),"Invalid ORDER")
    return dict(overflow=v[1],codes=v[2:],vectors=[SOURCES[n-1]["vector"] for n in v[2:]])

def snapshot():
    return dict(state=MON.snapshot(),order=order(),origin="REAL_MCU")

def decode_csv(path):
    pulses=[]; marks=[]; previous=None; last=-1; start=None
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        rows=csv.reader(f)
        need(next(rows)==["Time [s]"]+["Channel "+str(n) for n in range(8)],"Unexpected CSV header")
        for row in rows:
            need(len(row)==9,"CSV row")
            q=Decimal(row[0])*RATE
            need(q.is_finite() and q==q.to_integral_value(),"Off sample grid")
            t=int(q);v=tuple(map(int,row[1:]))
            need(t>=last and all(x in (0,1) for x in v),"Invalid CSV")
            code=sum(v[i]<<i for i in range(5))
            if previous is None:
                need(t==0 and v[5]==0 and v[6]==0,"Capture begins inside strobe/MARK")
            else:
                if v[6]!=previous[6]: marks.append((t,v[6]))
                if v[5] and not previous[5]:
                    need(1<=code<=18,"Invalid source code")
                    start=dict(code=code,vector=SOURCES[code-1]["vector"],timer=SOURCES[code-1]["timer"],
                               kind=SOURCES[code-1]["kind"],start_sample=t,mark=v[6])
                elif v[5]:
                    need(start is not None and code==start["code"] and v[6]==start["mark"],"Code/MARK changed inside ISR")
                elif previous[5]:
                    need(start is not None and t>start["start_sample"],"Invalid strobe")
                    start.update(end_sample=t,start_s=start["start_sample"]/RATE,
                                 width_us=(t-start["start_sample"])*1e6/RATE)
                    pulses.append(start);start=None
            previous=v;last=t
    need(previous is not None and last>0 and start is None and not previous[6],"Incomplete capture")
    return dict(origin="PHYSICAL_CSV",duration_s=last/RATE,pulses=pulses,marks=marks)

def verify_batch(data, expected):
    marks=data["marks"]
    need([v for _,v in marks]==[1,0]*len(expected),"Wrong MARK count")
    for (a,b),want in zip(zip(marks[::2],marks[1::2]),expected):
        lo,hi=a[0],b[0]
        got=[p["vector"] for p in data["pulses"] if lo<p["start_sample"]<p["end_sample"]<hi]
        need(got==want,"Physical vector order: expected "+str(want)+" got "+str(got))
    need(len(data["pulses"])==sum(map(len,expected)),"Unexpected ISR outside phases")

def waveform(path,pulse):
    lo=max(0,pulse["start_sample"]-8);hi=pulse["end_sample"]+8
    values=None;out=[]
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        rows=csv.reader(f);next(rows)
        for row in rows:
            t=int(Decimal(row[0])*RATE);v=list(map(int,row[1:]))
            if t<lo: values=v;continue
            if not out and t>lo and values is not None:out.append([lo,*values])
            if t>hi:break
            out.append([t,*v]);values=v
    if values is not None and out and out[-1][0]<hi:out.append([hi,*values])
    return dict(lo=lo,hi=hi,rows=out)

def start_capture():
    global ACTIVE
    need(MON.ser and ACTIVE is None,"Connect MCU; stop existing capture first")
    from saleae import automation
    folder=ROOT/"runs"/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    stack=ExitStack()
    try:
        manager=stack.enter_context(automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5))
        devices=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
        need(len(devices)==1,"Exactly one physical Logic device required")
        cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=RATE)
        capture=stack.enter_context(manager.start_capture(device_id=devices[0].device_id,device_configuration=cfg,
                     capture_configuration=automation.CaptureConfiguration(buffer_size_megabytes=128,capture_mode=automation.ManualCaptureMode())))
        ACTIVE=dict(folder=folder,stack=stack,cap=capture,start=len(MON.log),device_id=devices[0].device_id)
        time.sleep(.25)
        return dict(active=True,folder=str(folder))
    except BaseException:
        stack.close();raise

def end_capture(extra=None,expected=None):
    global ACTIVE,LAST
    need(ACTIVE is not None,"No active capture")
    a=ACTIVE;ACTIVE=None;folder=a["folder"]
    report=dict(origin="PHYSICAL_CAPTURE",status="INCOMPLETE_OR_FAIL",sample_rate=RATE,device_id=a["device_id"])
    if extra:report.update(extra)
    try:
        a["cap"].stop()
        a["cap"].save_capture(filepath=str(folder/"capture.sal"))
        a["cap"].export_raw_data_csv(directory=str(folder),digital_channels=list(range(8)))
        data=decode_csv(folder/"digital.csv");report["analysis"]=data
        if expected is not None:
            verify_batch(data,expected)
            need(not report.get("batch_error"),"Batch register check failed")
            report["status"]="PASS_15_SOURCES"
        elif not report.get("batch_error"):
            report["status"]="CAPTURED_NOT_VALIDATED"
    except Exception as e:report["error"]=str(e)
    finally:
        try:a["stack"].close()
        except Exception as e:report["close_error"]=str(e);report["status"]="INCOMPLETE_OR_FAIL"
        report["commands"]=MON.log[a["start"]:]
        report["artifacts"]={p.name:dict(bytes=p.stat().st_size,sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in folder.iterdir() if p.is_file()}
        (folder/"report.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
        archive=folder.with_suffix(".zip")
        with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.iterdir()):
                if p.is_file():z.write(p,p.name)
        LAST=dict(folder=str(folder),archive=str(archive),report=report)
        print(report["status"],"RESULT_ARCHIVE="+str(archive),flush=True)
    return LAST

def batch():
    need(MON.ser and ACTIVE is None,"Connect MCU; stop existing capture first")
    phases=[];expected=[]
    MON.request("STOP");MON.request("RESET")
    start_capture();error=None
    try:
        for n in range(5):
            MON.request("STOP");MON.request("RESET")
            top=255 if n in (0,2) else 65535
            MON.request(f"CFG {n} {top-20} {top-15} {top-10}")
            base=MON.snapshot()
            need(base["I"]==0 and all(t["TIMSK"]==0 and (t["TIFR"]&7)==0 for t in base["timers"]),"Baseline")
            MON.request("MARK 1")
            MON.request("GLOBAL 1")
            MON.request(f"RUN {n} 3")
            pending=MON.snapshot()
            need(pending["I"]==1 and (pending["timers"][n]["TIFR"]&7)==7 and not any(pending["counts"]),"Masked flags")
            MON.request("GLOBAL 0");MON.request(f"MASK {n} 7")
            cli=MON.snapshot()
            need(cli["I"]==0 and cli["timers"][n]["TIMSK"]==7 and (cli["timers"][n]["TIFR"]&7)==7 and not any(cli["counts"]),"Pending with CLI")
            MON.request("GLOBAL 1")
            done=MON.snapshot();o=order()
            wanted=[s["vector"] for s in SOURCES if s["timer"]==n and s["bit"] in (0,1,2)]
            need(done["I"]==1 and (done["timers"][n]["TIFR"]&7)==0 and o["vectors"]==wanted and not o["overflow"],"Service/order")
            need(done["counts"]==[int(s["vector"] in wanted) for s in SOURCES],"Counts")
            MON.request("MARK 0")
            phases.append(dict(timer=n,base=base,pending=pending,cli=cli,done=done,order=o))
            expected.append(wanted)
        MON.request("STOP")
    except Exception as e:
        error=str(e)
        if MON.ser:
            try:MON.request("STOP")
            except Exception as cleanup:error+="; STOP "+str(cleanup)
    return end_capture(dict(batch="15_COMPARE_OVERFLOW",phases=phases,batch_error=error),expected if not error else None)

def dispatch(d):
    op=d.get("op")
    if op=="ports":return [p.device for p in list_ports.comports()]
    if op=="status":return dict(connected=MON.ser is not None,capture=ACTIVE is not None,sources=SOURCES)
    if op=="connect":
        need(ACTIVE is None,"Stop capture first");MON.connect(d.get("port"));return snapshot()
    if op=="snapshot":return snapshot()
    if op=="command":
        cmd=d.get("command")
        need(isinstance(cmd,str) and cmd.split() and cmd.split()[0] in ("STOP","RESET","GLOBAL","CFG","MASK","CLEAR","RUN","CAP","MARK"),"Command not allowed")
        MON.request(cmd);return snapshot()
    if op=="capture_start":return start_capture()
    if op=="capture_stop":return end_capture()
    if op=="batch":return batch()
    if op=="wave":
        need(LAST is not None,"No capture")
        i=d.get("index")
        p=LAST["report"].get("analysis",{}).get("pulses",[])
        need(type(i) is int and 0<=i<len(p),"Invalid pulse")
        return waveform(Path(LAST["folder"])/"digital.csv",p[i])
    raise ValueError("Unknown operation")

class Handler(BaseHTTPRequestHandler):
    def send(self,status,data,mime):
        self.send_response(status);self.send_header("Content-Type",mime);self.send_header("Content-Length",str(len(data)));self.send_header("Cache-Control","no-store");self.send_header("X-Content-Type-Options","nosniff");self.send_header("X-Frame-Options","DENY");self.end_headers();self.wfile.write(data)
    def js(self,obj,status=200):self.send(status,json.dumps(obj,ensure_ascii=False).encode(),"application/json; charset=utf-8")
    def do_GET(self):
        if self.headers.get("Host")!=HOST or self.path!="/":self.js({"error":"Rejected"},403);return
        self.send(200,(ROOT/"web/index.html").read_text(encoding="utf-8").replace("__SESSION_TOKEN__",TOKEN).encode(),"text/html; charset=utf-8")
    def do_POST(self):
        if self.headers.get("Host")!=HOST or self.path!="/api" or self.headers.get("Origin")!=ORIGIN or self.headers.get("X-Lab-Token")!=TOKEN or self.headers.get("Content-Type")!="application/json":
            self.js({"error":"Rejected"},403);return
        try:
            n=int(self.headers.get("Content-Length","0"));need(0<n<=16384,"Invalid length")
            d=json.loads(self.rfile.read(n));need(isinstance(d,dict),"Expected object")
            self.js({"ok":True,"result":dispatch(d)})
        except Exception as e:self.js({"ok":False,"error":str(e)},400)

def self_test():
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp)/"digital.csv"
        header=["Time [s]"]+["Channel "+str(n) for n in range(8)]
        def row(t,code=0,strobe=0,mark=0):
            return [str(Decimal(t)/RATE)]+[(code>>i)&1 for i in range(5)]+[strobe,mark,0]
        def write(rows):
            with p.open("w",newline="") as f:csv.writer(f).writerows([header]+rows)
        valid=[row(0),row(10,mark=1),row(20,1,1,1),row(40,0,0,1),row(50,mark=0),row(60)]
        write(valid);data=decode_csv(p);verify_batch(data,[[7]])
        need(data["pulses"][0]["width_us"]==10,"Pulse width")
        for bad in [valid[:3]+[row(30,2,1,1)]+valid[3:],valid[:2]+[row(20,31,1,1)]+valid[3:]]:
            write(bad)
            try:decode_csv(p)
            except RuntimeError:pass
            else:raise RuntimeError("Bad waveform accepted")
        try:verify_batch(data,[[8]])
        except RuntimeError:pass
        else:raise RuntimeError("Bad vector accepted")
    print("SELFTEST PASS: synthetic CSV decoder and negative cases; no hardware",flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--port");p.add_argument("--open",action="store_true");p.add_argument("--self-test",action="store_true");a=p.parse_args()
    if a.self_test:self_test();raise SystemExit(0)
    import serial
    from serial.tools import list_ports
    server=HTTPServer(("127.0.0.1",8767),Handler)
    try:
        if a.port:print(MON.connect(a.port),flush=True)
        print(ORIGIN,flush=True)
        if a.open:webbrowser.open(ORIGIN)
        server.serve_forever()
    except KeyboardInterrupt:pass
    finally:
        if MON.ser:
            try:MON.request("STOP")
            except Exception as e:print("STOP unconfirmed:",e)
        if ACTIVE:
            try:end_capture()
            except Exception as e:print("Capture close error:",e)
        MON.close();server.server_close()
