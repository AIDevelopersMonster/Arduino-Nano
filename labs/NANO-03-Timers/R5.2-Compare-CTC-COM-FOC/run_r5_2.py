#!/usr/bin/env python3
"""NANO-03 R5.2: A/B, CTC4/12, COM, FOC. No flash or direct serial access."""
import argparse
import bisect
import csv
import datetime as dt
import json
import math
from pathlib import Path
import shutil
import tempfile
import uuid
import zipfile

# label, timer, WGM, CS, divider, TOP, OCRA, OCRB, B phase after A (periods)
CASES = (
    ("T1-CTC4-AB", 1, 4, 1, 1, 7999, 7999, 3999, .75),
    ("T1-CTC4-B-unreachable", 1, 4, 1, 1, 7999, 7999, 10000, None),
    ("T1-CTC12-AB", 1, 12, 1, 1, 7999, 1999, 5999, .25),
    ("T2-CTC-AB", 2, 2, 3, 32, 249, 249, 124, .75),
    ("T3-CTC12-B", 3, 12, 1, 1, 7999, 1999, 3999, None),
    ("T4-CTC12-B", 4, 12, 1, 1, 7999, 1999, 3999, None),
)
HOST = "5237c9c01949dff75c4fa81263f01f03e0678f45"
BASE = "4788cd7ee9b0e6662249b3bbff339ba742227084"


def require(ok, msg):
    if not ok:
        raise ValueError(msg)


def config(case):
    label,n,wgm,cs,div,top,oa,ob,phase = case
    a={1:0x80,2:0xB0,3:0x90,4:0xA0}[n]
    wide=n!=2
    mode_b={2:0,4:8,12:24}[wgm]
    low=0 if wide else 2
    clear=0x20 if n>=3 else 0xA0
    toggle=0x10 if n>=3 else 0x50
    ddrb={1:6,2:8,3:0,4:0}[n]
    ddrd={1:0,2:8,3:4,4:4}[n]
    portd=4 if n>=3 else 0
    cnt=a+(4 if wide else 2)
    oa_addr=a+(8 if wide else 3)
    ob_addr=a+(10 if wide else 4)
    flags=0x35+n
    mask=0x27 if wide else 7
    primary={1:2,2:4,3:6,4:6}[n]
    active=[primary] if n>=3 or ob>top else [primary,primary+1]
    static={primary+1:0} if ob>top else {}
    want={a:toggle|low,a+1:mode_b|cs,oa_addr:oa,ob_addr:ob,
          0x24:ddrb,0x2a:0x80|ddrd,0x2b:portd,0x43:0}
    return dict(label=label,n=n,a=a,mode_b=mode_b,cs=cs,top=top,oa=oa,ob=ob,
                cnt=cnt,oa_addr=oa_addr,ob_addr=ob_addr,flags=flags,mask=mask,
                icr=a+6 if wgm==12 else None,hold=1 if wide else 2,
                clear=clear|low,toggle=toggle|low,foc=64 if n>=3 else 192,
                ddrb=ddrb,ddrd=ddrd,portd=portd,primary=primary,active=active,
                static=static,phase=phase,want=want,
                hz=16000000/(2*div*(top+1)),
                flag_expect=0x26 if wgm==12 else (2 if ob>top else 6),
                flag_test_mask=0x27 if wgm==12 else 7)


