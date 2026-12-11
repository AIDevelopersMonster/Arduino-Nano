"""NANO-04.3H H2: PCMSK2 selects PD2; PD3 is unmasked. No flash writes."""
import argparse
import csv
from decimal import Decimal
import datetime as dt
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


def need(ok, message):
    if not ok:
        raise RuntimeError(message)


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def analyse(path):
    edges = [[] for _ in range(8)]
    watched = (0, 2, 3, 4, 5, 6, 7)
    first = prev = None
    last = -1
    with Path(path).open(encoding="utf-8-sig", newline="") as f:
        rows = csv.reader(f)
        need(next(rows) == ["Time [s]"] + [f"Channel {n}" for n in range(8)],
             "Unexpected Logic 2 CSV header")
        for row in rows:
            need(len(row) == 9, "Invalid CSV row")
            q = Decimal(row[0]) * RATE
            need(q.is_finite() and q == q.to_integral_value(), "Off sample grid")
            t = int(q)
            values = tuple(map(int, row[1:]))
            need(t >= last and all(v in (0, 1) for v in values), "Invalid CSV values")
            if prev is None:
                first = values
                need(t == 0, "CSV must begin at zero")
            else:
                for ch, (a, b) in enumerate(zip(prev, values)):
                    if a != b:
                        edges[ch].append((t, b))
            prev, last = values, t
    need(first is not None and last > 0, "Empty capture")
    need(all(first[ch] == 0 for ch in watched), "Wrong initial levels")
    need(all(prev[ch] == int(ch in (0,4,5,6)) for ch in watched), "Wrong final levels")
    mark = edges[7]
    need([v for _, v in mark] == [1, 0, 1, 0], "Expected two MARK pulses")
    windows = [(mark[i][0], mark[i+1][0]) for i in (0, 2)]
    need(all(lo < hi for lo, hi in windows) and windows[0][1] < windows[1][0],
         "Invalid MARK windows")
    for ch in watched[:-1]:
        need(all(sum(lo < t < hi for lo, hi in windows) == 1 for t, _ in edges[ch]),
             f"CH{ch} transitions outside MARK")
    results = []
    for (lo, hi), gen_ch, pin_ch, irq_expected, name in zip(
            windows, (4,0), (5,6), (0,1), ("UNMASKED_PD3","MASKED_PD2")):
        selected = lambda ch: [(t, v) for t, v in edges[ch] if lo < t < hi]
        gen, pin, irq = selected(gen_ch), selected(pin_ch), selected(2)
        need(len(gen) == len(pin) == 1 and gen[0][1] == pin[0][1] == 1,
             name + ": expected one matching rising edge")
        need(abs(gen[0][0]-pin[0][0]) <= 2, name + ": generator/input mismatch")
        need(all(not selected(ch) for ch in (0,3,4,5,6) if ch not in (gen_ch,pin_ch)),
             name + ": unexpected transition on another input/reserve")
        need([v for _,v in irq] == ([1,0] if irq_expected else []),
             name + ": wrong D9 marker count")
        result = dict(phase=name,input_s=pin[0][0]/RATE,isr_markers=irq_expected)
        if irq_expected:
            need(pin[0][0] <= irq[0][0] < irq[1][0], name + ": marker ordering")
            result.update(marker_start_s=irq[0][0]/RATE,marker_end_s=irq[1][0]/RATE,
                          marker_delay_us=(irq[0][0]-pin[0][0])*1e6/RATE,
                          marker_width_us=(irq[1][0]-irq[0][0])*1e6/RATE)
        results.append(result)
    return dict(status="PASS", capture_duration_s=last/RATE, phases=results,
                CH1_reserved_transitions=len(edges[1]))


