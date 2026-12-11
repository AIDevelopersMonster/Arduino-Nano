#!/usr/bin/env python3
"""NANO-04.3H: sequential H3-H6 and two H10 trials. No firmware writes."""
import argparse
import csv
import datetime as dt
from decimal import Decimal
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import time
import uuid
import zipfile

from preflight import Monitor, IDENTITY, VERSION

RATE = 2_000_000
DURATION = 8.0
CASES = ("H3", "H4", "H5", "H6", "H10-I1", "H10-I0")
WATCH = (0, 2, 3, 4, 5, 6, 7)


def need(ok, message):
    if not ok:
        raise RuntimeError(message)


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def expected(mask, i, pc, flag, pin, prev, delta, up, down, count):
    d = dict(I=i, PCICR=pc, PCMSK2=mask, PD23=pin, previous=prev,
             changed=delta, rising=up, falling=down, count=count,
             remaining=100-count, capped=0, EIMSK=0,
             DDRD=(0xCC,0xC0), DDRB=(0x0E,0x0E))
    if flag is not None:
        d["PCIFR"] = flag
    return d


def phase(name, cmd, inputs, irq, state):
    return dict(name=name, cmd=cmd, inputs=inputs, irq=irq, expected=state)


def plan(case, observed=None):
    mask = 12 if case in ("H3","H4") else 4
    i = int(case in ("H3","H10-I1"))
    pc = 0 if case.startswith("H10") else 4
    def p(name, cmd, inputs, irq, i, pc, flag, pin, prev, delta, up, down, count):
        return phase(name,cmd,inputs,irq,
                     expected(mask,i,pc,flag,pin,prev,delta,up,down,count))
    if case == "H3":
        phases = [
            p("PD2","LEVEL 0 1",[(0,1)],1,1,4,0,4,4,4,4,0,1),
            p("PD3","LEVEL 1 1",[(1,1)],1,1,4,0,12,12,8,8,0,2)]
    elif case == "H4":
        phases = [
            p("PENDING_PD2","LEVEL 0 1",[(0,1)],0,0,4,4,4,0,0,0,0,0),
            p("PENDING_BOTH","LEVEL 1 1",[(1,1)],0,0,4,4,12,0,0,0,0,0),
            p("SEI","GLOBAL 1",[],1,1,4,0,12,12,12,12,0,1)]
    elif case == "H5":
        phases = [
            p("PENDING","LEVEL 0 1",[(0,1)],0,0,4,4,4,0,0,0,0,0),
            p("SEI","GLOBAL 1",[],1,1,4,0,4,4,4,4,0,1)]
    elif case == "H6":
        phases = [
            p("PENDING_RISE","LEVEL 0 1",[(0,1)],0,0,4,4,4,0,0,0,0,0),
            p("PENDING_FALL","LEVEL 0 0",[(0,0)],0,0,4,4,0,0,0,0,0,0),
            p("SEI","GLOBAL 1",[],1,1,4,0,0,0,0,0,0,1)]
    elif case.startswith("H10"):
        phases = [p("PCIE_OFF_EDGE","LEVEL 0 1",[(0,1)],0,i,0,None,4,0,0,0,0,0)]
        if observed is not None:
            need(observed in (0,4),"H10 unexpected PCIFR; keep evidence")
            n = int(observed == 4)
            if i:
                phases.append(p("ENABLE_PCIE","PCIE 1",[],n,1,4,0,4,4*n,4*n,4*n,0,n))
            else:
                phases += [
                    p("ENABLE_PCIE_CLI","PCIE 1",[],0,0,4,observed,4,0,0,0,0,0),
                    p("SEI","GLOBAL 1",[],n,1,4,0,4,4*n,4*n,4*n,0,n)]
            phases.append(p("POSITIVE_CONTROL","LEVEL 0 0",[(0,0)],1,
                            1,4,0,0,0,4*n,0,4*n,n+1))
    else:
        raise ValueError(case)
    return mask,i,pc,phases


