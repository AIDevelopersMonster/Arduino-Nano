#!/usr/bin/env python3
"""NANO-04.2 P9-P14. Reuse running AVRIRQ/1 HTTP host; no serial open or flash.
Logic 2 API captures marked phases; SNAP and independent CSV checks determine PASS.
"""
import argparse
import csv
import datetime as dt
from decimal import Decimal
import hashlib
import json
from pathlib import Path
import re
import shutil
import tempfile
import time
import urllib.error
import urllib.request
import uuid
import zipfile

URL = "http://127.0.0.1:8766"
MONITOR_SOURCE = "0fa918d109d334ca4567c541007e9633cc13b7b4"
OPENER = urllib.request.build_opener(urllib.request.ProxyHandler({}))
FIELDS = "I EICRA EIMSK EIFR PIND count0 count1 remaining0 remaining1 capped DDRD DDRB".split()
RATE, BUDGET, HALF, DURATION = 2000000, 100, 1000, 8.0
GEN, PIN, ISR = (0, 4), (6, 5), (2, 3)
CASES = ("P9", "P10", "P11", "P12", "P13", "P14")


def need(ok, message):
    if not ok:
        raise RuntimeError(message)


def utc():
    return dt.datetime.now(dt.timezone.utc).isoformat()


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def phase(name, commands, i, mask, flags, c0, c1, burst=None, order=()):
    return dict(name=name, commands=list(commands), expected=dict(
        I=i, EICRA=15, EIMSK=mask, EIFR=flags, count0=c0, count1=c1,
        remaining0=BUDGET-c0, remaining1=BUDGET-c1, capped=0),
        burst=burst, irq_order=list(order))


def burst(n, count):
    return f"BURST {n} {count} {HALF}"


def plan(case):
    if case == "P9":
        return 1, 0, [
            phase("masked_event", [burst(0, 1)], 1, 0, 1, 0, 0, (0, 1)),
            phase("unmask", ["MASK 0 1"], 1, 1, 0, 1, 0, order=[0])]
    if case in ("P10", "P11"):
        count = 1 if case == "P10" else 10
        return 0, 1, [
            phase("global_disabled_events", [burst(0, count)], 0, 1, 1, 0, 0, (0, count)),
            phase("sei", ["GLOBAL 1"], 1, 1, 0, 1, 0, order=[0])]
    if case == "P12":
        return 0, 3, [
            phase("pending_int0", [burst(0, 1)], 0, 3, 1, 0, 0, (0, 1)),
            phase("pending_both", [burst(1, 1)], 0, 3, 3, 0, 0, (1, 1)),
            phase("w1c_int0", ["CLEAR 1"], 0, 3, 2, 0, 0),
            phase("sei_only_int1", ["GLOBAL 1"], 1, 3, 0, 0, 1, order=[1]),
            phase("new_int0", [burst(0, 1)], 1, 3, 0, 1, 1, (0, 1), [0])]
    if case == "P13":
        return 1, 3, [
            phase("int0_three", [burst(0, 3)], 1, 3, 0, 3, 0, (0, 3), [0]*3),
            phase("int1_five", [burst(1, 5)], 1, 3, 0, 3, 5, (1, 5), [1]*5)]
    if case == "P14":
        return 0, 3, [
            phase("int1_first_pending", [burst(1, 1)], 0, 3, 2, 0, 0, (1, 1)),
            phase("int0_second_pending", [burst(0, 1)], 0, 3, 3, 0, 0, (0, 1)),
            phase("sei_priority", ["GLOBAL 1"], 1, 3, 0, 1, 1, order=[0, 1])]
    raise ValueError(case)


def state_checks(actual, expected):
    out = [dict(field=k, actual=actual.get(k), expected=v,
                passed=actual.get(k)==v) for k,v in expected.items()]
    for k,mask,value in [("PIND",12,12),("DDRD",0xCC,0xC0),("DDRB",0x0E,0x0E)]:
        a=actual.get(k)
        out.append(dict(field=k, mask=mask, actual=a, expected=value,
                        passed=type(a) is int and a&mask==value))
    return out


