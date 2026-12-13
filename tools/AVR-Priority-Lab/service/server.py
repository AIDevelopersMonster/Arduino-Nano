"""NANO-04.7H. Real MCU trace + physical GPIO marker order; not cycle metrology."""
import argparse,csv,datetime as dt,hashlib,json,re,secrets,time,uuid,webbrowser,zipfile,tempfile,shutil
from pathlib import Path
from http.server import HTTPServer,BaseHTTPRequestHandler
from decimal import Decimal
ROOT=Path(__file__).resolve().parents[1]
HOST="127.0.0.1:8770"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
RATE=2000000
MAPS={"legacy":(2,3),"full":(5,6)}
CASES=["H1_PENDING_ABC","H2_NO_PREEMPT","H3_HIGH_NESTED","H4_LOW_NESTED","H6A_MASKED_FLAG","H6B_W1C","H7_SEI_RETI"]
# (source, phase, depth), phase 1=enter, 2=leave.
EXPECTED=[
 [(1,1,1),(1,2,1),(2,1,1),(2,2,1),(3,1,1),(3,2,1)],
 [(2,1,1),(2,2,1),(1,1,1),(1,2,1)],
 [(2,1,1),(1,1,2),(1,2,2),(2,2,1)],
 [(1,1,1),(2,1,2),(2,2,2),(1,2,1)],
 [(1,1,1),(1,2,1)],[],
 [(1,1,1),(1,2,1),(2,1,1),(2,2,1)]
]
EXPECTED_FLAGS=[[6,6,4,4,0,0],[0,1,0,0],[0,0,0,0],[0,0,0,0],[0,0],[],[2,2,0,0]]
def decode_record(v,mode,build=None):
    need(type(mode) is int and mode in range(7),"Mode range")
    need(len(v)>=14 and all(type(n) is int and 0<=n<=65535 for n in v),"Invalid PROBE record")
    names="mode pre pre_mask armed end_flags end_masks count peak fault tail end_i end_pins end_gpior tov".split()
    r=dict(zip(names,v[:14]));n=r["count"]
    need(n<=8 and len(v)==14+6*n,"Bad journal length")
    entries=[dict(zip("source phase depth sp flags gpior".split(),v[14+i*6:20+i*6])) for i in range(n)]
    r.update(origin="MCU_INSTRUMENTED",case=CASES[mode],journal=entries,window_ticks=65536+r["tail"],checks=[])
    def ck(name,a,b):r["checks"].append({"name":name,"actual":a,"expected":b,"pass":a==b})
    ck("mode",r["mode"],mode)
    ck("flags before enable",r["pre"],[7,0,0,0,1,1,3][mode])
    ck("initial masks",r["pre_mask"],0)
    ck("flags after arming",r["armed"],[7,0,0,0,1,0,3][mode])
    ck("final flags",r["end_flags"],0)
    ck("final masks",r["end_masks"],1 if mode==5 else 0)
    ck("fault",r["fault"],0);ck("timer3 overflow",r["tov"],1)
    ck("bounded tail",r["tail"]<512,True)
    ck("I and GPIO low",[r["end_i"],r["end_pins"]],[0,0])
    ck("expected event order",[(x["source"],x["phase"],x["depth"]) for x in entries],EXPECTED[mode])
    ck("flag observations",[x["flags"] for x in entries],EXPECTED_FLAGS[mode])
    ck("depth",r["peak"],max((x[2] for x in EXPECTED[mode]),default=0))
    ck("GPIOR0 final",r["end_gpior"],3 if mode==6 else 0)
    ck("GPIOR0 journal",[x["gpior"] for x in entries],[1,1,3,3] if mode==6 else [0]*n)
    stack=[];valid=True
    for x in entries:
        s=x["sp"]
        valid &= 0x100<=s<=0x8ff
        if x["phase"]==1:
            valid &= x["depth"]==len(stack)+1 and (not stack or s<stack[-1]["sp"])
            stack.append(x)
        elif x["phase"]==2:
            if not stack:valid=False;continue
            y=stack.pop()
            valid &= (x["source"],x["depth"],s)==(y["source"],y["depth"],y["sp"])
        else:valid=False
    ck("SP paired / deeper stack",bool(valid and not stack),True)
    r["status"]="PASS" if all(x["pass"] for x in r["checks"]) else "FAIL"
    return r
def expected_edges(mode):
    return [("A" if s==1 else "B")+"+" if p==1 else ("A" if s==1 else "B")+"-"
            for s,p,d in EXPECTED[mode] if s in (1,2)]
