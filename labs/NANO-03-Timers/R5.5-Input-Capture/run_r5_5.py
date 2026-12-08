#!/usr/bin/env python3
"""R5.5: ICP1 capture timestamps via D11--1k--D8, no flash."""
import argparse
import bisect
import csv
import datetime as dt
import hashlib
import json
import math
from pathlib import Path
import tempfile
import time
import uuid
import zipfile

HOST = "5237c9c01949dff75c4fa81263f01f03e0678f45"
HELPER = "4788cd7ee9b0e6662249b3bbff339ba742227084"
CASES = ("edges", "wrap-overwrite", "filtered")
TICK = 1024 / 16_000_000
MOD = 65536
# Levels alternate HIGH/LOW; ICES before each event.
SELECT = (1, 1, 1, 0, 0, 0, 1)
PAIRS = ((0, 2, "rising_period"), (2, 3, "high_width"),
         (3, 5, "falling_period"), (5, 6, "low_width"))


def need(ok, message):
    if not ok:
        raise ValueError(message)


def delta(a, b):
    return (b-a) % MOD


def analyse(path, case, obs):
    times, states = [], []
    edges = {1: [], 4: [], 7: []}
    with Path(path).open(encoding="utf-8-sig", newline="") as f:
        rows = csv.DictReader(f)
        cols = {k.strip().lower(): k for k in (rows.fieldnames or [])}
        names = ["time [s]"] + [f"channel {i}" for i in range(8)]
        need(all(n in cols for n in names), "CSV columns missing")
        for row in rows:
            t = float(row[cols[names[0]]])
            bits = tuple(int(row[cols[n]]) for n in names[1:])
            need(math.isfinite(t) and t >= 0 and (not times or t > times[-1]), "Invalid time")
            need(all(v in (0,1) for v in bits), "Invalid digital level")
            if states:
                for ch in edges:
                    if bits[ch] != states[-1][ch]:
                        edges[ch].append((t,bits[ch]))
            times.append(t)
            states.append(bits)
    need(bool(times) and states[0][7]==0 and [v for _,v in edges[7]]==[1,0],
         "Expected one complete MARK window")
    lo, hi = [t for t,_ in edges[7]]
    need(0 < hi-lo < 4.0, "MARK exceeds single-wrap bound")
    for t in (lo,hi):
        i = bisect.bisect_right(times,t)-1
        need(states[i][1]==states[i][4], "Source/input disagree at MARK")
    i = bisect.bisect_right(times,lo)-1
    need(states[i][1]==0, "Initial ICP not LOW")
    inp = [(t,v) for t,v in edges[1] if lo<t<hi]
    src = [(t,v) for t,v in edges[4] if lo<t<hi]
    expected = [1,0,1,0,1] if case=="wrap-overwrite" else [1,0,1,0,1,0,1]
    need([v for _,v in inp]==expected and len(src)==len(inp), "Wrong physical edge sequence")
    need(all(v==w and abs(t-u)<=2e-6 for (t,v),(u,w) in zip(inp,src)), "Source/input mismatch")
    need(not any(hi<=t for ch in (1,4) for t,_ in edges[ch]), "Unexpected edge after MARK")
    steps = obs["steps"]
    need(len(steps)==len(inp) and [s["level"] for s in steps]==expected, "Step/edge count mismatch")
    selected = (1,)*5 if case=="wrap-overwrite" else SELECT
    need([s["ices"] for s in steps]==list(selected), "Wrong edge selection")
    need(all(s["icnc"]==(case=="filtered") for s in steps), "Wrong ICNC setting")
    need(obs["initial"]==(57000 if case=="wrap-overwrite" else 0), "Wrong initial TCNT")
    need(obs["final_tcnt"]==obs["stable_tcnt"], "Stopped counter changed")
    need((obs["final_flags"]&1)==int(case=="wrap-overwrite"), "Unexpected overflow flag")
    def bracket(s):
        if s["icr"] is not None and s["level"]==s["ices"]:
            need(delta(s["pre"],s["icr"])<=delta(s["pre"],s["post"]), "ICR outside TCNT bracket")
    for s in steps:
        bracket(s)
    if case=="wrap-overwrite":
        need([s["flags"]&32 for s in steps]==[32,0,32,32,32], "Sticky ICF sequence")
        need([s["icr"] is None for s in steps]==[False,False,True,True,False], "Unread event not preserved in protocol")
        need(steps[1]["icr"]==steps[0]["icr"], "Opposite edge changed ICR")
        need(steps[0]["icr"]>=57000 and not steps[0]["flags"]&1
             and steps[4]["icr"]<steps[0]["icr"] and steps[4]["flags"]&1,
             "Single wrap not demonstrated")
        pairs=((0,4,"wrap_interval"),)
    else:
        last=obs["baseline_icr"]
        for s in steps:
            capture=s["level"]==s["ices"]
            need(bool(s["flags"]&32)==capture, "Wrong ICF for selected edge")
            need(s["icr"] is not None, "Missing ICR")
            if not capture:
                need(s["icr"]==last, "Ignored edge changed ICR")
            last=s["icr"]
        pairs=PAIRS
    results=[]
    for a,b,name in pairs:
        ticks=delta(steps[a]["icr"],steps[b]["icr"])
        measured=inp[b][0]-inp[a][0]
        model=ticks*TICK
        tol=.01*measured+2*TICK
        need(0<measured<4.0 and abs(model-measured)<=tol, "ICR/CSV interval mismatch: "+name)
        results.append(dict(name=name,edge_indices=[a+1,b+1],ticks=ticks,
                            nominal_time_s=model,csv_time_s=measured,error_s=model-measured,
                            tolerance_s=tol))
    if case=="wrap-overwrite":
        old=inp[2][0]-inp[0][0]
        need(abs(results[0]["nominal_time_s"]-old)>.01*old+2*TICK,
             "Cannot distinguish last capture from unread middle event")
    return dict(marker_s=[lo,hi],edge_times_s=[t for t,_ in inp],
                pairs=len(inp),max_sampled_skew_s=max(abs(t-u) for (t,_),(u,_) in zip(inp,src)),
                intervals=results)


