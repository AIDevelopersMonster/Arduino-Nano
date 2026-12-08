#!/usr/bin/env python3
"""NANO-03 R5.1. Uses existing AVRPL host API; never opens serial or flashes.
Run only with the verified 0.1.1 monitor, idle Logic 2 and no other GUI clients.
"""
import argparse
import datetime as dt
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import time
import urllib.request
import uuid
import zipfile

URL = "http://127.0.0.1:8765"
HOST_REVISION = "5237c9c01949dff75c4fa81263f01f03e0678f45"
OPENER = urllib.request.build_opener(urllib.request.ProxyHandler({}))
TIMER = {
    1: dict(a=0x80,b=0x81,cnt=0x84,ocr_a=0x88,ocr_b=0x8A,flags=0x36,
            flagmask=0x27,top=65536,hold=1,ddr=2,channel=2),
    2: dict(a=0xB0,b=0xB1,cnt=0xB2,ocr_a=0xB3,ocr_b=0xB4,flags=0x37,
            flagmask=7,top=256,hold=2,ddr=8,channel=4),
}
CASES = [(2,3,32,"T2-N32"),(2,5,128,"T2-N128"),(1,1,1,"T1-N1")]

def utc():
    return dt.datetime.now(dt.timezone.utc).isoformat()

def hz(timer, div):
    return 16000000/(2*div*TIMER[timer]["top"])

def hexv(x):
    return f"0x{x:04X}"

def digest(p):
    with p.open("rb") as f:
        return hashlib.file_digest(f,"sha256").hexdigest()