def read_edges(path):
    # Saleae API exports all 8 channels in the requested numeric order.
    edges = [[] for _ in range(8)]
    with Path(path).open(encoding="utf-8-sig", newline="") as f:
        rows=csv.reader(f)
        need(next(rows)==["Time [s]"]+[f"Channel {n}" for n in range(8)], "Unexpected CSV header")
        prev=None
        first=None
        last=-1
        for row in rows:
            need(len(row)==9, "Invalid CSV row")
            q=Decimal(row[0])*RATE
            need(q.is_finite() and q==q.to_integral_value(), "Timestamp off sample grid")
            t=int(q)
            values=tuple(map(int,row[1:]))
            need(t>=last and all(x in (0,1) for x in values), "Invalid CSV data")
            if prev is None:
                first=values
                need(t==0, "CSV must begin at zero")
            else:
                for n,(a,b) in enumerate(zip(prev,values)):
                    if a!=b:edges[n].append((t,b))
            prev=values;last=t
    need(first is not None and last>0, "Empty capture")
    for n in GEN+PIN:
        need(first[n]==prev[n]==1, f"CH{n} not idle HIGH")
    for n in ISR+(7,):
        need(first[n]==prev[n]==0, f"CH{n} not idle LOW")
    return edges,last


def intervals(e, initial):
    need(len(e)%2==0, "Unpaired transition")
    pairs=[]
    for a,b in zip(e[::2],e[1::2]):
        need(a[1]==1-initial and b[1]==initial and a[0]<b[0], "Invalid pulse")
        pairs.append((a[0],b[0]))
    return pairs


def analyse(path, phases):
    edges,last=read_edges(path)
    windows=intervals(edges[7],0)
    need(len(windows)==len(phases), "Wrong MARK window count")
    watched=GEN+PIN+ISR
    for ch in watched:
        need(all(sum(lo<t<hi for lo,hi in windows)==1 for t,_ in edges[ch]),
             f"CH{ch} transitions outside MARK")
    results=[]
    for p,(lo,hi) in zip(phases,windows):
        selected=lambda n:[(t,v) for t,v in edges[n] if lo<t<hi]
        name=p["name"]; actual_rises=[[],[]]
        for n in (0,1):
            count=p["burst"][1] if p["burst"] and p["burst"][0]==n else 0
            g,e=selected(GEN[n]),selected(PIN[n])
            need(len(g)==len(e)==2*count, name+" input/generator count")
            need(all(a[1]==b[1] and abs(a[0]-b[0])<=2 for a,b in zip(g,e)),
                 name+" input/generator correspondence")
            intervals(g,1)
            pulse=intervals(e,1)
            need(all(1900<=b-a<=2200 for a,b in pulse), name+" input LOW duration")
            actual_rises[n]=[b for a,b in pulse]
        markers=[]
        for n in (0,1):
            for a,b in intervals(selected(ISR[n]),0):
                need(16<=b-a<=30, name+" ISR marker width outside 8..15 us")
                markers.append((a,b,n))
        markers.sort()
        need([n for _,_,n in markers]==p["irq_order"], name+" ISR order/count")
        need(all(a[1]<=b[0] for a,b in zip(markers,markers[1:])), name+" overlapping ISR markers")
        delays=[]
        if p["burst"] and p["irq_order"]:
            n,count=p["burst"]
            need(len(markers)==count and all(x[2]==n for x in markers), name+" immediate ISR count")
            for t,(a,b,_) in zip(actual_rises[n],markers):
                need(0<=a-t<=40, name+" immediate ISR delay outside 0..20 us")
                delays.append((a-t)/2)
        results.append(dict(phase=name, mark_start_s=lo/RATE, mark_end_s=hi/RATE,
            input_rises=[len(x) for x in actual_rises],
            irq_order=[n for _,_,n in markers],
            markers=[dict(irq=n,start_s=a/RATE,end_s=b/RATE,width_us=(b-a)/2) for a,b,n in markers],
            immediate_delay_us=delays))
    return dict(status="PASS", capture_duration_s=last/RATE, phases=results,
                reserved_CH1_transitions=len(edges[1]))