class Trace:
    def __init__(self,path):
        self.times=[]
        self.states=[]
        self.edges=[[] for _ in range(8)]
        with Path(path).open(encoding="utf-8-sig",newline="") as f:
            reader=csv.DictReader(f)
            keys={k.strip().lower():k for k in (reader.fieldnames or [])}
            wanted=["time [s]"]+[f"channel {i}" for i in range(8)]
            require(all(k in keys for k in wanted),"CSV missing channel/time columns")
            for row in reader:
                t=float(row[keys[wanted[0]]])
                bits=tuple(int(row[keys[k]]) for k in wanted[1:])
                require(math.isfinite(t) and t>=0 and all(b in (0,1) for b in bits),"Invalid sample")
                if self.times:
                    require(t>self.times[-1],"Non-increasing CSV time")
                    for i,(before,after) in enumerate(zip(self.states[-1],bits)):
                        if before!=after:
                            self.edges[i].append((t,after))
                self.times.append(t)
                self.states.append(bits)
        require(bool(self.times),"Empty trace")
        marks=self.edges[7]
        require(self.states[0][7]==0 and len(marks)==2 and [v for _,v in marks]==[1,0],"Need exactly one complete MARK window")
        self.lo=marks[0][0]+.005
        self.hi=marks[1][0]-.005
        require(self.lo<self.hi and self.times[0]<=self.lo<self.hi<=self.times[-1],"Invalid MARK window")

    def inside(self,ch):
        return [(t,b) for t,b in self.edges[ch] if self.lo<=t<=self.hi]

    def static(self,ch,value):
        i=bisect.bisect_right(self.times,self.lo)-1
        require(self.states[i][ch]==value and not self.inside(ch),f"CH{ch} not stable at {value}")
        return {"level":value,"transitions":0}

    def periodic(self,ch,nominal):
        es=self.inside(ch)
        r=[t for t,b in es if b==1]
        require(len(r)>=3,f"CH{ch}: too few periods")
        fs=[t for t,b in es if b==0 and r[0]<=t<=r[-1]]
        periods=[b-a for a,b in zip(r,r[1:])]
        require(len(fs)==len(periods) and all(a<f<b for a,f,b in zip(r,fs,r[1:])),f"CH{ch}: falling edges not one per period")
        span=r[-1]-r[0]
        count=len(periods)
        mean=span/count
        hz=count/span
        duty=100*sum(f-a for a,f in zip(r,fs))/span
        require(abs(hz/nominal-1)<=.01,f"CH{ch}: frequency out of tolerance")
        require(abs(duty-50)<=2,f"CH{ch}: duty out of tolerance")
        require(all(abs(p-mean)<=max(1e-6,.005*mean) for p in periods),f"CH{ch}: nonuniform period")
        return dict(frequency_hz=hz,duty_percent=duty,periods=count,
                    min_period_s=min(periods),max_period_s=max(periods)),r

    def assess(self,active,static,nominal,phase):
        result={"marker_trimmed_s":[self.lo,self.hi],"channels":{},
                "transitions_all_channels":[len(self.inside(i)) for i in range(8)]}
        rises={}
        for ch in active:
            result["channels"][str(ch)],rises[ch]=self.periodic(ch,nominal)
        for ch,value in static.items():
            result["channels"][str(ch)]=self.static(ch,value)
        if phase is not None:
            a,b=active
            ma,mb=result["channels"][str(a)],result["channels"][str(b)]
            require(abs(mb["frequency_hz"]/ma["frequency_hz"]-1)<=.002,"A/B frequency ratio")
            offsets=[]
            for t in rises[b]:
                i=bisect.bisect_right(rises[a],t)-1
                if 0<=i<len(rises[a])-1:
                    offsets.append((t-rises[a][i])/(rises[a][i+1]-rises[a][i]))
            require(len(offsets)>=2 and all(abs((v-phase+.5)%1-.5)<=.005 for v in offsets),"A/B phase out of tolerance")
            result["phase_B_after_A"]={"expected_fraction":phase,"mean_fraction":sum(offsets)/len(offsets),
                                       "min_fraction":min(offsets),"max_fraction":max(offsets),"pairs":len(offsets)}
        return result


def self_test():
    """Synthetic traces only; does not import AVRPL, connect COM, or make HTTP calls."""
    def fixture(path,lag=250,static=False,broken=False):
        events={0:{},70000:{},10000:{7:1},60000:{7:0}}
        def put(t,ch,v):
            events.setdefault(t,{})[ch]=v
        if static:
            put(2000,2,1)
        else:
            for t in range(2000,68000,1000):
                put(t,2,1);put(t+500,2,0)
                put(t+lag,3,1)
                if not (broken and t==30000):
                    put(t+lag+500,3,0)
        levels=[0]*8
        with path.open("w",newline="",encoding="utf-8") as f:
            w=csv.writer(f)
            w.writerow(["Time [s]"]+[f"Channel {i}" for i in range(8)])
            for t,updates in sorted(events.items()):
                for ch,v in updates.items():levels[ch]=v
                w.writerow([t/1e6,*levels])
    def rejects(fn):
        try:fn()
        except ValueError:return
        raise AssertionError("Expected rejection")
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)/"synthetic.csv"
        fixture(p,250);Trace(p).assess([2,3],{},1000,.25)
        rejects(lambda:Trace(p).assess([2,3],{},1000,.75))
        rejects(lambda:Trace(p).assess([2],{3:0},1000,None))
        fixture(p,750);Trace(p).assess([2,3],{},1000,.75)
        fixture(p,static=True);Trace(p).assess([],{2:1,3:0},None,None)
        rejects(lambda:Trace(p).assess([],{2:0},None,None))
        fixture(p,broken=True);rejects(lambda:Trace(p).assess([2,3],{},1000,.25))
        p.write_text("Time [s],Channel 0\n0,0\n",encoding="utf-8")
        rejects(lambda:Trace(p))
    for case in CASES:
        c=config(case)
        assert c["hz"]==1000 and c["want"][c["a"]+1]==(c["mode_b"]|c["cs"])
        if c["n"]>=3:assert c["foc"]==64 and c["portd"]==4 and c["active"]==[6]
    assert config(CASES[1])["static"]=={3:0}
    assert config(CASES[2])["flag_expect"]==0x26
    print("SELF_TEST PASS: synthetic CSV analysis, negative tests, six case configurations")