def self_test():
    def fixture(path, case):
        wrap=case=="wrap-overwrite"
        ts=[.2,.9,1.1,1.3,1.5] if wrap else [.2,.4,.6,.8,1.,1.2,1.4]
        initial=57000 if wrap else 0
        events={0:{},.1:{7:1},1.7:{7:0},2.:{}}
        ss=[];last=123
        for i,t in enumerate(ts):
            level=1-i%2
            events[t]={1:level,4:level}
            sel=1 if wrap else SELECT[i]
            counter=(initial+round((t-.1)/TICK))%MOD
            if level==sel:last=counter
            flags=(32 if (i>=2 or level==1) else 0) if wrap else (32 if level==sel else 0)
            if wrap and i>=1:flags|=1
            ss.append(dict(level=level,ices=sel,icnc=(case=="filtered"),
                           pre=(counter-30)%MOD,post=(counter+40)%MOD,
                           icr=None if wrap and i in (2,3) else last,flags=flags))
        bits=[0]*8
        with path.open("w",encoding="utf-8",newline="") as f:
            w=csv.writer(f);w.writerow(["Time [s]"]+[f"Channel {i}" for i in range(8)])
            for t,updates in sorted(events.items()):
                for ch,v in updates.items():bits[ch]=v
                w.writerow([f"{t:.9f}",*bits])
        return dict(initial=initial,baseline_icr=123,steps=ss,final_tcnt=500,stable_tcnt=500,
                    final_flags=int(wrap))
    def rejects(fn):
        try:fn()
        except ValueError:return
        raise AssertionError("Expected rejection")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)/"synthetic.csv"
        for c in CASES:analyse(p,c,fixture(p,c))
        o=fixture(p,"edges");o["steps"][1]["icr"]+=1
        rejects(lambda:analyse(p,"edges",o))
        o=fixture(p,"filtered");o["steps"][2]["flags"]=0
        rejects(lambda:analyse(p,"filtered",o))
        o=fixture(p,"wrap-overwrite");o["steps"][4]["icr"]=o["steps"][0]["icr"]
        rejects(lambda:analyse(p,"wrap-overwrite",o))
        o=fixture(p,"edges");o["stable_tcnt"]+=1
        rejects(lambda:analyse(p,"edges",o))
        o=fixture(p,"edges");p.write_text("Time [s],Channel 0\n0,0\n",encoding="utf-8")
        rejects(lambda:analyse(p,"edges",o))
    print("SELF_TEST PASS: 3 positive and 5 negative synthetic CSV tests")