class Run:
    def __init__(self, folder, cases):
        self.folder=folder
        self.token=None
        self.verified=False
        self.armed=False
        self.unknown=False
        self.data=dict(lab="NANO-04.2", origin="PHYSICAL_API_RUN", status="INCOMPLETE",
            started_utc=utc(), cases_requested=cases, expected_monitor_source=MONITOR_SOURCE,
            actual_monitor_source="API exposes identity/version, not source or HEX digest",
            sample_rate=RATE, capture_seconds=DURATION, events=[], captures=[], checks=[])
        self.save()

    def save(self):
        p=self.folder/"P9-P14-report.json"
        tmp=p.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.data,indent=2,ensure_ascii=False),encoding="utf-8")
        tmp.replace(p)

    def api(self, **args):
        e=dict(utc=utc(), request=args)
        self.data["events"].append(e);self.save()
        req=urllib.request.Request(URL+"/api",data=json.dumps(args).encode("utf-8"),
            headers={"Content-Type":"application/json","Origin":URL,"X-Lab-Token":self.token},
            method="POST")
        try:
            with OPENER.open(req,timeout=10) as f:
                obj=json.load(f)
            need(obj.get("ok") is True,"Host rejected request")
            e["response"]=obj["result"]
            return obj["result"]
        except urllib.error.HTTPError as ex:
            msg=ex.read().decode("utf-8","replace")
            e["error"]=msg
            if "State unknown" in msg or ex.code>=500:self.unknown=True
            raise RuntimeError(msg) from ex
        except Exception as ex:
            e["error"]=str(ex);self.unknown=True
            raise
        finally:
            self.save()

    def cmd(self, cmd):
        reply=self.api(op="command",command=cmd)["reply"]
        print(f"{cmd:24} -> {reply or 'OK'}",flush=True)
        return reply

    def snapshot(self):
        raw=self.cmd("SNAP")
        v=list(map(int,raw.split()))
        need(len(v)==len(FIELDS),"Malformed SNAP")
        return dict(zip(FIELDS,v))

    def check(self, case, label, expected, actual=None, pins=True):
        if actual is None:actual=self.snapshot()
        checks=state_checks(actual,expected) if pins else [
            dict(field=k,actual=actual.get(k),expected=v,passed=actual.get(k)==v)
            for k,v in expected.items()]
        self.data["checks"].append(dict(case=case,stage=label,snapshot=actual,checks=checks))
        self.save()
        need(all(x["passed"] for x in checks),case+" "+label+" register mismatch")
        return actual

    def begin(self):
        with OPENER.open(URL+"/",timeout=10) as f:html=f.read().decode("utf-8")
        m=re.search(r'token="([A-Za-z0-9_-]+)"',html)
        need(m is not None and "AVR Interrupt Lab" in html,"Wrong local GUI/token")
        self.token=m.group(1)
        need(self.api(op="status").get("connected") is True,"Connect Monitor in browser first")
        need(self.cmd("INFO")=="AVRIRQ/1 ATmega328PB 16000000","Wrong Monitor identity")
        need(self.cmd("VERSION")=="0.1.0","Wrong Monitor version")
        self.verified=True

    def stop(self,case):
        self.cmd("STOP")
        self.check(case,"STOP",dict(I=0,EIMSK=0,EICRA=15,remaining0=0,remaining1=0),pins=False)
        self.armed=False

    def prepare(self,case,i,mask):
        self.armed=True
        for c in ("STOP","RESETCOUNTS","LEVEL 0 1","LEVEL 1 1",
                  "CFG 0 3 100","CFG 1 3 100","CLEAR 3"):
            self.cmd(c)
        for n in (0,1):
            if mask&(1<<n):self.cmd(f"MASK {n} 1")
        if i:self.cmd("GLOBAL 1")
        self.check(case,"initial",dict(I=i,EICRA=15,EIMSK=mask,EIFR=0,
            count0=0,count1=0,remaining0=BUDGET,remaining1=BUDGET,capped=0))

    def run_case(self,manager,device,case,automation):
        print("\n--- "+case+" ---",flush=True)
        i,mask,phases=plan(case)
        dest=self.folder/case;dest.mkdir()
        rec=dict(case=case,status="INCOMPLETE",plan=phases,stages=[])
        self.data["captures"].append(rec);self.save()
        self.prepare(case,i,mask)
        cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),
                                                  digital_sample_rate=RATE)
        timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(
                                                 duration_seconds=DURATION))
        err=None
        with manager.start_capture(device_id=device.device_id,device_configuration=cfg,
                                   capture_configuration=timed) as cap:
            try:
                time.sleep(.25)
                for p in phases:
                    self.cmd("MARK 1")
                    for c in p["commands"]:self.cmd(c)
                    snap=self.check(case,p["name"],p["expected"])
                    rec["stages"].append(dict(name=p["name"],snapshot=snap));self.save()
                    self.cmd("MARK 0")
                    time.sleep(.15)
            except Exception as ex:
                err=ex;rec["command_error"]=str(ex);self.save()
                # Stop promptly if the transport state is known. No retry of a failed command.
                if not self.unknown and self.armed:
                    try:self.stop(case)
                    except Exception as sx:rec["stop_error"]=str(sx);self.unknown=True;self.save()
            cap.wait()
            cap.save_capture(filepath=str(dest/"capture.sal"))
            cap.export_raw_data_csv(directory=str(dest),digital_channels=list(range(8)))
        rec["artifacts"]={p.name:dict(bytes=p.stat().st_size,sha256=sha(p))
                          for p in (dest/"capture.sal",dest/"digital.csv")}
        self.save()
        if err:raise err
        self.stop(case)
        rec["analysis"]=analyse(dest/"digital.csv",phases)
        rec["status"]="PASS";self.save()
        print(case+" PASS",flush=True)