def hardware(port, output):
    folder = output / (dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
                       + "-" + uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    report = dict(origin="REAL_MCU_LOGIC2_H2", status="INCOMPLETE_OR_FAIL",
                  port=port, sample_rate=RATE, commands=[], snapshots=[], checks=[])
    for source in (Path(__file__), Path(__file__).with_name("preflight.py")):
        shutil.copy2(source, folder/source.name)
    report["script_sha256"] = sha(folder/Path(__file__).name)
    report["preflight_sha256"] = sha(folder/"preflight.py")
    report["firmware_source_revision"] = "a7e943624c47c69b6f4b8a85017c1646d1bc923c"
    identified = stopped = False
    try:
        import serial
        from saleae import automation
        with automation.Manager.connect(address="127.0.0.1", port=10430,
                                        connect_timeout_seconds=5) as manager:
            devices = [d for d in manager.get_devices(include_simulation_devices=False)
                       if not d.is_simulation]
            need(len(devices) == 1, "Exactly one physical Logic device required")
            report["logic_device_id"] = devices[0].device_id
            with serial.Serial(port, 38400, timeout=3, write_timeout=3,
                               bytesize=8, parity="N", stopbits=1,
                               xonxoff=False, rtscts=False, dsrdtr=False) as uart:
                time.sleep(2.5)
                uart.reset_input_buffer()
                m = Monitor(uart, report)
                try:
                    need(m.send("INFO") == IDENTITY and m.send("VERSION") == VERSION,
                         "Unexpected firmware")
                    identified = True
                    m.send("STOP")
                    m.send("LEVEL 0 0")
                    m.send("LEVEL 1 0")
                    m.snap("BASE", dict(I=0, PCICR=0, PCIFR=0, PCMSK2=0, PD23=0,
                                        EIMSK=0, DDRD=(0xCC,0xC0), DDRB=(0x0E,0x0E)))
                    m.send("CFG 4 100")
                    m.send("PCIE 1")
                    common = dict(PCICR=4, PCIFR=0, PCMSK2=4, EIMSK=0, capped=0,
                                  DDRD=(0xCC,0xC0), DDRB=(0x0E,0x0E))
                    m.snap("CONFIGURED", dict(**common, I=0, PD23=0, previous=0,
                                             changed=0, rising=0, falling=0,
                                             count=0, remaining=100))
                    cfg = automation.LogicDeviceConfiguration(
                        enabled_digital_channels=list(range(8)), digital_sample_rate=RATE)
                    timed = automation.CaptureConfiguration(
                        capture_mode=automation.TimedCaptureMode(duration_seconds=DURATION))
                    with manager.start_capture(device_id=devices[0].device_id,
                                               device_configuration=cfg,
                                               capture_configuration=timed) as cap:
                        err = None
                        try:
                            time.sleep(.25)
                            m.send("GLOBAL 1")
                            m.snap("ARMED", dict(**common, I=1, PD23=0, previous=0,
                                                changed=0, rising=0, falling=0,
                                                count=0, remaining=100))
                            m.send("MARK 1")
                            m.send("LEVEL 1 1")
                            m.snap("UNMASKED_PD3", dict(**common, I=1, PD23=8,
                                                       previous=0, changed=0, rising=0,
                                                       falling=0,count=0,remaining=100))
                            m.send("MARK 0")
                            time.sleep(.15)
                            m.send("MARK 1")
                            m.send("LEVEL 0 1")
                            m.snap("MASKED_PD2", dict(**common, I=1, PD23=12,
                                                     previous=12,changed=4,rising=4,
                                                     falling=0,count=1,remaining=99))
                            m.send("MARK 0")
                            time.sleep(.15)
                            m.send("GLOBAL 0")
                            m.snap("QUIESCENT", dict(**common, I=0, PD23=12,
                                                    previous=12,changed=4,rising=4,
                                                    falling=0,count=1,remaining=99))
                        except Exception as exc:
                            err = exc
                            if m.synced:
                                try:
                                    m.send("STOP")
                                    stopped = True
                                except Exception as cleanup:
                                    report["cleanup_error"] = str(cleanup)
                        cap.wait()
                        cap.save_capture(filepath=str(folder/"capture.sal"))
                        cap.export_raw_data_csv(directory=str(folder), digital_channels=list(range(8)))
                        if err:
                            raise err
                    m.send("STOP")
                    stopped = True
                    m.snap("STOP_FINAL", dict(I=0, PCICR=0, PCIFR=0, PCMSK2=0,
                                              EIMSK=0, count=1, remaining=0,
                                              DDRD=(0x4C,0), DDRB=(8,0)))
                finally:
                    if identified and not stopped and m.synced:
                        try:
                            m.send("STOP")
                            stopped = True
                        except Exception as exc:
                            report["cleanup_error"] = str(exc)
                    if identified and (not stopped or not m.synced):
                        report["safety_notice"] = "STOP unconfirmed or transport unknown: RESET board; no automatic retry"
        report["analysis"] = analyse(folder/"digital.csv")
        report["status"] = "H2_PASS"
        for phase in report["analysis"]["phases"]:
            print(phase["phase"], "D9 markers:", phase["isr_markers"],
                  "width us:", phase.get("marker_width_us"),
                  "delay us:", phase.get("marker_delay_us"), flush=True)
    except Exception as exc:
        report["error"] = str(exc)
        print("STOPPED:", exc, flush=True)
    finally:
        if "safety_notice" in report:
            print(report["safety_notice"], flush=True)
        report["artifacts"] = {p.name: dict(bytes=p.stat().st_size, sha256=sha(p))
                               for p in (folder/"capture.sal", folder/"digital.csv") if p.is_file()}
        (folder/"report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
        archive = folder.with_suffix(".zip")
        with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED) as z:
            for p in sorted(folder.iterdir()):
                if p.is_file():
                    z.write(p, p.name)
        print(report["status"], f"{sum(x['pass'] for x in report['checks'])}/{len(report['checks'])} checks", flush=True)
        print("RESULT_ARCHIVE=" + str(archive), flush=True)
    return int(report["status"] != "H2_PASS")


def self_test():
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)/"digital.csv"
        changes = [(100,7,1),(200,4,1),(200,5,1),(300,7,0),
                   (400,7,1),(500,0,1),(500,6,1),(504,2,1),(526,2,0),(600,7,0)]
        def write(events):
            values = [0]*8
            with path.open("w", newline="") as f:
                w = csv.writer(f)
                w.writerow(["Time [s]"]+[f"Channel {n}" for n in range(8)])
                w.writerow(["0"]+values)
                for t in sorted(set(t for t,_,_ in events)):
                    for _,ch,v in (e for e in events if e[0]==t):
                        values[ch] = v
                    w.writerow([str(Decimal(t)/RATE)]+values)
                w.writerow(["0.001"]+values)
        write(changes)
        need(analyse(path)["status"] == "PASS", "Valid synthetic capture rejected")
        negatives = [[e for e in changes if e[1]!=2],
                     changes+[(204,2,1),(226,2,0)],
                     changes+[(350,2,1),(360,2,0)],
                     [e for e in changes if e[1]!=5]]
        for events in negatives:
            write(events)
            try:
                analyse(path)
            except RuntimeError:
                continue
            raise RuntimeError("Invalid synthetic capture accepted")
        print("SELFTEST PASS: 1 valid + 4 rejected invalid captures (synthetic only)")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--port", default="COM4")
    p.add_argument("--output", type=Path, default=Path.home()/"Desktop"/"NANO"/"AVR-PCINT-Lab"/"H2-runs")
    p.add_argument("--self-test", action="store_true")
    p.add_argument("--run", action="store_true")
    a = p.parse_args()
    if a.self_test:
        self_test()
    elif a.run:
        raise SystemExit(hardware(a.port,a.output))
    else:
        p.error("Select --self-test or --run")
