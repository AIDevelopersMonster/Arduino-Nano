"""NANO-04.4H extension: H6 W1C/repetition, H7 cross-timer priority.
Existing AVRTIRQ/1 v0.1.0; no firmware writes; no CAP loopback.
"""
import argparse, csv, datetime as dt, hashlib, importlib.util, json, time, uuid, zipfile
from pathlib import Path
from decimal import Decimal
import tempfile

RATE=2000000
MAPS={
    "legacy":{"strobe":2,"mark":3,"code":[5,None,1,0,7]},
    "full":{"strobe":5,"mark":6,"code":[0,1,2,3,4]},
}
SOURCE_VECTORS=[7,8,9,10,11,12,13,14,15,16,32,33,34,35,41,42,43,44]
EXPECTED_VECTORS=[
    [15,16], # H6-A: W1C selected A -> B, OVF
    [9,9], 
    [7,8,9,11,12,13,14,15,16,33,34,35,42,43,44],
]
CASES=["H6-W1C","H6-REPEAT","H7-PRIORITY15"]

def need(cond,msg):
    if not cond: raise RuntimeError(msg)

def check_wave(path,layout,expected):
    m=MAPS[layout]; s=m["strobe"]; k=m["mark"]
    mask=sum(1<<b for b,ch in enumerate(m["code"]) if ch is not None)
    projected=lambda v:sum(v[ch]<<b for b,ch in enumerate(m["code"]) if ch is not None)
    prev=None; start=None; marks=[]; pulses=[]; last=-1
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        rows=csv.reader(f)
        need(next(rows)==["Time [s]"]+["Channel "+str(n) for n in range(8)],"CSV header")
        for r in rows:
            need(len(r)==9,"CSV width")
            q=Decimal(r[0])*RATE
            need(q.is_finite() and q==q.to_integral_value(),"Off sample grid")
            t=int(q);v=tuple(map(int,r[1:]))
            need(t>=last and all(x in (0,1) for x in v),"Invalid CSV")
            if prev is None:
                need(t==0 and not v[s] and not v[k],"Initial strobe/MARK")
            else:
                if v[k]!=prev[k]:marks.append([t,v[k]])
                if v[s] and not prev[s]:
                    need(v[k]==1,"Strobe outside MARK")
                    start=[t,projected(v)]
                elif v[s]:
                    need(start is not None and v[k] and projected(v)==start[1],"Unstable code/MARK during strobe")
                elif prev[s]:
                    need(start is not None and v[k] and t>start[0],"Bad strobe end")
                    pulses.append(dict(start_sample=start[0],end_sample=t,width_us=(t-start[0])/2,observed_code=start[1]))
                    start=None
            prev=v;last=t
    need(prev is not None and last>0 and start is None and not prev[k],"Incomplete physical capture")
    need([v for _,v in marks]==[1,0],"Expected one complete MARK window")
    need(len(pulses)==len(expected),"Physical pulse count")
    for p,vector in zip(pulses,expected):
        code=SOURCE_VECTORS.index(vector)+1
        need(marks[0][0]<p["start_sample"]<p["end_sample"]<marks[1][0],"Pulse outside MARK")
        need(p["observed_code"]==(code&mask),"Physical projected code mismatch for vector "+str(vector))
        p.update(expected_vector_from_uart=vector,expected_code=code,code_mask=mask)
    return dict(status="FULL_CODE_PASS" if mask==31 else "PARTIAL_CODE_PASS",
                layout=layout,code_mask=mask,marks=marks,pulses=pulses,duration_s=last/RATE)

def self_test():
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/"digital.csv"
        for layout in MAPS:
            m=MAPS[layout]
            def write(wrong=False,missing=False):
                def row(t,code=0,strobe=0,mark=0):
                    v=[0]*8;v[m["strobe"]]=strobe;v[m["mark"]]=mark
                    for b,ch in enumerate(m["code"]):
                        if ch is not None:v[ch]=(code>>b)&1
                    return [str(Decimal(t)/RATE),*v]
                with path.open("w",newline="") as f:
                    w=csv.writer(f);w.writerow(["Time [s]"]+["Channel "+str(n) for n in range(8)])
                    w.writerows([row(0),row(10,mark=1),row(20,0 if wrong else 9,1,1),row(42,mark=1)])
                    if not missing:w.writerow(row(50))
            write();a=check_wave(path,layout,[15]);need(a["pulses"][0]["width_us"]==11,"Width")
            for wrong,missing in [(True,False),(False,True)]:
                write(wrong,missing)
                try:check_wave(path,layout,[15])
                except RuntimeError:pass
                else:raise RuntimeError("Bad fixture accepted")
    print("SELFTEST PASS: synthetic full/legacy decoder and negative cases; NOT physical data",flush=True)

