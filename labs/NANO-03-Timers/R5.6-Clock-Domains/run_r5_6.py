#!/usr/bin/env python3
"""R5.6: Timer2 synchronous divider sweep + a teaching model of ASSR writes."""
import argparse
import datetime as dt
import json
from pathlib import Path
import re
import uuid
import zipfile

DIV = {1:1, 2:8, 3:32, 4:64, 5:128, 6:256, 7:1024}
CLOCK = 16_000_000
WATCH = 32768
CASES = (7, 6, 4, 2, 1)  # /32 and /128 already accepted in R5.1
MASK = {"TCNT2":16, "OCR2A":8, "OCR2B":4, "TCCR2A":2, "TCCR2B":1}


def need(ok, message):
    if not ok:
        raise ValueError(message)


def normal_hz(source, cs):
    return source / (2 * DIV[cs] * 256) if cs else 0


class AsyncWrites:
    """Illustrative transfer only; no oscillator, counter or sleep simulation."""
    def __init__(self):
        self.active = dict.fromkeys(MASK, 0)
        self.pending = {}

    @property
    def assr(self):
        return 0x20 | sum(MASK[r] for r in self.pending)

    def write(self, reg, value):
        need(reg in MASK and 0 <= value <= 255, "Bad model write")
        # Teaching guard; silicon behaviour of a write while busy is not modelled.
        need(reg not in self.pending, "Wait for this register's busy flag")
        self.pending[reg] = (value, 2)

    def edge(self):
        for reg, (value, left) in list(self.pending.items()):
            if left == 1:
                self.active[reg] = value
                del self.pending[reg]
            else:
                self.pending[reg] = (value, left-1)


def self_test():
    need([normal_hz(CLOCK, c) for c in range(1,8)] ==
         [31250,3906.25,976.5625,488.28125,244.140625,122.0703125,30.517578125], "CS table")
    need(normal_hz(CLOCK,0)==0 and 256*DIV[5]/WATCH==1, "STOP/RTC formula")
    a=AsyncWrites(); a.write("TCNT2",17); a.write("OCR2A",127)
    need(a.assr==0x38 and a.active["TCNT2"]==0, "Initial busy state")
    a.edge(); need(a.assr==0x38, "First TOSC edge")
    a.write("TCCR2B",5); need(a.assr==0x39, "Independent register write")
    try:
        a.write("TCNT2",18)
    except ValueError:
        pass
    else:
        raise AssertionError("Busy overwrite must be rejected by teaching model")
    a.edge(); need(a.assr==0x21 and a.active["TCNT2"]==17 and a.active["OCR2A"]==127,
                   "Independent transfers after second edge")
    a.edge(); need(a.assr==0x20 and a.active["TCCR2B"]==5, "Last transfer")
    print("SELF_TEST PASS: CS/RTC arithmetic and 6 ASSR model checks",flush=True)


def show_model():
    print("MODEL ONLY - not physical measurements")
    print("CS   divider   Normal OC2A Hz (16 MHz)   overflow s (32768 Hz)")
    for cs,n in DIV.items():
        print(f"{cs:2d} {n:9d} {normal_hz(CLOCK,cs):22.9f} {256*n/WATCH:23.9f}")
    a=AsyncWrites()
    def show(label):
        print(f"{label:25s} ASSR=0x{a.assr:02X} active={a.active}")
    show("initial")
    a.write("TCNT2",17); a.write("OCR2A",127); show("CPU writes two registers")
    a.edge(); show("TOSC edge #1")
    a.write("TCCR2B",5); show("CPU writes TCCR2B")
    a.edge(); show("TOSC edge #2")
    a.edge(); show("TOSC edge #3")


def hardware(output):
    from run_r5_1 import Run, OPENER, URL, utc
    class R56(Run):
        def save(self):
            p=self.folder/"R5.6-report.json"; tmp=p.with_suffix(".tmp")
            tmp.write_text(json.dumps(self.data,indent=2,ensure_ascii=False),encoding="utf-8")
            tmp.replace(p)

        def clock_guard(self):
            self.check("ASSR synchronous, no pending writes",self.read(0xB6),0)
            self.check("PRTIM2 clear (read-only)",self.read(0x64),0,0x40)

        def execute(self):
            # Read-only identity and clock guard BEFORE the helper's first STOP.
            with OPENER.open(URL+"/",timeout=10) as f:
                html=f.read().decode("utf-8")
            match=re.search(r'const TOKEN="([A-Za-z0-9_-]+)"',html)
            need(match is not None,"Lab Service token missing")
            self.token=match.group(1)
            need(self.api(op="status").get("connected"),"Connect monitor first")
            self.check("identity",self.cmd("INFO"),"AVRPL/1 ATmega328PB 16000000")
            self.check("firmware",self.cmd("VERSION"),"0.1.1")
            self.clock_guard()
            self.preflight()
            for cs in CASES:
                self.clock_guard()
                self.normal(2,cs,DIV[cs],f"T2-N{DIV[cs]}")
                self.clock_guard()
            scaled=[r["measured_hz"]*r["divider"] for r in self.data["captures"]]
            ratio=max(scaled)/min(scaled)
            self.check("new divider ratios within 0.2 percent",ratio<=1.002,True)
            self.data["scaled_frequency_ratio"]=ratio
            self.cmd("STOP")
            self.data["status"]="PASS_R5_6_SYNC_SELECTED_TESTS"

    folder=output/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    run=R56(folder)
    run.data.update(lab="NANO-03/R5.6",transport_revision="4788cd7ee9b0e6662249b3bbff339ba742227084",
                    scope="SYNCHRONOUS ONLY",async_hardware="NOT_RUN",rtc_hardware="NOT_RUN",
                    prr_write="NOT_RUN",reused_cases="R5.1 /32 and /128; not new captures")
    run.save()
    try:
        run.execute()
    except Exception as e:
        run.data.update(status="INCOMPLETE_OR_FAIL",error=str(e))
        print("STOPPED:",e,"\nNo automatic retry. Inspect/reset if MCU state is unknown.",flush=True)
    finally:
        run.data["finished_utc"]=utc(); run.save()
        archive=folder.with_suffix(".zip")
        with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.rglob("*")):
                if p.is_file(): z.write(p,p.relative_to(folder))
        print(run.data["status"],"\nRESULT_ARCHIVE:",archive,flush=True)
    return int(run.data["status"]!="PASS_R5_6_SYNC_SELECTED_TESTS")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    g=p.add_mutually_exclusive_group(required=True)
    g.add_argument("--self-test",action="store_true"); g.add_argument("--model",action="store_true"); g.add_argument("--run",action="store_true")
    p.add_argument("--output",type=Path,default=Path.home()/"Desktop"/"NANO"/"AVR-Peripheral-Lab"/"R5.6-runs")
    args=p.parse_args()
    self_test()
    if args.model: show_model()
    if args.run: raise SystemExit(hardware(args.output))
