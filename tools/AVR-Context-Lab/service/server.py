"""KONTAKTS Context Lab. Physical results only; one instrument owner."""
import argparse,csv,datetime as dt,hashlib,json,re,secrets,time,uuid,webbrowser,zipfile,tempfile,shutil
from pathlib import Path
from http.server import HTTPServer,BaseHTTPRequestHandler
from decimal import Decimal
ROOT=Path(__file__).resolve().parents[1]
HOST="127.0.0.1:8768"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
RATE=2000000
MAPS={"legacy":(2,3),"full":(5,6)}
CASES=["ASM_ZERO","ASM_MUL","GCC_MUL"]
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
            if self.request("INFO")!="AVRCXT/1 ATmega328PB 16000000" or self.request("VERSION")!="0.1.0":
                raise ValueError("Wrong firmware")
            self.request("STOP")
        except Exception:
            self.close();raise
        return True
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

MON=Monitor()
BUILD=None
LAYOUT="legacy"
LAST=None
def need(ok,msg):
    if not ok:raise RuntimeError(msg)

def load_build():
    f=ROOT/"firmware"
    b=json.loads((f/"build-info.json").read_text(encoding="utf-8-sig"))
    for name,digest in b["artifacts"].items():need(hashlib.sha256((f/name).read_bytes()).hexdigest()==digest,"Build artifact changed: "+name)
    need((ROOT/"FLASH_VERIFIED_SHA256.txt").read_text(encoding="ascii").strip().lower()==b["artifacts"]["monitor.hex"],"No matching verified flash receipt")
    return b

def decode_record(v,mode,build):
    need(len(v)==124 and all(type(n) is int and 0<=n<=255 for n in v),"Bad PROBE record")
    word=lambda i:v[i]|(v[i+1]<<8)
    before=v[:32];entry=v[32:64];after=v[64:96]
    r=dict(origin="MCU_INSTRUMENTED",mode=mode,case=CASES[mode],
           before=before,entry=entry if mode!=2 else None,after=after,
           sp_before=word(96),sp_entry=word(98) if mode!=2 else None,sp_body=word(100),sp_after=word(102),
           sreg_before=v[104],sreg_entry=v[105] if mode!=2 else None,sreg_body=v[106],sreg_after=v[107],
           frame=v[108:114] if mode!=2 else None,count=v[114],body_r1=v[115] if mode!=2 else None,body_r18=v[116] if mode!=2 else None,
           flags_before=v[117],flags_after=v[118],mask_before=v[119],mask_after=v[120],cnt_before=v[121],cnt_after=v[122],
           raw=v,checks=[])
    def ck(name,a,b):r["checks"].append({"name":name,"actual":a,"expected":b,"pass":a==b})
    mask=4 if mode==2 else 2
    product=0 if mode==0 else 0x1240
    sr=0x26 if mode==0 else 0x24
    ck("mode",v[123],mode);ck("real MUL r1:r0",before[0]+256*before[1],product)
    ck("r18 sentinel",before[18],0x3c);ck("SREG before SEI",r["sreg_before"],sr)
    ck("all 32 registers restored",after,before)
    ck("SP restored",r["sp_after"],r["sp_before"]);ck("SREG after RETI",r["sreg_after"],sr|128)
    ck("ISR count",r["count"],1);ck("all compare/overflow pending",r["flags_before"]&7,7)
    ck("selected flag cleared",r["flags_after"]&7,7^mask);ck("selected mask before",r["mask_before"],mask);ck("selected mask after",r["mask_after"],mask)
    ck("timer stopped",r["cnt_after"],r["cnt_before"])
    ck("SRAM stack address",0x100<=r["sp_body"]<r["sp_before"]<=0x8ff,True)
    ck("ISR body I",r["sreg_body"]&128,0)
    if mode!=2:
        ck("entry register file",entry,before);ck("hardware push two bytes",r["sp_before"]-r["sp_entry"],2)
        ck("entry SREG I cleared",r["sreg_entry"],sr)
        ck("body stack depth",r["sp_before"]-r["sp_body"],6)
        ck("r1 cleared in prologue",r["body_r1"],0);ck("r18 changed in body",r["body_r18"],0)
        ck("SREG after CLR",r["sreg_body"],0x22)
        pc=build["resume_word"];r["stack_pc_word"]=(r["frame"][4]<<8)|r["frame"][5];r["expected_pc_word"]=pc
        ck("actual frame SP+1..6",r["frame"],[before[18],sr,before[0],before[1],pc>>8,pc&255])
    else:
        ck("C entry/frame not sampled",v[32:64]+v[98:100]+[v[105]]+v[108:114]+v[115:117],[255]*43)
        ck("C stack at instrumented point includes hardware frame",r["sp_before"]-r["sp_body"]>=2,True)
    r["status"]="PASS" if all(c["pass"] for c in r["checks"]) else "FAIL"
    return r