def read_wave(path,layout,mode,rate):
    a,b=MAPS[layout]
    last=None;first=None;prev=None;edges=[];rows=0
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        reader=csv.reader(f)
        need(next(reader)==["Time [s]"]+["Channel "+str(i) for i in range(8)],"CSV header")
        for row in reader:
            need(len(row)==9 and all(x in ("0","1") for x in row[1:]),"CSV row")
            t=Decimal(row[0]);need(t.is_finite() and (last is None or t>last),"CSV timestamp order")
            pins=(int(row[a+1]),int(row[b+1]))
            if prev is None:
                first=t
                need(t==0 and pins==(0,0),"Capture starts high or not at t=0; preserve and inspect, no automatic trimming")
            else:
                changed=[i for i in (0,1) if pins[i]!=prev[i]]
                need(len(changed)<=1,"Coincident marker changes unresolved")
                if changed:
                    i=changed[0];edges.append({"edge":"AB"[i]+("+" if pins[i] else "-"),"seconds":str(t)})
            prev=pins;last=t;rows+=1
    need(rows>0 and prev==(0,0),"Capture missing or ends high")
    need(first==0 and last>=Decimal("2.5"),"Incomplete timed capture; no quiet-capture acceptance")
    need([x["edge"] for x in edges]==expected_edges(mode),"GPIO edge order differs from expected")
    return {"origin":"LOGIC2_DIGITAL_CSV","rows":rows,"sample_rate":rate,
            "marker_edges":edges,"edge_order":[x["edge"] for x in edges],
            "quiet_capture":mode==5,"note":"Marker order only. No absolute cycle or latency claim. Quiet capture requires completed SAL."}
def self_test():
    passed=0
    def example(mode):
        seq=EXPECTED[mode];pre=[7,0,0,0,1,1,3][mode]
        v=[mode,pre,0,[7,0,0,0,1,0,3][mode],0,int(mode==5),len(seq),
           max((x[2] for x in seq),default=0),0,4,0,0,3 if mode==6 else 0,1]
        for j,(s,p,d) in enumerate(seq):
            v += [s,p,d,0x880-16*d,EXPECTED_FLAGS[mode][j],([1,1,3,3][j] if mode==6 else 0)]
        return v
    for mode in range(7):
        v=example(mode);need(decode_record(v,mode)["status"]=="PASS","Synthetic record "+str(mode));passed+=1
        bad=v.copy();bad[8]=1;need(decode_record(bad,mode)["status"]=="FAIL","Reject fault");passed+=1
        if v[6]:
            bad=v.copy();bad[17]=0;need(decode_record(bad,mode)["status"]=="FAIL","Reject SP");passed+=1
    bad=example(3);bad[14]=3;need(decode_record(bad,3)["status"]=="FAIL","Reject source");passed+=1
    bad=example(6);bad[19]=3;need(decode_record(bad,6)["status"]=="FAIL","Reject H7 ordering");passed+=1
    def reject(f):
        try:f()
        except (RuntimeError,ValueError,StopIteration):return
        raise RuntimeError("Invalid input accepted")
    reject(lambda:decode_record(example(3)[:-1],3));passed+=1
    with tempfile.TemporaryDirectory() as td:
        path=Path(td)/"digital.csv"
        for mode in range(7):
            pins=[0]*8
            rows=[["Time [s]"]+["Channel "+str(i) for i in range(8)],["0"]+pins.copy()]
            for i,e in enumerate(expected_edges(mode),1):
                pins[2 if e[0]=="A" else 3]=int(e[1]=="+")
                rows.append([str(Decimal(i)/1000)]+pins.copy())
            rows.append(["3"]+pins.copy())
            with path.open("w",encoding="ascii",newline="") as f:csv.writer(f).writerows(rows)
            need(read_wave(path,"legacy",mode,2000000)["edge_order"]==expected_edges(mode),"Synthetic CSV");passed+=1
        reject(lambda:read_wave(path,"legacy",3,2000000));passed+=1
        path.write_text("Time [s],"+",".join("Channel "+str(i) for i in range(8))+"\n0,0,0,1,0,0,0,0,0\n",encoding="ascii")
        reject(lambda:read_wave(path,"legacy",5,2000000));passed+=1
        path.write_text("Time [s],"+",".join("Channel "+str(i) for i in range(8))+"\n0,0,0,0,0,0,0,0,0\n",encoding="ascii")
        reject(lambda:read_wave(path,"legacy",5,2000000));passed+=1
    print(f"HOST SELF TESTS PASS {passed}/{passed} (synthetic only)",flush=True)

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
            if self.request("INFO")!="AVRPRIO/1 ATmega328PB 16000000" or self.request("VERSION")!="0.1.0":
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
        buf=bytearray()
        try:
            self.ser.write((seq+" "+cmd+"\n").encode("ascii"));self.ser.flush()
            end=time.monotonic()+3
            while time.monotonic()<end:
                b=self.ser.read(1)
                if not b:continue
                if b!=b"\n":
                    buf.extend(b)
                    if len(buf)>2048:raise RuntimeError("Reply too long")
                    continue
                reply=buf.decode("ascii").strip();self.log.append({"rx":reply,"rx_hex":(buf+b"\n").hex()})
                parts=reply.split(" ",2)
                if len(parts)<2 or parts[0]!=seq:raise RuntimeError("Sequence mismatch")
                if parts[1]=="ERR":raise ValueError(reply)
                if parts[1]!="OK":raise RuntimeError("Invalid reply")
                return parts[2] if len(parts)>2 else ""
            raise TimeoutError("No matching reply")
        except (serial.SerialException,TimeoutError,UnicodeError,RuntimeError) as e:
            self.log.append({"transport_error":str(e),"received_partial_hex":buf.hex()})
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
    need(b.get("status")=="BUILD_GATE_PASS_REVIEW_REQUIRED","Build not accepted by gate")
    need((ROOT/"SOURCE_REVISION.txt").read_text(encoding="ascii").strip()==b["source_revision"],"Revision mismatch")
    return b