def validate_capture(r, n, cs, div):
    t=TIMER[n]
    p=r.get("configuration",{})
    if (r.get("origin")!="PHYSICAL_CAPTURE" or r.get("status")!="MEASURED"
        or r.get("error") or r.get("command_error") or p.get("timer")!=n
        or p.get("channel")!=t["channel"] or p.get("expected_hz") is not None
        or r.get("sample_rate")!=2000000 or r.get("channels")!=list(range(8))
        or r.get("readback_simultaneous") is not False):
        raise RuntimeError("Physical capture incomplete or wrong configuration")
    rb={int(a,0):int(v,0) for a,v in r["register_readback"].items()}
    want={t["a"]:0x40,t["b"]:cs,t["ocr_a"]:t["top"]//4,
          t["ocr_b"]:3*t["top"]//4,0x24:t["ddr"],0x2a:0x80,0x2b:0,0x43:0}
    if any(rb.get(a)!=v for a,v in want.items()):
        raise RuntimeError("Post-window configuration readback differs from plan")
    f=r["frequency_hz"]; duty=r["duty_percent"]
    if not isinstance(f,(int,float)) or not math.isfinite(f) or f<=0:
        raise RuntimeError("Invalid measured frequency")
    if not isinstance(duty,(int,float)) or not math.isfinite(duty):
        raise RuntimeError("Missing or invalid duty measurement")
    if r["periods"]<2:
        raise RuntimeError("Insufficient full periods")
    nominal=hz(n,div)
    return dict(expected_hz=nominal,measured_hz=f,duty_percent=duty,
                periods=r["periods"],frequency_error=f/nominal-1,
                pass_frequency=abs(f/nominal-1)<=.01,
                pass_duty=abs(duty-50)<=2)

class Run:
    def __init__(self, folder):
        self.folder=folder
        self.data={"lab":"NANO-03/R5.1","required_host_revision":HOST_REVISION,
                   "actual_host_revision":"operator prerequisite; API does not expose commit",
                   "started_utc":utc(),"status":"INCOMPLETE","events":[],"captures":[],"checks":[]}
        self.token=None
        self.save()

    def save(self):
        p=self.folder/"R5.1-report.json"
        tmp=p.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.data,indent=2,ensure_ascii=False),encoding="utf-8")
        tmp.replace(p)

    def api(self, **args):
        req=urllib.request.Request(URL+"/api",data=json.dumps(args).encode("utf-8"),
            headers={"Content-Type":"application/json","Origin":URL,"X-Lab-Token":self.token},
            method="POST")
        event={"utc":utc(),"request":args}
        self.data["events"].append(event)
        self.save()
        try:
            with OPENER.open(req,timeout=45) as f:
                obj=json.load(f)
            if obj.get("ok") is not True:
                raise RuntimeError("Host rejected request")
            result=obj["result"]
            # Capture JSON retained separately, avoid duplicating device ID in event summary.
            event["response"]=({"folder":result["folder"],"status":result["report"].get("status")}
                               if args["op"]=="capture" else result)
            self.save()
            return result
        except Exception as exc:
            event["error"]=str(exc)
            self.save()
            raise

    def cmd(self, cmd):
        answer=self.api(op="command",command=cmd)["reply"]
        print(f"{cmd:22} -> {answer or 'OK'}",flush=True)
        return answer

    def read(self,a):
        return int(self.cmd(f"R {a}"),0)

    def check(self,name,actual,expected,mask=None):
        ok=(actual if mask is None else actual&mask)==expected
        self.data["checks"].append(dict(name=name,actual=actual,expected=expected,
                                       mask=mask,passed=ok))
        self.save()
        if not ok:
            raise RuntimeError("Check failed: "+name)

    def wr(self,a,v):
        self.check("write readback "+hexv(a),int(self.cmd(f"W {a} {v}"),0),v)

    def clear(self,a,mask,expected):
        self.check("W1C "+hexv(a)+" mask "+hexv(mask),
                   int(self.cmd(f"C {a} {mask}"),0),expected,7)
        self.check("independent flag read "+hexv(a),self.read(a),expected,7)

    def preflight(self):
        with OPENER.open(URL+"/",timeout=10) as f:
            html=f.read().decode("utf-8")
        match=re.search(r'const TOKEN="([A-Za-z0-9_-]+)"',html)
        if not match:
            raise RuntimeError("Expected local AVRPL GUI/token not found")
        self.token=match.group(1)
        if not self.api(op="status").get("connected"):
            raise RuntimeError("Connect verified monitor first using existing Lab GUI")
        self.check("identity",self.cmd("INFO"),"AVRPL/1 ATmega328PB 16000000")
        self.check("firmware",self.cmd("VERSION"),"0.1.1")
        # No writes before identity/version checks.
        self.cmd("STOP")
        for a in (0x45,0x81,0xB1,0x91,0xA1):
            self.check("clock stopped "+hexv(a),self.read(a),0,7)
        for a in (0x6E,0x6F,0x70,0x71,0x72):
            self.check("interrupt mask disabled "+hexv(a),self.read(a),0)
        self.check("Timer2 sync and no update-busy",self.read(0xB6),0)

    def word_test(self):
        print("\n--- 16-bit stopped counters ---",flush=True)
        pairs=[(1,0x84,0x1357),(3,0x94,0x2468),(4,0xA4,0x9ABC)]
        for n,a,pattern in pairs:
            for v in (0x12FF,0x1300,pattern):
                self.wr(a,v)
                self.check(f"TCNT{n} stopped 16-bit {hexv(v)}",self.read(a),v)
        for n,a,pattern in pairs:
            self.check(f"TCNT{n} independent address",self.read(a),pattern)

    def normal(self,n,cs,div,label):
        t=TIMER[n]
        print("\n--- "+label+" Normal ---",flush=True)
        self.cmd("STOP")
        self.check("TSM group",int(self.cmd(f"H {t['hold']}"),0),0x80|t["hold"])
        self.wr(t["a"],0x80)
        self.cmd(f"F {n} 128") # Initialize output latch CLEAR; not a separate FOC test.
        self.wr(t["a"],0x40) # Normal WGM=0, toggle OCnA.
        self.wr(t["cnt"],0)
        self.wr(t["ocr_a"],t["top"]//4)
        self.wr(t["ocr_b"],3*t["top"]//4)
        self.clear(t["flags"],t["flagmask"],0)
        self.check("DDR output enabled",int(self.cmd(f"M 36 {t['ddr']} {t['ddr']}"),0),t["ddr"])
        self.wr(t["b"],cs)
        self.check("held counter",self.read(t["cnt"]),0)
        self.cmd("L")
        result=self.api(op="capture",timer=n,apply=False)
        r=result["report"]
        dest=self.folder/label
        dest.mkdir()
        source=Path(result["folder"])
        for name in ("capture.sal","digital.csv","report.json"):
            src=source/name
            if src.is_file():
                shutil.copy2(src,dest/name)
        summary=dict(label=label,timer=n,divider=div,source_folder=str(source),
                     artifact_directory=label,status="INCOMPLETE")
        self.data["captures"].append(summary)
        self.save()
        for name in ("capture.sal","digital.csv"):
            p=dest/name
            a=r["artifacts"][name]
            if p.stat().st_size!=a["bytes"] or digest(p)!=a["sha256"]:
                raise RuntimeError("Capture artifact integrity mismatch: "+name)
        if json.loads((dest/"report.json").read_text(encoding="utf-8"))!=r:
            raise RuntimeError("Capture JSON differs from API result")
        summary.update(validate_capture(r,n,cs,div))
        # Stop just this clock before verifying flags, preventing reassertion.
        self.wr(t["b"],0)
        first=self.read(t["cnt"])
        time.sleep(.1)
        self.check("TCNT stable after CS=0",self.read(t["cnt"]),first)
        self.check("TOV/OCF A/OCF B set after Normal cycles",self.read(t["flags"]),7,7)
        for mask,expected in ((1,6),(2,4),(4,0)):
            self.clear(t["flags"],mask,expected)
        summary["status"]="PASS" if summary["pass_frequency"] and summary["pass_duty"] else "FAIL"
        self.save()
        self.cmd("STOP")
        print(f"{label}: {summary['measured_hz']:.6f} Hz, {summary['duty_percent']:.6f}% {summary['status']}",flush=True)
        if summary["status"]!="PASS":
            raise RuntimeError("Normal waveform criterion failed")

    def execute(self):
        self.preflight()
        self.word_test()
        for case in CASES:
            self.normal(*case)
        a,b,_=self.data["captures"]
        ratio=a["measured_hz"]/b["measured_hz"]
        self.check("Timer2 divider ratio within 0.2 percent",abs(ratio/4-1)<=.002,True)
        self.data["timer2_frequency_ratio"]=ratio
        self.cmd("STOP")
        self.data["status"]="PASS_R5_1_SELECTED_TESTS"

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run",action="store_true",help="authorize STOP and selected timer-register experiments")
    parser.add_argument("--output",type=Path,default=Path.home()/"Desktop"/"NANO"/"AVR-Peripheral-Lab"/"R5.1-runs")
    args=parser.parse_args()
    if not args.run:
        parser.error("Use --run only on the prepared idle laboratory bench. No MCU flash write.")
    folder=args.output/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    run=Run(folder)
    try:
        run.execute()
    except Exception as e:
        run.data["status"]="INCOMPLETE_OR_FAIL"
        run.data["error"]=str(e)
        print("STOPPED: "+str(e),flush=True)
        print("Do not retry automatically. MCU may still be running; inspect/reset if needed.",flush=True)
    finally:
        run.data["finished_utc"]=utc()
        run.save()
        archive=folder.with_suffix(".zip")
        with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob("*")):
                if p.is_file():
                    z.write(p,p.relative_to(folder))
        print(run.data["status"],flush=True)
        print("RESULT_ARCHIVE:",archive,flush=True)
    return 0 if run.data["status"]=="PASS_R5_1_SELECTED_TESTS" else 1

if __name__=="__main__":
    raise SystemExit(main())