def read_wave(path,layout):
    s,m=MAPS[layout];prev=None;last=-1;starts=[];ends=[];marks=[];samples=[]
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        rows=csv.reader(f);need(next(rows)==["Time [s]"]+["Channel "+str(n) for n in range(8)],"CSV header")
        for row in rows:
            need(len(row)==9,"CSV width");q=Decimal(row[0])*RATE
            need(q.is_finite() and q==q.to_integral_value(),"Sample grid")
            t=int(q);v=list(map(int,row[1:]));need(t>=last and all(x in (0,1) for x in v),"CSV row")
            state=(v[s],v[m])
            if prev is None:need(t==0 and state==(0,0),"Initial ISR/MARK not low");samples.append([t,*state])
            elif state!=prev:
                samples.append([t,*state])
                if state[1]!=prev[1]:marks.append([t,state[1]])
                if state[0]>prev[0]:starts.append(t)
                if state[0]<prev[0]:ends.append(t)
            prev=state;last=t
    need(prev==(0,0) and last>0 and [x[1] for x in marks]==[1,0] and len(starts)==len(ends)==1,"Incomplete or wrong pulse count")
    a,b=starts[0],ends[0]
    need(marks[0][0]<a<b<marks[1][0],"ISR outside MARK")
    return dict(origin="PHYSICAL_CSV",status="PASS",layout=layout,channels={"ISR":s,"MARK":m},marks=marks,pulse=[a,b],width_us=(b-a)/2,rows=samples,duration_s=last/RATE)

def self_test():
    build={"resume_word":0x123}
    v=[255]*124;v[:32]=list(range(32));v[0]=0x40;v[1]=0x12;v[18]=0x3c;v[32:64]=v[:32];v[64:96]=v[:32]
    v[96:124]=[0,8,254,7,250,7,0,8,0x24,0x24,0x22,0xa4,0x3c,0x24,0x40,0x12,1,0x23,1,0,0,7,5,2,2,26,26,1]
    need(decode_record(v,1,build)["status"]=="PASS","Synthetic ASM record")
    v[65]=0;need(decode_record(v,1,build)["status"]=="FAIL","Bad r1 accepted");v[65]=0x12
    v[32:64]=[255]*32;v[98:100]=[255,255];v[100:102]=[248,7];v[105]=255;v[108:114]=[255]*6;v[115:117]=[255,255];v[118]=3;v[119:121]=[4,4];v[123]=2
    need(decode_record(v,2,build)["status"]=="PASS","Synthetic GCC record")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)/"digital.csv"
        for layout,(s,m) in MAPS.items():
            def row(t,a,b):
                vals=[0]*8;vals[s]=a;vals[m]=b
                return [str(Decimal(t)/RATE),*vals]
            def write(rows):
                with p.open("w",newline="") as f:
                    w=csv.writer(f);w.writerow(["Time [s]"]+["Channel "+str(i) for i in range(8)]);w.writerows(rows)
            rows=[row(0,0,0),row(10,0,1),row(20,1,1),row(42,0,1),row(50,0,0),row(60,0,0)]
            write(rows);need(read_wave(p,layout)["width_us"]==11,"Synthetic wave")
            write(rows[:4])
            try:read_wave(p,layout)
            except RuntimeError:pass
            else:raise RuntimeError("Incomplete wave accepted")
    print("SELFTEST PASS (synthetic only)",flush=True)

