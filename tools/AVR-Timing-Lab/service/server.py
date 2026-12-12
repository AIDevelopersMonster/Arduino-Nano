"""KONTAKTS Timing Lab. Physical results only; one instrument owner."""
import argparse,csv,datetime as dt,hashlib,json,re,secrets,time,uuid,webbrowser,zipfile,tempfile,shutil
from pathlib import Path
from http.server import HTTPServer,BaseHTTPRequestHandler
from decimal import Decimal
ROOT=Path(__file__).resolve().parents[1]
HOST="127.0.0.1:8769"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
RATE=2000000
MAPS={"legacy":(2,3),"full":(5,6)}
CASES=["H1_ASM_1024","H2_GCC_1024","H3_ASM_1001","H4_ASM_512","H4_ASM_256","H5_ASM_64"]
PERIODS=[1024,1024,1001,512,256,64]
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
            if self.request("INFO")!="AVRTIME/1 ATmega328PB 16000000" or self.request("VERSION")!="0.1.0":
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
    need(len(v)==14 and all(type(n) is int and 0<=n<=65535 for n in v),"Bad PROBE record")
    names="mode period irq_count tail flags1 flags3 mask counter ocrA ocrB pins tccr1a tccr1b tccr3b".split()
    r=dict(zip(names,v))
    period=PERIODS[mode]; mask=4 if mode==1 else 2
    profile=build["profiles"]["GCC" if mode==1 else "ASM"]
    r.update(origin="MCU_INSTRUMENTED",case=CASES[mode],window_ticks=65536+r["tail"],
             selected_pending=int(bool(r["flags1"]&mask)),checks=[])
    def ck(name,a,b):r["checks"].append({"name":name,"actual":a,"expected":b,"pass":a==b})
    ck("mode",r["mode"],mode);ck("period",r["period"],period)
    ck("OCR1A/OCR1B",[r["ocrA"],r["ocrB"]],[period-1]*2)
    ck("selected interrupt mask",r["mask"],mask)
    ck("TOV3 set",r["flags3"]&1,1)
    ck("bounded tail",r["tail"]<2048,True)
    ck("Timer1 counter in CTC range",0<=r["counter"]<period,True)
    ck("D10 low, no other pin bits",r["pins"] in (0,2),True)
    ck("OC1A toggle, Timer1/3 stopped",[r["tccr1a"],r["tccr1b"],r["tccr3b"]],[64,8,0])
    ck("bounded nonzero count",0<r["irq_count"]<=r["window_ticks"]//period+2,True)
    busy=r["irq_count"]*profile["full_irq_cycles"]
    ck("IRQ busy cycles <= Timer3 window",busy<=r["window_ticks"],True)
    r["profile"]=profile
    r["estimated_irq_load_percent"]=100*busy/r["window_ticks"]
    r["demand_percent"]=100*profile["full_irq_cycles"]/period
    r["status"]="PASS" if all(c["pass"] for c in r["checks"]) else "FAIL"
    return r

def stats(values):
    return dict(count=len(values),min=min(values),max=max(values),mean=sum(values)/len(values),jitter_pp=max(values)-min(values)) if values else None

def read_wave(path,layout,record,rate):
    s,m=MAPS[layout];prev=None;last=-1;starts=[];ends=[];edges=[];rowsout=[]
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        rows=csv.reader(f)
        need(next(rows)==["Time [s]"]+["Channel "+str(n) for n in range(8)],"CSV header")
        for row in rows:
            need(len(row)==9,"CSV width");q=Decimal(row[0])*rate
            need(q.is_finite(),"Invalid sample timestamp")
            t=int(q.to_integral_value());need(abs(q-t)<=Decimal("0.15"),"Sample grid")
            v=list(map(int,row[1:]));need(t>=last and all(x in (0,1) for x in v),"CSV row")
            state=(v[s],v[m])
            if prev is None:need(t==0 and state==(0,0),"Initial OC1A/ISR not low");rowsout.append([t,*state])
            elif state!=prev:
                need(t>last,"Contradictory samples")
                rowsout.append([t,*state])
                if state[0]!=prev[0]:edges.append(t)
                if state[1]>prev[1]:starts.append(t)
                if state[1]<prev[1]:ends.append(t)
            prev=state;last=t
    need(last>0 and prev is not None and prev[1]==0,"Incomplete capture or ISR marker high")
    need(prev[0]==int(bool(record["pins"]&2)),"OC1A end level differs from MCU")
    need(len(edges)>=2 and len(starts)==len(ends)==record["irq_count"],"Physical ISR pulse count differs from MCU")
    need(all(a<b and (i==0 or ends[i-1]<a) for i,(a,b) in enumerate(zip(starts,ends))),"Invalid pulse sequence")
    scale=1e6/rate
    widths=[(b-a)*scale for a,b in zip(starts,ends)]
    intervals=[(b-a)*scale for a,b in zip(edges,edges[1:])]
    period_us=record["period"]/16
    expected_width=record["profile"]["marker_high_cycles"]/16
    # Tolerance covers a sample interval and a conservative nominal clock band;
    # neither is calibration, and this is not a pass of exact latency/jitter.
    need(all(abs(x-period_us)<=scale*1.1+period_us*.01 for x in intervals),"OC1A edge spacing")
    need(all(abs(x-expected_width)<=scale*1.1+expected_width*.01 for x in widths),"ISR marker width vs listing")
    need(abs(len(edges)-record["window_ticks"]//record["period"])<=2,"Reference count vs bounded window")
    merged=len(edges)-record["irq_count"]-record["selected_pending"]
    need(merged>=0,"Negative event balance")
    latencies=[]
    overload=record["mode"]==5
    if not overload:
        need(merged==0,"Unexpected coalesced events")
        for i,(a,b) in enumerate(zip(starts,ends)):
            need(edges[i]<=a<b and (i+1==len(edges) or b<=edges[i+1]),"Ambiguous event/ISR pairing")
            latencies.append((a-edges[i])*scale)
    else:
        need(merged>0,"Overload did not coalesce events")
    return dict(origin="PHYSICAL_CSV",status="PASS_SELECTED_WAVEFORM",layout=layout,channels={"OC1A":s,"ISR":m},
                sample_rate=rate,sample_step_us=scale,reference_events=len(edges),completed=record["irq_count"],
                pending=record["selected_pending"],coalesced_inferred=merged,
                period_us=stats(intervals),marker_width_us=stats(widths),marker_width_expected_us=expected_width,
                event_to_marker_us=stats(latencies),latency_pairing="NOT_IDENTIFIED_OVERLOAD" if overload else "ORDERED_NO_LOSS",
                marker_delay_from_accept_expected_cycles=record["profile"]["marker_delay_from_accept_cycles"],
                warning="Quantized pin-to-pin interval, not exact CPU-entry latency. Clock and channel skew uncalibrated.",
                edge_ticks=edges,marker_rise_ticks=starts,marker_fall_ticks=ends,rows=rowsout,duration_s=last/rate)

def self_test():
    build={"profiles":{"ASM":{"full_irq_cycles":167,"marker_high_cycles":140,"marker_delay_from_accept_cycles":16},
                       "GCC":{"full_irq_cycles":170,"marker_high_cycles":140,"marker_delay_from_accept_cycles":19}}}
    # 64 reference events at period 1024, 64 complete IRQs, 4.096 ms window.
    v=[0,1024,64,32,0,1,2,10,1023,1023,0,64,8,0]
    rec=decode_record(v,0,build);need(rec["status"]=="PASS","Synthetic record")
    bad=v[:];bad[11]=0;need(decode_record(bad,0,build)["status"]=="FAIL","Bad config accepted")
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/"digital.csv"
        def make(layout,edges,starts,ends,truncate=False):
            s,m=MAPS[layout]; changes={}
            for t in edges:changes.setdefault(t,[]).append(s)
            for t in starts+ends:changes.setdefault(t,[]).append(m)
            vals=[0]*8
            with path.open("w",newline="") as f:
                w=csv.writer(f);w.writerow(["Time [s]"]+["Channel "+str(i) for i in range(8)])
                w.writerow(["0",*vals])
                for t,pins in sorted(changes.items()):
                    for p in pins:vals[p]^=1
                    if truncate and t==max(ends):continue
                    w.writerow([str(Decimal(t)/2000000),*vals])
                if not truncate:w.writerow([str(Decimal(max(changes)+100)/2000000),*vals])
        for layout in MAPS:
            edges=[100+128*i for i in range(64)]
            starts=[t+2 for t in edges];ends=[t+17 for t in starts]
            make(layout,edges,starts,ends)
            a=read_wave(path,layout,rec,2000000)
            need(a["coalesced_inferred"]==0 and a["event_to_marker_us"]["mean"]==1,"Synthetic ordinary wave")
            make(layout,edges,starts,ends,True)
            try:read_wave(path,layout,rec,2000000)
            except RuntimeError:pass
            else:raise RuntimeError("Truncated capture accepted")
        # Overload: 1024 event edges, 384 complete marker pulses, pending=1.
        # Test parser and balance, not a simulator of the physical scheduler.
        ov=decode_record([5,64,384,100,2,1,2,8,63,63,0,64,8,0],5,build)
        need(ov["status"]=="PASS","Synthetic overload record")
        edges=[100+8*i for i in range(1024)]
        starts=[102+21*i for i in range(384)];ends=[t+17 for t in starts]
        make("legacy",edges,starts,ends)
        a=read_wave(path,"legacy",ov,2000000)
        need(a["coalesced_inferred"]==639 and a["event_to_marker_us"] is None,"Synthetic overload balance")
    print("SELFTEST PASS (synthetic only)",flush=True)

def archive_run(modes,capture):
    global LAST
    need(MON.ser is not None,"Connect MCU")
    folder=ROOT/"runs"/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    report=dict(origin="HARDWARE_CANDIDATE",layout=LAYOUT,capture_requested=capture,sample_rate=RATE,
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
            MON.request("STOP") # initial OC1A low BEFORE capture, never during it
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
                        result["wave"]=read_wave(d/"digital.csv",LAYOUT,result["record"],RATE)
                        result["physical_status"]="PASS"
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
        if MON.ser:
            try:MON.request("STOP")
            except Exception as e:report["errors"].append("final STOP: "+str(e))
        report["commands"]=MON.log[start:]
        good=len(report["cases"])==len(modes) and not report["errors"] and all(r["mcu_status"]=="PASS" and not r["errors"] and (not capture or r["physical_status"]=="PASS") for r in report["cases"])
        report["status"]=("PASS_SELECTED_WAVEFORM" if capture else "MCU_PASS_NO_CAPTURE") if good else "INCOMPLETE_OR_FAIL"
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
                need(type(mode) is int and mode in range(7) and layout in MAPS and type(capture) is bool,"Invalid run")
                LAYOUT=layout;r=archive_run(list(range(6)) if mode==6 else [mode],capture)
            else:raise ValueError("Unknown operation")
            self.js({"ok":True,"result":r})
        except Exception as e:self.js({"ok":False,"error":str(e)},400)

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--port");p.add_argument("--layout",choices=MAPS,default="legacy");p.add_argument("--open",action="store_true");p.add_argument("--batch",action="store_true");p.add_argument("--cases",nargs="+",type=int,choices=range(6),default=list(range(6)));p.add_argument("--self-test",action="store_true");p.add_argument("--rate",type=int,default=2000000);a=p.parse_args()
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
            if r["report"]["status"]!="PASS_SELECTED_WAVEFORM":raise SystemExit(2)
        else:
            server=HTTPServer(("127.0.0.1",8769),Handler)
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