def hardware(output):
    from run_r5_1 import Run, utc
    from saleae import automation
    class R55(Run):
        def __init__(self,folder):
            self.folder=folder;self.token=None
            self.data=dict(lab="NANO-03/R5.5",required_host_revision=HOST,transport_revision=HELPER,
                           started_utc=utc(),status="INCOMPLETE",events=[],checks=[],captures=[])
            self.save()
        def save(self):
            p=self.folder/"R5.5-report.json";tmp=p.with_suffix(".tmp")
            tmp.write_text(json.dumps(self.data,indent=2,ensure_ascii=False),encoding="utf-8");tmp.replace(p)
        def pin(self,level):
            self.check("PB3/OC2A and PB0/ICP1",self.read(0x23),9*level,9)
        def clear_icf(self):
            old=self.read(0x36)
            got=int(self.cmd("C 54 32"),0)
            # Other flags may assert while the counter runs. Only ICF is checked here.
            self.check("ICF W1C",got,0,32)
            return old
        def setup(self,case):
            self.cmd("STOP");self.cmd("MARK 0")
            self.check("ICP1 input",self.read(0x24),0,1)
            self.check("ICP1 no pullup",self.read(0x25),0,1)
            self.check("Timer1/2 power enabled",self.read(0x64),0,0x48)
            self.wr(0xb1,0);self.wr(0xb0,0x82);self.cmd("F 2 128")
            self.wr(0xb0,0x42)
            self.check("PB3 output",int(self.cmd("M 36 8 8"),0),8,9)
            time.sleep(.025);self.pin(0)
            self.cmd("F 2 128");time.sleep(.025);self.pin(1)
            self.cmd("F 2 128");time.sleep(.025);self.pin(0)
            self.wr(0x80,0)
            self.wr(0x81,0xc0 if case=="filtered" else 0x40)
            initial=57000 if case=="wrap-overwrite" else 0
            self.wr(0x84,initial)
            self.wr(0x88,50000);self.wr(0x8a,51000)
            self.check("initial W1C",int(self.cmd("C 54 39"),0),0,0x27)
            return initial
        def experiment(self,case,initial,rec):
            filtered=case=="filtered"
            wrap=case=="wrap-overwrite"
            base=0x80 if filtered else 0
            selections=(1,)*5 if wrap else SELECT
            self.cmd("MARK 1")
            start=time.monotonic()
            self.wr(0x81,base|0x45)
            baseline=self.read(0x86)
            self.clear_icf()
            obs=dict(initial=initial,baseline_icr=baseline,steps=[])
            rec["observation"]=obs;self.save()
            last=baseline
            for i,sel in enumerate(selections):
                if i and sel!=selections[i-1]:
                    self.wr(0x81,base|(sel<<6)|5)
                if not wrap or i<2:self.clear_icf()
                if wrap and i==1:time.sleep(.65)
                else:time.sleep(.06)
                pre=self.read(0x84)
                t0=time.monotonic()
                self.cmd("F 2 128")
                time.sleep(.025)
                post=self.read(0x84)
                need(time.monotonic()-t0<1.0,"TCNT bracket too long")
                level=1-i%2;self.pin(level)
                flags=self.read(0x36)
                capture=level==sel
                unread=wrap and i in (2,3)
                icr=None if unread else self.read(0x86)
                if icr is not None:
                    self.check("ICR retained across stable input",self.read(0x86),icr)
                    self.check("ICR read does not clear ICF",self.read(0x36),flags&32,32)
                if wrap:
                    expected_icf=32 if i!=1 else 0
                else:
                    expected_icf=32 if capture else 0
                self.check(f"step {i+1} ICF",flags,expected_icf,32)
                if capture and icr is not None:
                    self.check("ICR in TCNT bracket",delta(pre,icr)<=delta(pre,post),True)
                if not capture and icr is not None:
                    self.check("ignored edge keeps ICR",icr,last)
                if icr is not None:last=icr
                obs["steps"].append(dict(level=level,ices=sel,icnc=filtered,pre=pre,post=post,
                                         flags=flags,icr=icr))
                self.save()
            self.wr(0x81,base|(selections[-1]<<6))
            final=self.read(0x84);time.sleep(.025);stable=self.read(0x84)
            self.check("TCNT stable after CS=0",stable,final)
            flags=self.read(0x36)
            self.check("TOV only for wrap",flags,int(wrap),1)
            self.check("final ICF set",flags,32,32)
            # Now stopped with stable input; prove selective W1C preserves TOV.
            got=int(self.cmd("C 54 32"),0)
            self.check("clear ICF, preserve TOV",got,flags&1,33)
            obs.update(final_tcnt=final,stable_tcnt=stable,final_flags=flags,after_w1c=got)
            self.cmd("MARK 0")
            need(time.monotonic()-start<3.95,"Experiment exceeds single-wrap time bound")
            self.save()
        def run_case(self,manager,device,case):
            print("\n--- "+case+" ---",flush=True)
            initial=self.setup(case);dest=self.folder/case;dest.mkdir()
            rec=dict(case=case,status="INCOMPLETE");self.data["captures"].append(rec);self.save()
            cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=2000000)
            timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=8.0))
            with manager.start_capture(device_id=device.device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                error=None
                try:
                    time.sleep(.2);self.experiment(case,initial,rec)
                except Exception as e:
                    error=e;rec["command_error"]=str(e);self.save()
                cap.wait();cap.save_capture(filepath=str(dest/"capture.sal"))
                cap.export_raw_data_csv(directory=str(dest),digital_channels=list(range(8)))
            rec["artifacts"]={p.name:dict(bytes=p.stat().st_size,sha256=hashlib.sha256(p.read_bytes()).hexdigest())
                              for p in (dest/"capture.sal",dest/"digital.csv")};self.save()
            if error:raise error
            self.cmd("STOP")
            rec["analysis"]=analyse(dest/"digital.csv",case,rec["observation"])
            rec["status"]="PASS";self.save()
            print(case,json.dumps(rec["analysis"],ensure_ascii=False),flush=True)
    folder=output/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    run=R55(folder)
    try:
        run.preflight()
        with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as manager:
            devices=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
            need(len(devices)==1,"Exactly one physical Logic device required")
            for c in CASES:run.run_case(manager,devices[0],c)
        run.cmd("STOP");run.data["status"]="PASS_R5_5_SELECTED_TESTS"
    except Exception as e:
        run.data["status"]="INCOMPLETE_OR_FAIL";run.data["error"]=str(e)
        print("STOPPED:",e,"\nNo automatic retry. Inspect/reset if MCU state is unknown.",flush=True)
    finally:
        run.data["finished_utc"]=utc();run.save();archive=folder.with_suffix(".zip")
        with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob("*")):
                if p.is_file():z.write(p,p.relative_to(folder))
        print(run.data["status"],"\nRESULT_ARCHIVE:",archive,flush=True)
    return int(run.data["status"]!="PASS_R5_5_SELECTED_TESTS")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    g=parser.add_mutually_exclusive_group(required=True)
    g.add_argument("--self-test",action="store_true");g.add_argument("--run",action="store_true")
    parser.add_argument("--output",type=Path,default=Path.home()/"Desktop"/"NANO"/"AVR-Peripheral-Lab"/"R5.5-runs")
    a=parser.parse_args()
    if a.self_test:self_test()
    else:raise SystemExit(hardware(a.output))