def hardware(output):
    # The pinned R5.1 helper provides the already exercised HTTP/command transport.
    from run_r5_1 import Run, digest, utc

    class R52(Run):
        def __init__(self,folder):
            self.folder=folder
            self.token=None
            self.data={"lab":"NANO-03/R5.2","required_host_revision":HOST,
                       "transport_helper_revision":BASE,"started_utc":utc(),
                       "status":"INCOMPLETE","events":[],"captures":[],"checks":[]}
            self.save()

        def save(self):
            p=self.folder/"R5.2-report.json"
            tmp=p.with_suffix(".tmp")
            tmp.write_text(json.dumps(self.data,indent=2,ensure_ascii=False),encoding="utf-8")
            tmp.replace(p)

        def clear_flags(self,address,mask,testmask):
            self.check("W1C initial clear",int(self.cmd(f"C {address} {mask}"),0),0,testmask)
            self.check("TIFR after clear",self.read(address),0,testmask)

        def capture_case(self,label,n,primary,want,active,static,nominal,phase):
            response=self.api(op="capture",timer=n,apply=False)
            r=response["report"]
            dest=self.folder/label
            dest.mkdir()
            source=Path(response["folder"])
            summary={"label":label,"timer":n,"expected_registers":want,"expected_active":active,
                     "expected_static":static,"status":"INCOMPLETE"}
            self.data["captures"].append(summary)
            self.save()
            for name in ("capture.sal","digital.csv","report.json"):
                if (source/name).is_file():shutil.copy2(source/name,dest/name)
            require(r.get("origin")=="PHYSICAL_CAPTURE" and not r.get("error") and not r.get("command_error"),"Physical capture failed")
            p=r.get("configuration",{})
            require(p.get("timer")==n and p.get("channel")==primary and p.get("expected_hz") is None,"Unexpected capture preset")
            require(r.get("sample_rate")==2000000 and r.get("channels")==list(range(8)),"Capture channel/rate mismatch")
            require(r.get("readback_simultaneous") is False,"Missing sequential readback")
            for name in ("capture.sal","digital.csv"):
                file=dest/name
                a=r["artifacts"][name]
                require(file.stat().st_size==a["bytes"] and digest(file)==a["sha256"],"Capture artifact hash mismatch")
            require(json.loads((dest/"report.json").read_text(encoding="utf-8"))==r,"Capture report mismatch")
            rb={int(a,0):int(v,0) for a,v in r["register_readback"].items()}
            for a,v in want.items():self.check(f"capture readback 0x{a:02X}",rb.get(a),v)
            analysis=Trace(dest/"digital.csv").assess(active,static,nominal,phase)
            summary["analysis"]=analysis
            if active:
                m=analysis["channels"][str(primary)]
                require(r.get("status")=="MEASURED" and r.get("periods")==m["periods"] and math.isclose(r["frequency_hz"],m["frequency_hz"],rel_tol=1e-9) and math.isclose(r["duty_percent"],m["duty_percent"],abs_tol=1e-8),"Host/independent primary analysis mismatch")
            else:
                require(r.get("status")=="NOT_VERIFIED","Static primary unexpectedly measured as periodic")
            summary["status"]="CAPTURE_PASS"
            self.save()
            print(label, json.dumps(analysis["channels"],ensure_ascii=False),flush=True)
            if phase is not None:print("B after A (periods):",analysis["phase_B_after_A"],flush=True)
            return summary

        def periodic_case(self,c):
            n=c["n"];a=c["a"];b=a+1
            print("\n--- "+c["label"]+" ---",flush=True)
            self.cmd("STOP")
            self.check("TSM",int(self.cmd(f"H {c['hold']}"),0),0x80|c["hold"])
            self.wr(b,c["mode_b"])
            self.wr(a,c["clear"])
            self.cmd(f"F {n} {c['foc']}")
            self.wr(c["cnt"],0)
            if c["icr"] is not None:self.wr(c["icr"],c["top"])
            self.wr(c["oa_addr"],c["oa"]);self.wr(c["ob_addr"],c["ob"])
            self.clear_flags(c["flags"],c["mask"],c["flag_test_mask"])
            self.wr(a,c["toggle"])
            if c["portd"]:self.check("PD2 gate",int(self.cmd("M 43 4 4"),0),4)
            if c["ddrb"]:self.check("DDRB",int(self.cmd(f"M 36 {c['ddrb']} {c['ddrb']}"),0),c["ddrb"])
            if c["ddrd"]:self.check("DDRD",int(self.cmd(f"M 42 {c['ddrd']} {c['ddrd']}"),0),0x80|c["ddrd"])
            self.wr(b,c["mode_b"]|c["cs"])
            self.check("held TCNT",self.read(c["cnt"]),0)
            self.cmd("L")
            summary=self.capture_case(c["label"],n,c["primary"],c["want"],c["active"],c["static"],c["hz"],c["phase"])
            self.wr(b,c["mode_b"])
            self.check("TCNT within TOP",self.read(c["cnt"])<=c["top"],True)
            if c["icr"] is not None:self.check("ICR TOP retained",self.read(c["icr"]),c["top"])
            flags=self.read(c["flags"])
            self.check("CTC event flags",flags,c["flag_expect"],c["flag_test_mask"])
            summary["tifr_after_stop"]=flags
            self.cmd("STOP")
            summary["status"]="PASS"
            self.save()

        def foc_case(self):
            print("\n--- Timer1 stopped CTC4: COM / FOC / GPIO ---",flush=True)
            self.cmd("STOP")
            self.wr(0x81,8);self.wr(0x84,0x1234)
            self.wr(0x88,7999);self.wr(0x8a,3999)
            self.wr(0x80,0xA0);self.cmd("F 1 192")
            self.check("DDRB A/B",int(self.cmd("M 36 6 6"),0),6)
            self.clear_flags(0x36,0x27,7)
            def state(label,pins):
                self.check(label+" PINB",self.read(0x23),pins,6)
                self.check(label+" TCNT1",self.read(0x84),0x1234)
                self.check(label+" TIFR1 low flags",self.read(0x36),0,7)
            def static_capture(label,com,levels):
                want={0x80:com,0x81:8,0x88:7999,0x8a:3999,0x24:6,0x2a:0x80,0x2b:0,0x43:0}
                s=self.capture_case(label,1,2,want,[],levels,None,None)
                state(label,2*levels[2]+4*levels[3])
                s["status"]="PASS";self.save()
            state("initial clear",0)
            self.wr(0x80,0xD0) # SET A, TOGGLE B; CS=0.
            state("COM alone",0)
            self.cmd("F 1 128");state("FOC A set",2)
            self.cmd("F 1 64");state("FOC B toggle high",6)
            static_capture("T1-FOC-high",0xD0,{2:1,3:1})
            self.wr(0x80,0x90) # CLEAR A, TOGGLE B.
            self.check("PORTB1 high while OC connected",int(self.cmd("M 37 2 2"),0),2)
            state("PORT write overridden",6)
            self.cmd("F 1 128");state("FOC A clear",4)
            self.cmd("F 1 64");state("FOC B toggle low",0)
            static_capture("T1-FOC-low",0x90,{2:0,3:0})
            self.wr(0x80,0x10) # A disconnected -> GPIO latch high.
            state("COM A disconnected",2)
            self.cmd("F 1 128");state("FOC A while disconnected",2)
            static_capture("T1-GPIO-A-high",0x10,{2:1,3:0})
            self.check("DDR A disabled (register only)",int(self.cmd("M 36 2 0"),0),4)
            self.cmd("STOP")

    folder=output/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    run=R52(folder)
    try:
        run.preflight()
        for case in CASES:run.periodic_case(config(case))
        run.foc_case()
        run.cmd("STOP")
        run.data["status"]="PASS_R5_2_SELECTED_TESTS"
    except Exception as e:
        run.data["status"]="INCOMPLETE_OR_FAIL"
        run.data["error"]=str(e)
        print("STOPPED:",e,flush=True)
        print("No automatic retry. MCU may still run; inspect or reset if needed.",flush=True)
    finally:
        run.data["finished_utc"]=utc();run.save()
        archive=folder.with_suffix(".zip")
        with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob("*")):
                if p.is_file():z.write(p,p.relative_to(folder))
        print(run.data["status"],flush=True)
        print("RESULT_ARCHIVE:",archive,flush=True)
    return 0 if run.data["status"]=="PASS_R5_2_SELECTED_TESTS" else 1


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    g=parser.add_mutually_exclusive_group(required=True)
    g.add_argument("--self-test",action="store_true")
    g.add_argument("--run",action="store_true",help="Run on idle prepared hardware bench")
    parser.add_argument("--output",type=Path,default=Path.home()/"Desktop"/"NANO"/"AVR-Peripheral-Lab"/"R5.2-runs")
    args=parser.parse_args()
    if args.self_test:self_test();return 0
    return hardware(args.output)


if __name__=="__main__":
    raise SystemExit(main())
