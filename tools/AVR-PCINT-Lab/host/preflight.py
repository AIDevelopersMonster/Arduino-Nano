"""NANO-04.3H H0.1: serial identity and loopback preflight. No ISR enabled globally."""
import argparse
import json
import re
import time
from pathlib import Path

FIELDS = "I PCICR PCIFR PCMSK2 PIND_RAW PD23 previous changed rising falling count remaining capped EIMSK DDRD DDRB".split()
IDENTITY = "AVRPCINT/1 ATmega328PB 16000000"
VERSION = "0.1.0"


class Monitor:
    def __init__(self, port, report):
        self.port = port
        self.report = report
        self.seq = 0
        self.synced = True

    def send(self, command):
        self.seq += 1
        frame = f"{self.seq} {command}\n"
        item = {"seq": self.seq, "command": command}
        self.report["commands"].append(item)
        self.synced = False
        self.port.write(frame.encode("ascii"))
        raw = self.port.readline()
        item["raw_hex"] = raw.hex()
        if not raw.endswith(b"\n"):
            raise RuntimeError(f"Timeout or incomplete response: {command}")
        line = raw.decode("ascii").strip()
        item["reply"] = line
        m = re.fullmatch(r"(\d+) (OK|ERR)(?: (.*))?", line)
        if not m or int(m[1]) != self.seq:
            raise RuntimeError(f"Invalid sequence or frame: {line!r}")
        self.synced = True
        if m[2] != "OK":
            raise RuntimeError(f"Monitor rejected {command}: {line}")
        return m[3] or ""

    def snap(self, stage, expected):
        raw = self.send("SNAP").split()
        if len(raw) != len(FIELDS) or any(not re.fullmatch(r"\d+", s) for s in raw):
            raise RuntimeError("Invalid SNAP payload")
        got = dict(zip(FIELDS, map(int, raw)))
        self.report["snapshots"].append({"stage": stage, "values": got})
        for field, value in expected.items():
            actual = got[field]
            if isinstance(value, tuple):
                mask, want = value
                match = actual & mask == want
            else:
                match = actual == value
            self.report["checks"].append({"stage": stage, "field": field,
                                           "expected": value, "actual": actual, "pass": match})
            if not match:
                raise RuntimeError(f"{stage}: {field}: expected {value}, got {actual}")
        print(f"{stage}: PD23={got['PD23']:#04x} PCICR={got['PCICR']:#04x} PCIFR={got['PCIFR']:#04x} count={got['count']}", flush=True)
        return got


def run(port, report):
    m = Monitor(port, report)
    identified = False
    stopped = False
    base = {"I": 0, "PCICR": 0, "PCIFR": 0, "PCMSK2": 0, "EIMSK": 0, "count": 0}
    try:
        if m.send("INFO") != IDENTITY or m.send("VERSION") != VERSION:
            raise RuntimeError("Unexpected firmware: do not send control commands")
        identified = True
        m.send("STOP")
        m.snap("STOP_INITIAL", {**base, "remaining": 0, "DDRD": (0x4c, 0), "DDRB": (8, 0)})
        # Both masks and global IRQ stay disabled throughout loopback checks.
        m.send("LEVEL 0 0")
        stopped = False
        m.send("LEVEL 1 0")
        levels = {**base, "DDRD": (0x4c, 0x40), "DDRB": (8, 8)}
        m.snap("LOW_LOW", {**levels, "PD23": 0})
        for command, stage, value in [
            ("LEVEL 0 1", "HIGH_LOW", 4),
            ("LEVEL 1 1", "HIGH_HIGH", 12),
            ("LEVEL 0 0", "LOW_HIGH", 8),
            ("LEVEL 1 0", "LOW_LOW_AGAIN", 0),
        ]:
            m.send(command)
            m.snap(stage, {**levels, "PD23": value})
        m.send("CFG 4 100")
        cfg = {"I": 0, "PCICR": 0, "PCIFR": 0, "PCMSK2": 4, "PD23": 0,
               "previous": 0, "changed": 0, "rising": 0, "falling": 0,
               "count": 0, "remaining": 100, "capped": 0, "EIMSK": 0}
        m.snap("CFG", cfg)
        m.send("PCIE 1")
        m.snap("PCIE_WITH_CLI", {**cfg, "PCICR": 4})
        m.send("STOP")
        m.snap("STOP_FINAL", {**base, "remaining": 0, "DDRD": (0x4c, 0), "DDRB": (8, 0)})
        stopped = True
        report["status"] = "PREFLIGHT_PASS"
    finally:
        if identified and not stopped and m.synced:
            try:
                m.send("STOP")
                report["cleanup"] = "STOP acknowledged"
            except Exception as exc:
                report["cleanup"] = f"UNKNOWN: {exc}; RESET or power off"
        elif not stopped:
            report["cleanup"] = "No further commands sent; RESET or power off if state unknown"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="COM4")
    parser.add_argument("--report", default="preflight.json")
    args = parser.parse_args()
    report = {"origin": "REAL_MCU_UART_PREFLIGHT", "status": "INCOMPLETE_OR_FAIL",
              "port": args.port, "commands": [], "snapshots": [], "checks": []}
    try:
        import serial
        with serial.Serial(args.port, 38400, timeout=3, write_timeout=3,
                           bytesize=8, parity="N", stopbits=1,
                           xonxoff=False, rtscts=False, dsrdtr=False) as port:
            # Opening USB-UART can reset Nano; allow bootloader to finish.
            time.sleep(2.5)
            port.reset_input_buffer()
            run(port, report)
    except Exception as exc:
        report["error"] = str(exc)
        print(f"PREFLIGHT FAILED: {exc}", flush=True)
        print("Do not retry an unknown command. Inspect report, RESET or power off if needed.", flush=True)
    finally:
        Path(args.report).write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"{report['status']}: {sum(c['pass'] for c in report['checks'])}/{len(report['checks'])} checks", flush=True)
    return 0 if report["status"] == "PREFLIGHT_PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