def load_server(path):
    spec=importlib.util.spec_from_file_location("accepted_timerirq",path)
    need(spec is not None and spec.loader is not None,"Cannot load accepted service")
    mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
    import serial
    from serial.tools import list_ports
    mod.serial=serial;mod.list_ports=list_ports
    need([s["vector"] for s in mod.SOURCES]==SOURCE_VECTORS,"Wrong accepted service source table")
    return mod

class Experiment:
    def __init__(self,mod,report):
        self.mod=mod;self.mon=mod.MON;self.r=report
    def cmd(self,command):return self.mon.request(command)
    def snap(self,label):
        data=self.mon.snapshot()
        self.r["snapshots"].append(dict(label=label,state=data))
        return data
    def check(self,label,actual,expected):
        ok=actual==expected
        self.r["checks"].append(dict(label=label,actual=actual,expected=expected,pass_=ok))
        need(ok,label+": expected "+str(expected)+" got "+str(actual))
    def flags(self,s,n):return s["timers"][n]["TIFR"]&7
    def mask(self,s,n):return s["timers"][n]["TIMSK"]
    def counts(self,s,vectors):
        self.check("ISR counts",s["counts"],[vectors.count(v) for v in SOURCE_VECTORS])
    def order(self,vectors):
        o=self.mod.order();self.r["orders"].append(o)
        self.check("IRQ order",o["vectors"],vectors);self.check("order overflow",o["overflow"],0)
    def cfg(self,n):
        top=255 if n in (0,2) else 65535
        self.cmd(f"CFG {n} {top-20} {top-15} {top-10}")
    def pending(self,s,n,flags,mask,i):
        self.check(f"Timer{n} TIFR bits0..2",self.flags(s,n),flags)
        self.check(f"Timer{n} TIMSK",self.mask(s,n),mask)
        self.check("SREG.I",s["I"],i)
    def w1c(self):
        n=0;self.cfg(n);self.cmd("MASK 0 7");self.cmd("RUN 0 3")
        s=self.snap("three pending");self.pending(s,n,7,7,0);self.counts(s,[])
        self.cmd("CLEAR 0 0")
        s=self.snap("write zero");self.pending(s,n,7,7,0)
        self.cmd("CLEAR 0 2")
        s=self.snap("W1C A only");self.pending(s,n,5,7,0);self.counts(s,[])
        self.cmd("GLOBAL 1")
        s=self.snap("service B/OVF");self.pending(s,n,0,7,1);self.counts(s,[15,16]);self.order([15,16])
    def repeat(self):
        n=2;self.cfg(n);self.cmd("MASK 2 1")
        # Each 100ms run advances approximately 1562 ticks at /1024,
        # i.e. more than six complete 8-bit wraps; exact wrap count not measured.
        self.cmd("RUN 2 100")
        s=self.snap("first long run CLI");self.pending(s,n,7,1,0);self.counts(s,[])
        self.cmd("RUN 2 100")
        s=self.snap("second long run CLI");self.pending(s,n,7,1,0);self.counts(s,[])
        self.cmd("MASK 2 0")
        s=self.snap("mask removed");self.pending(s,n,7,0,0)
        self.cmd("GLOBAL 1")
        s=self.snap("SEI with mask off");self.pending(s,n,7,0,1);self.counts(s,[])
        self.cmd("MASK 2 1")
        s=self.snap("one pending OVF serviced");self.pending(s,n,6,1,1);self.counts(s,[9]);self.order([9])
        self.cmd("GLOBAL 0");self.cmd("RUN 2 100")
        s=self.snap("new overflow");self.pending(s,n,7,1,0);self.counts(s,[9])
        self.cmd("GLOBAL 1")
        s=self.snap("second service");self.pending(s,n,6,1,1);self.counts(s,[9,9]);self.order([9,9])
    def priority(self):
        expected=EXPECTED_VECTORS[2]
        # All clocks stop after bounded RUN. Prepare sources in reverse timer order,
        # then enable interrupts only when all 15 requests are pending.
        for n in [4,3,0,1,2]:
            self.cfg(n);self.cmd(f"MASK {n} 7");self.cmd(f"RUN {n} 3")
        s=self.snap("15 pending under CLI");self.counts(s,[])
        for n in range(5):self.pending(s,n,7,7,0)
        before=[t["TCNT"] for t in s["timers"]]
        self.cmd("GLOBAL 1")
        s=self.snap("all serviced");self.counts(s,expected);self.order(expected)
        for n in range(5):self.pending(s,n,0,7,1)
        self.check("all counters stopped",[t["TCNT"] for t in s["timers"]],before)