def hardware(output,cases):
    from saleae import automation
    folder=output/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    run=Run(folder,cases)
    src=folder/Path(__file__).name;shutil.copy2(__file__,src)
    run.data["script_sha256"]=sha(src);run.save()
    try:
        run.begin()
        with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as manager:
            devs=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
            need(len(devs)==1,"Exactly one physical Logic device required")
            for case in cases:run.run_case(manager,devs[0],case,automation)
        run.data["status"]="PASS_P9_P14_SELECTED" if list(cases)==list(CASES) else "PASS_SELECTED_CASES"
    except Exception as ex:
        run.data.update(status="INCOMPLETE_OR_FAIL",error=str(ex))
        print("STOPPED:",ex,flush=True)
    finally:
        if run.armed and run.verified and not run.unknown:
            try:run.stop("cleanup")
            except Exception as ex:
                run.data["cleanup_error"]=str(ex);run.data["status"]="INCOMPLETE_OR_FAIL"
        if run.armed or run.unknown:
            run.data["safety_notice"]="STOP unconfirmed or transport unknown: RESET board; no automatic retry"
            print(run.data["safety_notice"],flush=True)
        run.data["finished_utc"]=utc();run.save()
        archive=folder.with_suffix(".zip")
        with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob("*")):
                if p.is_file():z.write(p,p.relative_to(folder))
        print(run.data["status"],"\nRESULT_ARCHIVE:",archive,flush=True)
    return int(not run.data["status"].startswith("PASS"))


def synthetic(path, phases, extra=False, reverse=False):
    changes={}
    def setv(t,ch,v):changes.setdefault(t,{})[ch]=v
    for j,p in enumerate(phases):
        t=200000*(j+1)
        setv(t,7,1);setv(t+150000,7,0)
        if p["burst"]:
            n,count=p["burst"]
            for k in range(count):
                a=t+10000+4000*k;b=a+2000
                for ch in (GEN[n],PIN[n]):setv(a,ch,0);setv(b,ch,1)
                if p["irq_order"]:
                    setv(b+2,ISR[n],1);setv(b+22,ISR[n],0)
        else:
            order=p["irq_order"][::-1] if reverse else p["irq_order"]
            for k,n in enumerate(order):
                a=t+10000+k*24
                setv(a,ISR[n],1);setv(a+20,ISR[n],0)
    if extra:setv(50000,2,1);setv(50020,2,0)
    with path.open("w",newline="",encoding="utf-8") as f:
        w=csv.writer(f);w.writerow(["Time [s]"]+[f"Channel {n}" for n in range(8)])
        v=[1,1,0,0,1,1,1,0];w.writerow(["0.000000000"]+v)
        for t,vals in sorted(changes.items()):
            for ch,b in vals.items():v[ch]=b
            w.writerow([f"{t/RATE:.9f}"]+v)
        w.writerow([f"{(len(phases)+2)*200000/RATE:.9f}"]+v)


def rejected(fn):
    try:fn()
    except RuntimeError:return
    raise AssertionError("Negative test unexpectedly passed")


def self_test():
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)/"digital.csv"
        for c in CASES:
            phases=plan(c)[2]
            synthetic(p,phases);analyse(p,phases)
            synthetic(p,phases,extra=True);rejected(lambda:analyse(p,phases))
        phases=plan("P14")[2]
        synthetic(p,phases,reverse=True);rejected(lambda:analyse(p,phases))
        expected=plan("P12")[2][2]["expected"]
        good=dict(expected,PIND=12,DDRD=0xC0,DDRB=0x0E)
        need(all(x["passed"] for x in state_checks(good,expected)),"SNAP positive")
        bad=dict(good,EIFR=0)
        need(not all(x["passed"] for x in state_checks(bad,expected)),"SNAP negative")
    print("SELF-TEST PASS: 6 positive CSV, 7 negative CSV, 2 register checks; no hardware",flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    mode=p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--self-test",action="store_true");mode.add_argument("--run",action="store_true")
    p.add_argument("--case",nargs="+",choices=CASES,default=list(CASES))
    p.add_argument("--output",type=Path,default=Path.home()/"Desktop"/"NANO"/"AVR-Interrupt-Lab"/"P9-P14-runs")
    a=p.parse_args()
    need(len(a.case)==len(set(a.case)),"Duplicate case")
    self_test()
    if a.run:raise SystemExit(hardware(a.output,a.case))
