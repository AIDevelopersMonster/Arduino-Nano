"""Pure calculations and CSV analysis; no device access on import."""
import csv
import math
from pathlib import Path

CLOCK = 16_000_000
DIVS = {0: [1,8,64,256,1024], 1: [1,8,64,256,1024],
        2: [1,8,32,64,128,256,1024], 3: [1,8,64,256,1024],
        4: [1,8,64,256,1024]}
CHANNEL = {0:0,1:2,2:4,3:6,4:6}

def choose_ctc(timer, hz):
    if type(timer) is not int or timer not in DIVS:
        raise ValueError("Timer must be 0..4")
    if type(hz) not in (int,float) or not math.isfinite(hz) or not 10 <= hz <= 10000:
        raise ValueError("Frequency must be 10..10000 Hz")
    wide = timer in (1,3,4)
    max_top = 65535 if wide else 255
    candidates = []
    for cs, div in enumerate(DIVS[timer],1):
        ideal = CLOCK/(2*div*hz)-1
        for top in {max(1,min(max_top,math.floor(ideal))),max(1,min(max_top,math.ceil(ideal)))}:
            actual = CLOCK/(2*div*(top+1))
            candidates.append((abs(actual/hz-1),div,top,cs,actual))
    error, div, top, cs, actual = min(candidates)
    return dict(timer=timer,requested_hz=hz,expected_hz=actual,relative_error=error,
                divider=div,top=top,cs=cs,channel=CHANNEL[timer],
                output="B" if timer>=3 else "A")

def preset_commands(timer, hz):
    """Stop/hold/reconfigure/release, no claim of rollback or USB atomicity."""
    p=choose_ctc(timer,hz)
    n=timer; a=[0x44,0x80,0xB0,0x90,0xA0][n]
    wide=n in (1,3,4)
    # First initialize the OC latch via CLEAR + force, with DDR still input.
    com_clear=0x20 if n>=3 else 0x80
    com_toggle=0x10 if n>=3 else 0x40
    foc=0x40 if n>=3 else 0x80
    pin_addr, pin_mask={0:(0x2A,0x40),1:(0x24,2),2:(0x24,8),3:(0x2A,4),4:(0x2A,4)}[n]
    cmd=["STOP","H 3",
         f"W {a} {com_clear}",f"F {n} {foc}",
         f"W {a+(4 if wide else 2)} 0",
         f"W {a+(8 if wide else 3)} {p['top']}",
         f"W {a+(10 if wide else 4)} {p['top']//2}",
         f"C {0x35+n} {0x27 if wide else 7}",
         f"W {a} {com_toggle|(0 if wide else 2)}",
         *([ "M 43 4 4" ] if n>=3 else []),
         f"M {pin_addr} {pin_mask} {pin_mask}",
         f"W {a+1} {p['cs']|(8 if wide else 0)}","L"]
    return p,cmd

def measure_csv(path, channel):
    """Measured values only from physical capture exported by Logic 2.
    Require one complete high marker window. Exclude 5 ms at each end.
    CSV format: Time [s], Channel 0, ... Channel 7.
    """
    if type(channel) is not int or not 0<=channel<=6:
        raise ValueError("Invalid signal channel")
    rises=[]; falls=[]; windows=[]; start=None; prev=None; last_t=None
    with Path(path).open("r",encoding="utf-8-sig",newline="") as f:
        reader=csv.DictReader(f)
        keys={k.strip().lower():k for k in (reader.fieldnames or [])}
        for key in ("time [s]",f"channel {channel}","channel 7"):
            if key not in keys: raise ValueError("Missing CSV column: "+key)
        for row in reader:
            t=float(row[keys["time [s]"]])
            sig=int(row[keys[f"channel {channel}"]])
            mark=int(row[keys["channel 7"]])
            if not math.isfinite(t) or (last_t is not None and t<last_t) or sig not in (0,1) or mark not in (0,1):
                raise ValueError("Invalid CSV sample")
            if prev is not None:
                if prev[1]==0 and mark==1: start=t
                if prev[1]==1 and mark==0 and start is not None:
                    windows.append((start,t));start=None
                if prev[0]==0 and sig==1:rises.append(t)
                if prev[0]==1 and sig==0:falls.append(t)
            prev=(sig,mark);last_t=t
    if len(windows)!=1 or start is not None:
        return {"status":"NOT_VERIFIED","reason":"Need one complete marker window"}
    lo,hi=windows[0][0]+0.005,windows[0][1]-0.005
    r=[x for x in rises if lo<=x<=hi]
    if len(r)<3 or r[-1]<=r[0]:
        return {"status":"NOT_VERIFIED","reason":"Fewer than two complete periods"}
    duration=r[-1]-r[0]; n=len(r)-1
    # Match exactly one falling edge in each complete period.
    fs=[x for x in falls if r[0]<=x<=r[-1]]
    duty=None
    if len(fs)==n and all(a<b<c for a,b,c in zip(r,fs,r[1:])):
        duty=100*sum(b-a for a,b in zip(r,fs))/duration
    return dict(status="MEASURED",frequency_hz=n/duration,period_s=duration/n,
                duty_percent=duty,periods=n,marker_start_s=windows[0][0],
                marker_end_s=windows[0][1])