def run_case(mod,manager,device,folder,layout,i,automation):
    folder.mkdir()
    r=dict(case=CASES[i],origin="REAL_MCU_AND_PHYSICAL_CAPTURE",mcu_status="NOT_RUN",
           physical_status="NOT_RUN",layout=layout,snapshots=[],orders=[],checks=[],errors=[])
    e=Experiment(mod,r);start=len(mod.MON.log)
    expected=EXPECTED_VECTORS[i]
    try:
        e.cmd("STOP");e.cmd("RESET")
        cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=RATE)
        # Separate timed capture per case, no paused sessions. All actions run
        # synchronously inside it. Use 8s to leave room for UART snapshot reads.
        timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=8))
        with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=timed) as cap:
            try:
                time.sleep(.25);e.cmd("MARK 1")
                [e.w1c,e.repeat,e.priority][i]()
                r["mcu_status"]="PASS"
            except Exception as exc:r["mcu_status"]="FAIL";r["errors"].append(str(exc))
            finally:
                if mod.MON.ser:
                    try:e.cmd("MARK 0");e.cmd("STOP")
                    except Exception as exc:r["errors"].append("cleanup: "+str(exc))
            cap.wait()
            cap.save_capture(filepath=str(folder/"capture.sal"))
            cap.export_raw_data_csv(directory=str(folder),digital_channels=list(range(8)))
        try:
            r["physical"]=check_wave(folder/"digital.csv",layout,expected)
            r["physical_status"]=r["physical"]["status"]
        except Exception as exc:r["physical_status"]="FAIL_OR_INCOMPLETE";r["errors"].append(str(exc))
    except Exception as exc:r["errors"].append(str(exc))
    finally:
        if mod.MON.ser:
            try:e.cmd("STOP")
            except Exception as exc:r["errors"].append("STOP: "+str(exc))
        r["commands"]=mod.MON.log[start:]
        r["artifacts"]={p.name:{"bytes":p.stat().st_size,"sha256":hashlib.sha256(p.read_bytes()).hexdigest()} for p in folder.iterdir() if p.is_file()}
        (folder/"report.json").write_text(json.dumps(r,indent=2),encoding="utf-8")
    print(CASES[i],r["mcu_status"],r["physical_status"],flush=True)
    return r

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--service",type=Path);p.add_argument("--port",default="COM4")
    p.add_argument("--layout",choices=MAPS,default="legacy")
    p.add_argument("--output",type=Path);p.add_argument("--self-test",action="store_true")
    a=p.parse_args()
    self_test()
    if a.self_test:return
    need(a.service and a.output,"--service and --output required")
    mod=load_server(a.service)
    from saleae import automation
    folder=a.output.resolve()/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    summary=dict(origin="HARDWARE",layout=a.layout,port=a.port,source_service_sha256=hashlib.sha256(a.service.read_bytes()).hexdigest(),cases=[],errors=[])
    try:
        mod.MON.connect(a.port)
        summary["preflight"]=mod.MON.log[:]
        with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as manager:
            devs=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
            need(len(devs)==1,"Exactly one physical Logic device required")
            summary["device_id"]=devs[0].device_id
            for i,name in enumerate(CASES):
                if not mod.MON.ser:break
                r=run_case(mod,manager,devs[0],folder/name,a.layout,i,automation)
                summary["cases"].append(dict(case=name,mcu_status=r["mcu_status"],physical_status=r["physical_status"],checks=len(r["checks"]),errors=r["errors"]))
    except Exception as exc:summary["errors"].append(str(exc))
    finally:
        if mod.MON.ser:
            try:mod.MON.request("STOP")
            except Exception as exc:summary["errors"].append("final STOP: "+str(exc))
        mod.MON.close()
        summary["mcu_pass"]=len(summary["cases"])==3 and all(c["mcu_status"]=="PASS" for c in summary["cases"])
        summary["physical_pass"]=len(summary["cases"])==3 and all(c["physical_status"] in ("FULL_CODE_PASS","PARTIAL_CODE_PASS") for c in summary["cases"])
        summary["status"]="PASS_SELECTED_SCOPE" if summary["mcu_pass"] and summary["physical_pass"] and not summary["errors"] and not any(c["errors"] for c in summary["cases"]) else "INCOMPLETE_OR_FAIL"
        (folder/"summary.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")
        archive=folder.with_suffix(".zip")
        with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED) as z:
            for path in sorted(folder.rglob("*")):
                if path.is_file():z.write(path,path.relative_to(folder))
        print(summary["status"],flush=True)
        print("RESULT_ARCHIVE="+str(archive),flush=True)
    if summary["status"]!="PASS_SELECTED_SCOPE":raise SystemExit(2)

if __name__=="__main__":main()