def archive_run(modes,capture):
    global LAST
    need(MON.ser is not None,"Connect MCU")
    folder=ROOT/"runs"/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    report=dict(origin="HARDWARE_IRQ_ORDER",layout=LAYOUT,capture_requested=capture,sample_rate=RATE,
                source_revision=BUILD["source_revision"],cases=[],errors=[],build=BUILD)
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
            MON.request("STOP") # both GPIO markers low before capture
            if manager is None:run()
            else:
                cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=RATE)
                timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=3))
                with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                    try:
                        time.sleep(.25);run()
                    except Exception as e:result["errors"].append(str(e))
                    cap.wait();cap.save_capture(filepath=str(d/"capture.sal"))
                    cap.export_raw_data_csv(directory=str(d),digital_channels=list(range(8)))
                if result.get("record") and result["mcu_status"]=="PASS":
                    try:
                        result["wave"]=read_wave(d/"digital.csv",LAYOUT,mode,RATE)
                        result["physical_status"]="QUIET_CAPTURE" if mode==5 else "PASS"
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
                    if report["cases"][-1]["errors"] or report["cases"][-1]["mcu_status"]!="PASS":break
        else:
            for mode in modes:
                if not MON.ser:break
                one(mode)
                if report["cases"][-1]["errors"] or report["cases"][-1]["mcu_status"]!="PASS":break
    except Exception as e:report["errors"].append(str(e))
    finally:
        if MON.ser and not report["errors"] and not any(x["errors"] for x in report["cases"]):
            try:MON.request("STOP")
            except Exception as e:report["errors"].append("final STOP: "+str(e))
        report["commands"]=MON.log[start:]
        good=len(report["cases"])==len(modes) and not report["errors"] and all(r["mcu_status"]=="PASS" and not r["errors"] and (not capture or r["physical_status"] in ("PASS","QUIET_CAPTURE")) for r in report["cases"])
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
                need(type(mode) is int and mode in range(8) and layout in MAPS and type(capture) is bool,"Invalid run")
                LAYOUT=layout;r=archive_run(list(range(7)) if mode==7 else [mode],capture)
            else:raise ValueError("Unknown operation")
            self.js({"ok":True,"result":r})
        except Exception as e:self.js({"ok":False,"error":str(e)},400)

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--port");p.add_argument("--layout",choices=MAPS,default="legacy");p.add_argument("--open",action="store_true");p.add_argument("--batch",action="store_true");p.add_argument("--cases",nargs="+",type=int,choices=range(7),default=list(range(7)));p.add_argument("--self-test",action="store_true");p.add_argument("--rate",type=int,default=2000000);a=p.parse_args()
    self_test()
    if a.self_test:raise SystemExit(0)
    need(2000000<=a.rate<=100000000,"Sample rate range");RATE=a.rate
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
            server=HTTPServer(("127.0.0.1",8770),Handler)
            print(ORIGIN,flush=True)
            if a.open:webbrowser.open(ORIGIN)
            server.serve_forever()
    except KeyboardInterrupt:pass
    finally:
        MON.close()
        if server:server.server_close()