def archive_run(modes,capture):
    global LAST
    need(MON.ser is not None,"Connect MCU")
    folder=ROOT/"runs"/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    report=dict(origin="HARDWARE",layout=LAYOUT,capture_requested=capture,source_revision=BUILD["source_revision"],cases=[],errors=[],build=BUILD)
    start=len(MON.log)
    for name in ("build-info.json",*BUILD["artifacts"]):shutil.copy2(ROOT/"firmware"/name,folder/name)
    def one(mode,manager=None,device=None,automation=None):
        d=folder/CASES[mode];d.mkdir()
        result={"mode":mode,"case":CASES[mode],"mcu_status":"NOT_RUN","physical_status":"NOT_RUN","errors":[]}
        begin=len(MON.log)
        def run():
            v=list(map(int,MON.request("PROBE "+str(mode)).split()))
            result["record"]=decode_record(v,mode,BUILD)
            result["mcu_status"]=result["record"]["status"]
        try:
            MON.request("STOP")
            if manager is None:run()
            else:
                cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=RATE)
                timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=3))
                with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                    try:
                        time.sleep(.25);run()
                    except Exception as e:result["errors"].append(str(e))
                    finally:
                        if MON.ser:
                            try:MON.request("STOP")
                            except Exception as e:result["errors"].append("STOP: "+str(e))
                    cap.wait();cap.save_capture(filepath=str(d/"capture.sal"));cap.export_raw_data_csv(directory=str(d),digital_channels=list(range(8)))
                try:
                    result["wave"]=read_wave(d/"digital.csv",LAYOUT);result["physical_status"]="PASS"
                except Exception as e:result["physical_status"]="FAIL_OR_INCOMPLETE";result["errors"].append(str(e))
        except Exception as e:result["errors"].append(str(e))
        finally:
            result["commands"]=MON.log[begin:]
            result["artifacts"]={p.name:{"bytes":p.stat().st_size,"sha256":hashlib.sha256(p.read_bytes()).hexdigest()} for p in d.iterdir() if p.is_file()}
            (d/"report.json").write_text(json.dumps(result,indent=2),encoding="utf-8")
            report["cases"].append(result)
    try:
        if capture:
            from saleae import automation
            with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as manager:
                dev=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
                need(len(dev)==1,"Exactly one physical Logic device required")
                report["device_id"]=dev[0].device_id
                for mode in modes:
                    if not MON.ser:break
                    one(mode,manager,dev[0],automation)
        else:
            for mode in modes:
                if not MON.ser:break
                one(mode)
    except Exception as e:report["errors"].append(str(e))
    finally:
        if MON.ser:
            try:MON.request("STOP")
            except Exception as e:report["errors"].append("final STOP: "+str(e))
        report["commands"]=MON.log[start:]
        good=len(report["cases"])==len(modes) and not report["errors"] and all(r["mcu_status"]=="PASS" and not r["errors"] and (not capture or r["physical_status"]=="PASS") for r in report["cases"])
        report["status"]=("PASS_SELECTED_SCOPE" if capture else "MCU_PASS_NO_CAPTURE") if good else "INCOMPLETE_OR_FAIL"
        (folder/"summary.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
        z=folder.with_suffix(".zip")
        with zipfile.ZipFile(z,"w",compression=zipfile.ZIP_DEFLATED) as out:
            for p in sorted(folder.rglob("*")):
                if p.is_file():out.write(p,p.relative_to(folder))
        LAST=dict(archive=str(z),report=report)
        print(report["status"],"RESULT_ARCHIVE="+str(z),flush=True)
    return LAST

class Handler(BaseHTTPRequestHandler):
    def send(self,status,data,mime):
        self.send_response(status);self.send_header("Content-Type",mime);self.send_header("Content-Length",str(len(data)));self.send_header("Cache-Control","no-store");self.send_header("X-Content-Type-Options","nosniff");self.send_header("X-Frame-Options","DENY");self.end_headers();self.wfile.write(data)
    def js(self,obj,status=200):self.send(status,json.dumps(obj,ensure_ascii=False).encode(),"application/json; charset=utf-8")
    def do_GET(self):
        if self.headers.get("Host")!=HOST or self.path!="/":self.js({"error":"Rejected"},403);return
        self.send(200,(ROOT/"web/index.html").read_text(encoding="utf-8").replace("__SESSION_TOKEN__",TOKEN).encode(),"text/html; charset=utf-8")
    def do_POST(self):
        global LAYOUT
        if self.headers.get("Host")!=HOST or self.path!="/api" or self.headers.get("Origin")!=ORIGIN or self.headers.get("X-Lab-Token")!=TOKEN or self.headers.get("Content-Type")!="application/json":
            self.js({"error":"Rejected"},403);return
        try:
            n=int(self.headers.get("Content-Length","0"));need(0<n<=16384,"Invalid length")
            d=json.loads(self.rfile.read(n));need(isinstance(d,dict),"Expected object")
            op=d.get("op")
            if op=="status":r={"connected":MON.ser is not None,"layout":LAYOUT,"ports":[p.device for p in list_ports.comports()],"build":BUILD}
            elif op=="connect":MON.connect(d.get("port"));r=True
            elif op=="stop":MON.request("STOP");r=True
            elif op=="run":
                mode=d.get("mode");layout=d.get("layout");capture=d.get("capture")
                need(type(mode) is int and mode in (0,1,2,3) and layout in MAPS and type(capture) is bool,"Invalid run")
                LAYOUT=layout;r=archive_run(list(range(3)) if mode==3 else [mode],capture)
            else:raise ValueError("Unknown operation")
            self.js({"ok":True,"result":r})
        except Exception as e:self.js({"ok":False,"error":str(e)},400)

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--port");p.add_argument("--layout",choices=MAPS,default="legacy");p.add_argument("--open",action="store_true");p.add_argument("--batch",action="store_true");p.add_argument("--cases",nargs="+",type=int,choices=(0,1,2),default=[0,1,2]);p.add_argument("--self-test",action="store_true");a=p.parse_args()
    self_test()
    if a.self_test:raise SystemExit(0)
    BUILD=load_build();LAYOUT=a.layout
    import serial
    from serial.tools import list_ports
    server=None
    try:
        if a.port:MON.connect(a.port)
        if a.batch:
            need(MON.ser is not None,"--port required for batch")
            need(len(set(a.cases))==len(a.cases),"Duplicate cases")
            r=archive_run(a.cases,True)
            if r["report"]["status"]!="PASS_SELECTED_SCOPE":raise SystemExit(2)
        else:
            server=HTTPServer(("127.0.0.1",8768),Handler)
            print(ORIGIN,flush=True)
            if a.open:webbrowser.open(ORIGIN)
            server.serve_forever()
    except KeyboardInterrupt:pass
    finally:
        if MON.ser:
            try:MON.request("STOP")
            except Exception as e:print("STOP unconfirmed:",e)
        MON.close()
        if server:server.server_close()
