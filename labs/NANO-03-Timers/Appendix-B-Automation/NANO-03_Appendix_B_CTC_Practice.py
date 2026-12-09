"""NANO-03 Appendix B: new teaching example, not a historically accepted lab.
Default: offline tests. --run explicitly authorizes writes on prepared Monitor
0.1.1 + pinned host 5237c9c; no flashing, no direct COM access, no retries.
Place this file beside the exact pinned run_r5_1.py helper (4788cd7).
"""
import argparse
import datetime as dt
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import uuid

HELPER_BLOB = "cea13de5b738c128bbee00c3cc1ccd8b5e0de523"
HOST = "5237c9c01949dff75c4fa81263f01f03e0678f45"
CASES = ((1000, 7999), (2000, 3999))


def need(ok, message):
    if not ok:
        raise RuntimeError(message)


def check_report(r, hz, top):
    """Pure validation of a Timer1 CTC capture, no hardware access."""
    c = r.get("configuration", {})
    need(r.get("origin") == "PHYSICAL_CAPTURE", "Not a physical capture")
    need(r.get("status") == "MEASURED", "No valid measurement")
    need(not r.get("error") and not r.get("command_error"), "Capture error")
    need(r.get("sample_rate") == 2_000_000, "Wrong sample rate")
    need(r.get("channels") == list(range(8)), "Wrong channels")
    need(c.get("timer") == 1 and c.get("channel") == 2, "Wrong output")
    need(c.get("divider") == 1 and c.get("top") == top, "Wrong CTC plan")
    need(c.get("expected_hz") == hz, "Wrong expected frequency")
    need(r.get("readback_simultaneous") is False, "Missing readback scope")
    rb = {int(a, 0): int(v, 0) for a, v in r["register_readback"].items()}
    for a, expected, mask in ((0x80, 0x40, 0xFF), (0x81, 9, 0xFF),
                              (0x88, top, 0xFFFF), (0x8A, top//2, 0xFFFF),
                              (0x24, 2, 2), (0x43, 0, 0xFF)):
        need((rb[a] & mask) == expected, f"Readback {a:#x}")
    f, duty = r.get("frequency_hz"), r.get("duty_percent")
    need(type(f) in (int, float) and math.isfinite(f) and f > 0, "Bad frequency")
    need(type(duty) in (int, float) and math.isfinite(duty), "Bad duty")
    need(type(r.get("periods")) is int and r["periods"] >= 2, "Too few periods")
    need(abs(f/hz - 1) <= .01 and abs(duty - 50) <= 2, "Tolerance failed")
    need(r.get("ctc_criterion") == "PASS", "Host criterion not PASS")
    return f


def self_test():
    # Synthetic fixture only; never saved or described as physical evidence.
    import copy
    checks = 0
    for hz, top in CASES:
        need(16_000_000/(2*(top+1)) == hz, "Arithmetic")
        rb = {hex(a): hex(v) for a, v in ((0x80, 0x40), (0x81, 9),
                  (0x88, top), (0x8A, top//2), (0x24, 2), (0x43, 0))}
        fixture = dict(origin="PHYSICAL_CAPTURE", status="MEASURED",
            sample_rate=2_000_000, channels=list(range(8)),
            configuration=dict(timer=1, channel=2, divider=1, top=top,
                               expected_hz=hz),
            readback_simultaneous=False, register_readback=rb,
            frequency_hz=.996*hz, duty_percent=50.01, periods=200,
            ctc_criterion="PASS")
        check_report(fixture, hz, top)
        checks += 1
        for key, bad in (("origin", "SIMULATION"), ("periods", 1),
                         ("frequency_hz", hz*1.1), ("duty_percent", 60),
                         ("register_readback", {**rb, "0x81":"0x08"})):
            x = copy.deepcopy(fixture)
            x[key] = bad
            try:
                check_report(x, hz, top)
            except RuntimeError:
                checks += 1
            else:
                raise RuntimeError("Invalid fixture accepted: " + key)
    print(f"SELF_TEST PASS: {checks} synthetic cases; NO DEVICE ACCESS")


def hardware(output):
    helper = Path(__file__).with_name("run_r5_1.py")
    data = helper.read_bytes()
    blob = hashlib.sha1(f"blob {len(data)}\0".encode() + data).hexdigest()
    need(blob == HELPER_BLOB, "Wrong helper revision; preserve local file")
    from run_r5_1 import Run, OPENER, URL, utc, digest

    class Practice(Run):
        def save(self):
            p = self.folder / "B-CTC-report.json"
            tmp = p.with_suffix(".tmp")
            tmp.write_text(json.dumps(self.data, indent=2, ensure_ascii=False),
                           encoding="utf-8")
            tmp.replace(p)

    folder = output / (dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
                       + "-" + uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    r = Practice(folder)
    r.data.update(lab="NANO-03 Appendix B CTC practice", status="INCOMPLETE",
                  required_host_revision=HOST, helper_git_blob=blob,
                  script_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                  stop_confirmed=False)
    r.save()
    try:
        with OPENER.open(URL + "/", timeout=10) as f:
            m = re.search(r'const TOKEN="([A-Za-z0-9_-]+)"',
                          f.read().decode("utf-8"))
        need(m is not None, "Missing local token")
        r.token = m.group(1)
        need(r.api(op="status").get("connected"), "Monitor disconnected")
        r.check("identity", r.cmd("INFO"), "AVRPL/1 ATmega328PB 16000000")
        r.check("version", r.cmd("VERSION"), "0.1.1")
        r.check("synchronous ASSR", r.read(0xB6), 0)
        r.check("Timer0/1/2 powered", r.read(0x64), 0, 0x68)
        r.check("Timer3/4 powered", r.read(0x65), 0, 0x09)
        r.preflight()  # First mutation (STOP) after identity/clock checks.
        values = []
        for hz, top in CASES:
            x = r.api(op="capture", timer=1, hz=hz, apply=True)
            report = x["report"]
            source = Path(x["folder"])
            dest = folder / f"T1-{hz}Hz"
            dest.mkdir()
            r.data["captures"].append(dict(hz=hz, source_folder=str(source),
                                            artifact_directory=dest.name))
            r.save()
            for name in ("capture.sal", "digital.csv", "report.json"):
                if (source/name).is_file():
                    shutil.copy2(source/name, dest/name)
            for name in ("capture.sal", "digital.csv"):
                meta = report["artifacts"][name]
                p = dest/name
                need(p.stat().st_size == meta["bytes"] and
                     digest(p) == meta["sha256"], "Artifact mismatch: " + name)
            need(json.loads((dest/"report.json").read_text(encoding="utf-8"))
                 == report, "Report differs from API")
            values.append(check_report(report, hz, top))
            r.check(f"{hz} Hz selected criteria", True, True)
            r.cmd("STOP")
            for a in (0x44, 0x45, 0x80, 0x81, 0xB0, 0xB1, 0x90, 0x91,
                      0xA0, 0xA1, 0x43):
                r.check(f"STOP {a:#x}", r.read(a), 0)
            for a, mask in ((0x24, 0x0E), (0x2A, 0x7C), (0x2B, 0xFC)):
                r.check(f"STOP GPIO {a:#x}", r.read(a), 0, mask)
            r.data["stop_confirmed"] = True
            r.save()
            if hz != CASES[-1][0]:
                # No claim of STOP confirmation for a later, incomplete run.
                r.data["stop_confirmed"] = False
                r.save()
        ratio = values[1] / values[0]
        r.check("ratio within 0.2 percent", abs(ratio/2-1) <= .002, True)
        r.data.update(status="PASS_TEACHING_SELECTED_TESTS", ratio=ratio)
    except Exception as exc:
        r.data.update(status="INCOMPLETE_OR_FAIL", error=str(exc))
        print("STOPPED:", exc)
        print("No automatic retry. Inspect/reset; disconnect power if unsafe.")
    finally:
        r.data["finished_utc"] = utc()
        r.save()
        print(r.data["status"], "STOP confirmed:", r.data["stop_confirmed"])
        print("RESULT_DIRECTORY:", folder)
    return int(r.data["status"] != "PASS_TEACHING_SELECTED_TESTS")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    modes = p.add_mutually_exclusive_group()
    modes.add_argument("--self-test", action="store_true")
    modes.add_argument("--run", action="store_true")
    p.add_argument("--output", type=Path, default=Path.home()/"Desktop"/"NANO"/
                   "AVR-Peripheral-Lab"/"B-CTC-practice")
    args = p.parse_args()
    self_test()
    if args.run:
        raise SystemExit(hardware(args.output))