def analyse(path, phases):
    edges = [[] for _ in range(8)]
    first = prev = None
    last = -1
    with Path(path).open(encoding="utf-8-sig",newline="") as f:
        rows = csv.reader(f)
        need(next(rows)==["Time [s]"]+[f"Channel {n}" for n in range(8)],"CSV header")
        for row in rows:
            need(len(row)==9,"CSV row")
            q = Decimal(row[0])*RATE
            need(q.is_finite() and q==q.to_integral_value(),"Off sample grid")
            t = int(q)
            values = tuple(map(int,row[1:]))
            need(t>=last and all(v in (0,1) for v in values),"CSV values")
            if prev is None:
                first=values
                need(t==0,"CSV must start at zero")
            else:
                for ch,(a,b) in enumerate(zip(prev,values)):
                    if a!=b: edges[ch].append((t,b))
            prev,last=values,t
    need(first is not None and last>0,"Empty capture")
    mark=edges[7]
    need([v for _,v in mark]==[1,0]*len(phases),"MARK count")
    windows=[(a[0],b[0]) for a,b in zip(mark[::2],mark[1::2])]
    need(bool(windows) and all(lo<hi for lo,hi in windows)
         and all(a[1]<b[0] for a,b in zip(windows,windows[1:])), "MARK width/order")
    first_mark=windows[0][0]
    need(first_mark>RATE//10,"Missing startup guard")
    need(all(first[ch]==0 for ch in (2,3,7)),"Initial marker/reserve levels")
    startup=[]
    # Preserve the raw CSV. A capture may begin with stale/high loopback levels.
    # Only paired HIGH->LOW settling in the first 5 ms is admitted.
    # Do not admit any ISR, reserve or unpaired transitions outside MARK.
    for gen,pin in ((0,6),(4,5)):
        need(first[gen]==first[pin],"Initial loopback mismatch")
        ge=[e for e in edges[gen] if e[0]<first_mark]
        pe=[e for e in edges[pin] if e[0]<first_mark]
        if first[gen]==0:
            need(not ge and not pe,"Unexpected startup transition")
        else:
            need(len(ge)==len(pe)==1 and ge[0][1]==pe[0][1]==0,
                 "Startup did not settle to LOW")
            need(0<ge[0][0]<=RATE//200 and 0<pe[0][0]<=RATE//200
                 and abs(ge[0][0]-pe[0][0])<=2,"Startup settling outside allowed guard")
            startup.append(dict(generator=gen,pin=pin,generator_s=ge[0][0]/RATE,
                                pin_s=pe[0][0]/RATE,from_level=1,to_level=0))
            edges[gen]=edges[gen][1:]
            edges[pin]=edges[pin][1:]
    for ch in WATCH[:-1]:
        need(all(sum(lo<t<hi for lo,hi in windows)==1 for t,_ in edges[ch]),
             f"CH{ch} transitions outside MARK")
    results=[]
    for p,(lo,hi) in zip(phases,windows):
        selected=lambda ch:[(t,v) for t,v in edges[ch] if lo<t<hi]
        name=p["name"]
        inputs=[]
        for n,(g,pin) in enumerate(((0,6),(4,5))):
            want=[v for k,v in p["inputs"] if k==n]
            ge,pe=selected(g),selected(pin)
            need([v for _,v in ge]==[v for _,v in pe]==want,name+" input count/direction")
            need(all(abs(a[0]-b[0])<=2 for a,b in zip(ge,pe)),name+" loopback timing")
            inputs+= [dict(input=n,level=v,time_s=t/RATE) for t,v in pe]
        need(not selected(3),name+" unexpected D10")
        irq=selected(2)
        need([v for _,v in irq]==[1,0]*p["irq"],name+" D9 count")
        markers=[]
        for a,b in zip(irq[::2],irq[1::2]):
            need(a[0]<b[0],name+" D9 pulse")
            rec=dict(start_s=a[0]/RATE,end_s=b[0]/RATE,width_us=(b[0]-a[0])*1e6/RATE)
            if inputs:
                delay=(a[0]/RATE-inputs[-1]["time_s"])*1e6
                need(delay>=-1e-8,name+" marker precedes input")
                rec["delay_us"]=round(delay,6)
            markers.append(rec)
        results.append(dict(phase=name,inputs=inputs,markers=markers))
    pin=phases[-1]["expected"]["PD23"]
    final={0:int(bool(pin&4)),6:int(bool(pin&4)),
           4:int(bool(pin&8)),5:int(bool(pin&8)),2:0,3:0,7:0}
    need(all(prev[ch]==v for ch,v in final.items()),"Final levels")
    return dict(status="PASS",capture_duration_s=last/RATE,phases=results,
                startup_settling=startup,initial_levels=list(first),
                CH1_reserved_transitions=len(edges[1]))


def hardware(port, output):
    folder=output/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    report=dict(origin="REAL_MCU_LOGIC2_PCINT_BATCH",status="INCOMPLETE_OR_FAIL",
                sample_rate=RATE,port=port,cases=[],commands=[],snapshots=[],checks=[],
                firmware_source_revision="a7e943624c47c69b6f4b8a85017c1646d1bc923c")
    for src in (Path(__file__),Path(__file__).with_name("preflight.py")):
        shutil.copy2(src,folder/src.name)
    report["source_hashes"]={p.name:sha(p) for p in folder.glob("*.py")}
    def save():
        (folder/"report.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    identified=stopped=False
    try:
        import serial
        from saleae import automation
        with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as manager:
            devices=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
            need(len(devices)==1,"Exactly one physical Logic device required")
            report["logic_device_id"]=devices[0].device_id
            with serial.Serial(port,38400,timeout=3,write_timeout=3,
                               bytesize=8,parity="N",stopbits=1,
                               xonxoff=False,rtscts=False,dsrdtr=False) as uart:
                time.sleep(2.5)
                uart.reset_input_buffer()
                m=Monitor(uart,report)
                try:
                    need(m.send("INFO")==IDENTITY and m.send("VERSION")==VERSION,"Unexpected firmware")
                    identified=True
                    for case in CASES:
                        print("\n--- "+case+" ---",flush=True)
                        dest=folder/case
                        dest.mkdir()
                        rec=dict(case=case,status="INCOMPLETE",phases=[])
                        report["cases"].append(rec)
                        start_checks=len(report["checks"])
                        mask,i,pc,phases=plan(case)
                        m.send("STOP")
                        stopped=True
                        m.send("LEVEL 0 0")
                        stopped=False
                        m.send("LEVEL 1 0")
                        m.snap(case+"/BASE",dict(I=0,PCICR=0,PCIFR=0,PCMSK2=0,PD23=0,
                                                EIMSK=0,DDRD=(0xCC,0xC0),DDRB=(0x0E,0x0E)))
                        cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),
                                                                digital_sample_rate=RATE)
                        timed=automation.CaptureConfiguration(
                            capture_mode=automation.TimedCaptureMode(duration_seconds=DURATION))
                        err=None
                        with manager.start_capture(device_id=devices[0].device_id,
                                                   device_configuration=cfg,capture_configuration=timed) as cap:
                            try:
                                time.sleep(.25)
                                # Keep masks and I=0 during capture startup.
                                m.snap(case+"/CAPTURE_BASE",dict(I=0,PCICR=0,PCIFR=0,
                                    PCMSK2=0,PD23=0,EIMSK=0,DDRD=(0xCC,0xC0),DDRB=(0x0E,0x0E)))
                                m.send(f"CFG {mask} 100")
                                if pc:
                                    m.send("PCIE 1")
                                m.snap(case+"/CONFIG",expected(mask,0,pc,0,0,0,0,0,0,0))
                                m.send(f"GLOBAL {i}")
                                m.snap(case+"/ARMED",expected(mask,i,pc,0,0,0,0,0,0,0))
                                j=0
                                while j<len(phases):
                                    p=phases[j]
                                    rec["phases"].append(p)
                                    m.send("MARK 1")
                                    m.send(p["cmd"])
                                    snap=m.snap(case+"/"+p["name"],p["expected"])
                                    m.send("MARK 0")
                                    if case.startswith("H10") and j==0:
                                        flag=snap["PCIFR"]
                                        rec["observed_flag_while_PCIE_off"]=flag
                                        rec["hypothesis"]="A" if flag==0 else "B" if flag==4 else "OTHER"
                                        _,_,_,phases=plan(case,flag)
                                    j+=1
                                    save()
                                    time.sleep(.15)
                                m.send("GLOBAL 0")
                                quiet=dict(phases[-1]["expected"],I=0)
                                m.snap(case+"/QUIESCENT",quiet)
                            except Exception as exc:
                                err=exc
                                rec["error"]=str(exc)
                                save()
                                if m.synced:
                                    try:
                                        m.send("STOP")
                                        stopped=True
                                    except Exception as cleanup:
                                        rec["cleanup_error"]=str(cleanup)
                            cap.wait()
                            cap.save_capture(filepath=str(dest/"capture.sal"))
                            cap.export_raw_data_csv(directory=str(dest),digital_channels=list(range(8)))
                        rec["artifacts"]={p.name:dict(bytes=p.stat().st_size,sha256=sha(p))
                                          for p in (dest/"capture.sal",dest/"digital.csv")}
                        save()
                        if err:
                            raise err
                        m.send("STOP")
                        stopped=True
                        m.snap(case+"/STOP_FINAL",dict(I=0,PCICR=0,PCIFR=0,PCMSK2=0,EIMSK=0,
                                                        remaining=0,count=phases[-1]["expected"]["count"],
                                                        DDRD=(0x4C,0),DDRB=(8,0)))
                        rec["analysis"]=analyse(dest/"digital.csv",phases)
                        rec["status"]="PASS"
                        rec["checks"]=len(report["checks"])-start_checks
                        save()
                        print(case+" PASS"+(" hypothesis "+rec["hypothesis"] if "hypothesis" in rec else ""),
                              flush=True)
                finally:
                    if identified and not stopped and m.synced:
                        try:
                            m.send("STOP")
                            stopped=True
                        except Exception as exc:
                            report["cleanup_error"]=str(exc)
                    if identified and (not stopped or not m.synced):
                        report["safety_notice"]="STOP unconfirmed or transport unknown: RESET board; no automatic retry"
        report["status"]="PASS_H3_H6_H10"
    except Exception as exc:
        report["error"]=str(exc)
        print("STOPPED:",exc,flush=True)
    finally:
        if "safety_notice" in report:
            print(report["safety_notice"],flush=True)
        save()
        archive=folder.with_suffix(".zip")
        with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob("*")):
                if p.is_file(): z.write(p,p.relative_to(folder))
        print(report["status"],f"{sum(c['status']=='PASS' for c in report['cases'])}/{len(CASES)} captures",
              f"{sum(x['pass'] for x in report['checks'])}/{len(report['checks'])} checks",flush=True)
        print("RESULT_ARCHIVE="+str(archive),flush=True)
    return int(report["status"]!="PASS_H3_H6_H10")


def synthetic(path, phases, extra=False, missing=False):
    values=[0]*8
    events=[]
    for j,p in enumerate(phases):
        t=400000+1000*(j+1)
        events.append((t,7,1))
        for n,v in p["inputs"]:
            g,pin=((0,6),(4,5))[n]
            events += [(t+100,g,v),(t+100,pin,v)]
        if p["irq"] and not missing:
            events += [(t+104,2,1),(t+126,2,0)]
        events.append((t+500,7,0))
    if extra:
        events += [(200,2,1),(230,2,0)]
    with path.open("w",newline="") as f:
        w=csv.writer(f)
        w.writerow(["Time [s]"]+[f"Channel {n}" for n in range(8)])
        w.writerow(["0"]+values)
        for t in sorted(set(t for t,_,_ in events)):
            for _,ch,v in (e for e in events if e[0]==t):values[ch]=v
            w.writerow([str(Decimal(t)/RATE)]+values)
        w.writerow(["0.25"]+values)


def self_test():
    good=bad=0
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/"digital.csv"
        for case in CASES:
            for flag in ((0,4) if case.startswith("H10") else (None,)):
                _,_,_,phases=plan(case,flag)
                synthetic(path,phases)
                need(analyse(path,phases)["status"]=="PASS","Valid capture rejected")
                good+=1
                for extra,missing in ((True,False),(False,True)):
                    synthetic(path,phases,extra,missing)
                    try:analyse(path,phases)
                    except RuntimeError:bad+=1
                    else:raise RuntimeError("Invalid capture accepted")
        _,_,_,phases=plan("H3")
        synthetic(path,phases)
        raw=path.read_text().splitlines()
        # Regression: stale/high initial loopback values, paired LOW at 512 us.
        startup=[raw[0],"0,1,0,0,0,1,1,1,0",
                 "0.000512,0,0,0,0,0,0,0,0"]+raw[2:]
        def put(lines):
            path.write_text("\n".join(lines)+"\n")
        put(startup)
        need(len(analyse(path,phases)["startup_settling"])==2,"Startup regression")
        good+=1
        for line,value in ((2,"0.006,0,0,0,0,0,0,0,0"),
                           (1,"0,1,0,0,0,1,1,0,0"),
                           (1,"0,1,0,1,0,1,1,1,0")):
            invalid=startup.copy()
            invalid[line]=value
            put(invalid)
            try:analyse(path,phases)
            except RuntimeError:bad+=1
            else:raise RuntimeError("Invalid startup accepted")
    print(f"SELFTEST PASS: {good} valid + {bad} rejected invalid captures (synthetic only)")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--port",default="COM4")
    p.add_argument("--output",type=Path,default=Path.home()/"Desktop"/"NANO"/"AVR-PCINT-Lab"/"batch-runs")
    p.add_argument("--self-test",action="store_true")
    p.add_argument("--run",action="store_true")
    a=p.parse_args()
    if a.self_test:self_test()
    elif a.run:raise SystemExit(hardware(a.port,a.output))
    else:p.error("Select --self-test or --run")
