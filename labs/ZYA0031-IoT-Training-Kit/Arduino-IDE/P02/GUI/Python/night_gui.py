#!/usr/bin/env python3
"""
KONTAKTS | NANO-P02 NIGHT/1 — Python / Tkinter GUI
Ночной энергосберегающий светофор (Sleep + WDT + ADC LDR + I2C DS1307Z)

Вкладки:
  1. «Работа, часы и калибровка (NIGHT/1)» — режимы, политика участия часов и фоторезистора,
     синхронизация DS1307Z с ПК, живая шкала и калибровка фоторезистора RG1, управление сном
     (PWRDOWN / IDLE), мнемосхема R/Y/G и журнал UART0.
  2. «Прошивка и инструменты» — автопоиск arduino-cli, Arduino IDE и avrdude,
     сборка/прошивка NANO_P02_NightSleep.ino с автоматическим освобождением COM-порта.
"""

from __future__ import annotations

import datetime
import glob
import os
import queue
import re
import shutil
import subprocess
import threading
import time
import tkinter as tk
from dataclasses import dataclass
from tkinter import filedialog, messagebox, ttk
from typing import Dict, List, Optional, Tuple

try:
    import serial
    from serial.tools import list_ports
    HAS_SERIAL = True
except Exception:
    serial = None
    list_ports = None
    HAS_SERIAL = False


DEFAULT_FQBN = (
    "MiniCore:avr:328:variant=modelPB,clock=16MHz_external,"
    "BOD=2v7,eeprom=keep,LTO=Os_flto,bootloader=uart0,baudrate=115200"
)
DEFAULT_BAUD = 115200


# ===================== Чистая логика протокола NIGHT/1 (unit-тестируется) =====================

STATE_RE = re.compile(
    r"^STATE\s+(SMART|AUTO|NIGHT|MANUAL)\s+(DAY_AUTO|WAKE_AUTO|NIGHT_SLEEP|MANUAL)\s+"
    r"(\S+)\s+([01]{3})\s+SLP=(PWRDOWN|IDLE)\s+POL=(AND|OR|LDR|RTC)\s+"
    r"NIGHT=([01])\s+DARK=([01])\s+RTCN=([01])\s+LDR=(\d+)\s+TH=(\d+)/(\d+)\s+"
    r"RTC=(\S+)\s+WIN=(\d+)-(\d+)\s+CYC=(\d+)/(\d+)\s+BASE=(\d+)\s+"
    r"BEEP=([01])\s+WDT=(\d+)\s+WAKES=(\d+)\s+T=(\d+)$"
)

SENSOR_RE = re.compile(
    r"^SENSOR\s+RAW=(\d+)\s+LDR=(\d+)\s+SIMLDR=(-?\d+)\s+DARK=([01])\s+TH=(\d+)/(\d+)\s+"
    r"RTC=(OK|HALTED|ABSENT)\s+(\d{4}-\d{2}-\d{2})\s+(\d{2}:\d{2}:\d{2})\s+"
    r"SIMH=(-?\d+)\s+RTCN=([01])\s+WIN=(\d+)-(\d+)\s+POL=(AND|OR|LDR|RTC)\s+"
    r"NIGHT=([01])\s+T=(\d+)$"
)

EV_PHASE_RE = re.compile(r"^EV\s+(\S+)\s+([01]{3})\s+STEP=(\d+)/(\d+)\s+T=(\d+)$")
EV_SLEEP_RE = re.compile(r"^EV\s+SLEEP_ENTER\s+(PWRDOWN|IDLE)\s+LDR=(\d+)\s+NIGHT=([01])\s+T=(\d+)$")
EV_WAKE_RE = re.compile(r"^EV\s+WAKE\s+(BTN|UART|DAY)\b(.*)$")
RTC_GET_RE = re.compile(r"^RTC\s+(OK|HALTED|ABSENT)(?:\s+(\d{4}-\d{2}-\d{2})\s+(\d{2}:\d{2}:\d{2}))?$")


@dataclass
class NightState:
    op_mode: str = "SMART"
    run_state: str = "DAY_AUTO"
    phase: str = "UNKNOWN"
    bits: str = "000"
    sleep_type: str = "PWRDOWN"
    policy: str = "AND"
    is_night: bool = False
    is_dark: bool = False
    rtc_night: bool = False
    raw_ldr: int = 0
    ldr_val: int = 0
    sim_ldr: int = -1
    th_dark: int = 300
    th_light: int = 450
    rtc_status: str = "UNKNOWN"
    rtc_date: str = "----"
    rtc_str: str = "----"
    sim_hour: int = -1
    win_start: int = 22
    win_end: int = 6
    cyc_done: int = 0
    cyc_target: int = 2
    base_ms: int = 1000
    beep_en: bool = False
    wdt_cnt: int = 0
    wakes_cnt: int = 0
    t_ms: int = 0
    sleeping: bool = False


def normalize_port(value: str) -> str:
    s = (value or "").strip()
    if not s:
        return ""
    if s.isdigit():
        return "COM" + s
    m = re.match(r"^(?i:com)(\d+)$", s)
    if m:
        return "COM" + m.group(1)
    return s


def calc_ldr_thresholds(dark_sample: int, light_sample: int) -> Tuple[bool, int, int, str]:
    """Расчёт порогов гистерезиса (35% и 65% между темно и светло)."""
    if not (0 <= dark_sample <= 1023 and 0 <= light_sample <= 1023):
        return (False, 0, 0, "Значения АЦП должны быть в 0..1023")
    if light_sample - dark_sample < 20:
        return (
            False,
            0,
            0,
            f"Слишком малая разница между «Темно» ({dark_sample}) и «Светло» ({light_sample}): нужно >= 20",
        )
    span = light_sample - dark_sample
    th_dark = max(0, min(1022, int(round(dark_sample + span * 0.35))))
    th_light = max(th_dark + 1, min(1023, int(round(dark_sample + span * 0.65))))
    return (True, th_dark, th_light, f"Пороги гистерезиса: DARK <= {th_dark}, LIGHT >= {th_light}")


def parse_line(line: str) -> Tuple[str, dict]:
    s = (line or "").strip()
    if not s:
        return ("EMPTY", {})
    if s == "NIGHT/1":
        return ("BANNER", {"proto": s})
    m = STATE_RE.match(s)
    if m:
        return ("STATE", {
            "op_mode": m.group(1),
            "run_state": m.group(2),
            "phase": m.group(3),
            "bits": m.group(4),
            "sleep_type": m.group(5),
            "policy": m.group(6),
            "is_night": m.group(7) == "1",
            "is_dark": m.group(8) == "1",
            "rtc_night": m.group(9) == "1",
            "ldr_val": int(m.group(10)),
            "th_dark": int(m.group(11)),
            "th_light": int(m.group(12)),
            "rtc_str": m.group(13),
            "win_start": int(m.group(14)),
            "win_end": int(m.group(15)),
            "cyc_done": int(m.group(16)),
            "cyc_target": int(m.group(17)),
            "base_ms": int(m.group(18)),
            "beep_en": m.group(19) == "1",
            "wdt_cnt": int(m.group(20)),
            "wakes_cnt": int(m.group(21)),
            "t_ms": int(m.group(22)),
        })
    m = SENSOR_RE.match(s)
    if m:
        return ("SENSOR", {
            "raw_ldr": int(m.group(1)),
            "ldr_val": int(m.group(2)),
            "sim_ldr": int(m.group(3)),
            "is_dark": m.group(4) == "1",
            "th_dark": int(m.group(5)),
            "th_light": int(m.group(6)),
            "rtc_status": m.group(7),
            "rtc_date": m.group(8),
            "rtc_str": m.group(9),
            "sim_hour": int(m.group(10)),
            "rtc_night": m.group(11) == "1",
            "win_start": int(m.group(12)),
            "win_end": int(m.group(13)),
            "policy": m.group(14),
            "is_night": m.group(15) == "1",
            "t_ms": int(m.group(16)),
        })
    m = EV_SLEEP_RE.match(s)
    if m:
        return ("SLEEP_ENTER", {
            "sleep_type": m.group(1),
            "ldr_val": int(m.group(2)),
            "is_night": m.group(3) == "1",
            "t_ms": int(m.group(4)),
        })
    m = EV_WAKE_RE.match(s)
    if m:
        return ("WAKE", {"source": m.group(1), "rest": m.group(2).strip()})
    m = EV_PHASE_RE.match(s)
    if m:
        return ("EV_PHASE", {
            "phase": m.group(1),
            "bits": m.group(2),
            "step": int(m.group(3)),
            "target": int(m.group(4)),
            "t_ms": int(m.group(5)),
        })
    m = RTC_GET_RE.match(s)
    if m:
        return ("RTC", {
            "rtc_status": m.group(1),
            "rtc_date": m.group(2) or "",
            "rtc_str": m.group(3) or m.group(1),
        })
    if s.startswith("REGS "):
        return ("REGS", {"raw": s})
    if s.startswith("ERR "):
        return ("ERR", {"code": s[4:].strip()})
    return ("OTHER", {"raw": s})


# ===================== Автопоиск инструментов =====================

def decode_console_bytes(data: bytes) -> str:
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        pass
    for enc in ("cp1251", "cp866", "latin-1"):
        try:
            return data.decode(enc)
        except Exception:
            continue
    return data.decode("utf-8", errors="replace")


def _first_existing(patterns: List[str]) -> List[str]:
    found: List[str] = []
    seen = set()
    for pat in patterns:
        matches = sorted(glob.glob(pat), reverse=True) if any(ch in pat for ch in "*?") else ([pat] if os.path.exists(pat) else [])
        for m in matches:
            norm = os.path.normpath(m)
            key = norm.lower()
            if key not in seen and os.path.exists(norm):
                seen.add(key)
                found.append(norm)
    return found


def find_sketch_dir(start_dir: str) -> str:
    cur = os.path.abspath(start_dir)
    for _ in range(5):
        c1 = os.path.join(cur, "NANO_P02_NightSleep", "NANO_P02_NightSleep.ino")
        if os.path.isfile(c1):
            return os.path.dirname(c1)
        c2 = os.path.join(cur, "NANO_P02_NightSleep.ino")
        if os.path.isfile(c2):
            return cur
        parent = os.path.dirname(cur)
        if parent == cur:
            break
        cur = parent
    return ""


def find_avrdude_conf(avrdude_path: str) -> str:
    if not avrdude_path:
        return ""
    d = os.path.dirname(avrdude_path)
    for cand in (
        os.path.join(d, "avrdude.conf"),
        os.path.join(d, "..", "etc", "avrdude.conf"),
        os.path.join(d, "..", "avrdude.conf"),
    ):
        norm = os.path.normpath(cand)
        if os.path.isfile(norm):
            return norm
    return ""


def _probe_version(exe: str, args: List[str], timeout: float = 3.5) -> str:
    if not exe or not os.path.isfile(exe):
        return ""
    kwargs = {"creationflags": getattr(subprocess, "CREATE_NO_WINDOW", 0)} if os.name == "nt" else {}
    try:
        proc = subprocess.run([exe] + args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout, **kwargs)
        for ln in decode_console_bytes(proc.stdout).strip().splitlines():
            if ln.strip():
                return ln.strip()[:120]
        return f"exit={proc.returncode}"
    except Exception as exc:
        return f"({exc})"


def detect_tools() -> Dict[str, dict]:
    env = os.environ
    pf = env.get("ProgramFiles", r"C:\Program Files")
    pf86 = env.get("ProgramFiles(x86)", r"C:\Program Files (x86)")
    local = env.get("LOCALAPPDATA", "")
    home = os.path.expanduser("~")

    cli_cands = [shutil.which("arduino-cli") or "", r"C:\Tools\arduino-cli\arduino-cli.exe",
                 os.path.join(local, "Programs", "Arduino CLI", "arduino-cli.exe") if local else "",
                 os.path.join(pf, "Arduino CLI", "arduino-cli.exe"),
                 os.path.join(pf, "Arduino IDE", "resources", "app", "lib", "backend", "resources", "arduino-cli.exe"),
                 os.path.join(local, "Programs", "Arduino IDE", "resources", "app", "lib", "backend", "resources", "arduino-cli.exe") if local else "",
                 "/usr/local/bin/arduino-cli", "/usr/bin/arduino-cli", "/opt/homebrew/bin/arduino-cli"]
    cli_found = _first_existing([c for c in cli_cands if c])
    cli_path = cli_found[0] if cli_found else ""

    ide_cands = [shutil.which(n) or "" for n in ("arduino-ide", "Arduino IDE", "arduino")] + [
        os.path.join(pf, "Arduino IDE", "Arduino IDE.exe"),
        os.path.join(local, "Programs", "Arduino IDE", "Arduino IDE.exe") if local else "",
        os.path.join(pf86, "Arduino", "arduino.exe"),
        "/Applications/Arduino IDE.app", "/usr/bin/arduino-ide", "/usr/bin/arduino"
    ]
    ide_found = _first_existing([c for c in ide_cands if c])
    ide_path = ide_found[0] if ide_found else ""

    dude_cands = [shutil.which("avrdude") or "", r"C:\Tools\avrdude\avrdude.exe", r"C:\avrdude\avrdude.exe",
                  os.path.join(pf, "avrdude", "avrdude.exe"), os.path.join(pf, "AVRDUDESS", "avrdude.exe"),
                  os.path.join(pf86, "AVRDUDESS", "avrdude.exe"),
                  os.path.join(local, "Arduino15", "packages", "MiniCore", "tools", "avrdude", "*", "bin", "avrdude.exe") if local else "",
                  os.path.join(local, "Arduino15", "packages", "arduino", "tools", "avrdude", "*", "bin", "avrdude.exe") if local else "",
                  os.path.join(home, ".arduino15", "packages", "MiniCore", "tools", "avrdude", "*", "bin", "avrdude"),
                  "/usr/bin/avrdude", "/usr/local/bin/avrdude", "/opt/homebrew/bin/avrdude"]
    dude_found = _first_existing([c for c in dude_cands if c])
    dude_path = dude_found[0] if dude_found else ""

    return {
        "arduino_cli": {"found": bool(cli_path), "path": cli_path, "info": _probe_version(cli_path, ["version"]) if cli_path else ""},
        "arduino_ide": {"found": bool(ide_path), "path": ide_path, "info": "графическая IDE" if ide_path else ""},
        "avrdude": {"found": bool(dude_path), "path": dude_path, "conf": find_avrdude_conf(dude_path),
                    "info": _probe_version(dude_path, ["--version"]) if dude_path else ""},
    }


# ===================== GUI =====================

class NightApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("KONTAKTS | NANO-P02 NIGHT/1 (Сон + Часы DS1307Z + Фоторезистор RG1)")
        self.root.geometry("1160x800")
        self.root.minsize(980, 700)

        self.ser = None
        self.rx_stop = threading.Event()
        self.rx_queue: "queue.Queue[Tuple[str, str]]" = queue.Queue()
        self.flash_queue: "queue.Queue[Tuple[str, str]]" = queue.Queue()
        self.flash_proc: Optional[subprocess.Popen] = None
        self.flash_running = False

        self.st = NightState()
        self.cal_light_sample: Optional[int] = None
        self.cal_dark_sample: Optional[int] = None

        script_dir = os.path.dirname(os.path.abspath(__file__))
        self.sketch_dir_var = tk.StringVar(value=find_sketch_dir(script_dir))
        self.hex_path_var = tk.StringVar(value="")

        # Подключение
        self.port_var = tk.StringVar(value="COM4")
        self.baud_var = tk.StringVar(value=str(DEFAULT_BAUD))
        self.conn_status_var = tk.StringVar(value="Отключено" if HAS_SERIAL else "pyserial не установлен")

        # Телеметрия
        self.lbl_op = tk.StringVar(value="—")
        self.lbl_run = tk.StringVar(value="—")
        self.lbl_phase = tk.StringVar(value="—")
        self.lbl_sleep = tk.StringVar(value="—")
        self.lbl_night = tk.StringVar(value="—")
        self.lbl_cyc = tk.StringVar(value="—")
        self.lbl_wdt = tk.StringVar(value="WDT=0  WAKES=0  T=0 мс")
        self.lbl_regs = tk.StringVar(value="REGS: (нажмите REGS)")

        # Управление
        self.sleep_var = tk.StringVar(value="PWRDOWN")
        self.policy_var = tk.StringVar(value="AND")
        self.cycles_var = tk.StringVar(value="2")
        self.base_var = tk.StringVar(value="1000")
        self.hold_var = tk.StringVar(value="5000")
        self.blink_var = tk.BooleanVar(value=True)
        self.beep_var = tk.BooleanVar(value=False)

        # Часы DS1307Z
        self.rtc_disp_var = tk.StringVar(value="RTC: —")
        self.win_start_var = tk.StringVar(value="22")
        self.win_end_var = tk.StringVar(value="6")
        self.sim_hour_var = tk.StringVar(value="23")

        # Калибровка фоторезистора RG1
        self.ldr_disp_var = tk.StringVar(value="RAW ADC0: — (— В) | DARK=—")
        self.auto_poll_var = tk.BooleanVar(value=False)
        self.th_dark_var = tk.StringVar(value="300")
        self.th_light_var = tk.StringVar(value="450")
        self.cal_info_var = tk.StringVar(value="Светло: —  |  Темно: —")
        self.sim_ldr_var = tk.StringVar(value="150")
        self.raw_cmd_var = tk.StringVar(value="")

        # Прошивка
        self.cli_path_var = tk.StringVar(value="")
        self.cli_status_var = tk.StringVar(value="...")
        self.ide_path_var = tk.StringVar(value="")
        self.ide_status_var = tk.StringVar(value="...")
        self.dude_path_var = tk.StringVar(value="")
        self.dude_conf_var = tk.StringVar(value="")
        self.dude_status_var = tk.StringVar(value="...")
        self.fqbn_var = tk.StringVar(value=DEFAULT_FQBN)
        self.flash_port_var = tk.StringVar(value="COM4")
        self.reconnect_after_var = tk.BooleanVar(value=True)

        self._build_style()
        self._build_ui()
        self._refresh_ports()
        self.scan_tools()

        self.root.protocol("WM_DELETE_WINDOW", self._on_close)
        self.root.after(60, self._poll_queues)
        self.root.after(500, self._sensor_poll_tick)

    def _build_style(self):
        style = ttk.Style(self.root)
        try:
            if "clam" in style.theme_names():
                style.theme_use("clam")
        except Exception:
            pass
        style.configure("Header.TFrame", background="#102a43")
        style.configure("HeaderTitle.TLabel", background="#102a43", foreground="#ffffff", font=("Segoe UI", 14, "bold"))
        style.configure("HeaderSub.TLabel", background="#102a43", foreground="#bcccdc", font=("Segoe UI", 9))
        style.configure("Val.TLabel", font=("Consolas", 10, "bold"))
        style.configure("Ok.TLabel", foreground="#1b7f37", font=("Segoe UI", 9, "bold"))
        style.configure("Miss.TLabel", foreground="#b42318", font=("Segoe UI", 9, "bold"))

    def _build_ui(self):
        hdr = ttk.Frame(self.root, style="Header.TFrame", padding=(14, 10))
        hdr.pack(fill="x")
        ttk.Label(hdr, text="KONTAKTS  |  NANO-P02 NIGHT/1", style="HeaderTitle.TLabel").pack(anchor="w")
        ttk.Label(
            hdr,
            text="ZYA0031 · ATmega328PB (16 МГц) · Sleep (PWR_DOWN / IDLE OC1A) + WDT + ADC RG1 + I2C DS1307Z",
            style="HeaderSub.TLabel",
        ).pack(anchor="w")

        self.nb = ttk.Notebook(self.root)
        self.nb.pack(fill="both", expand=True, padx=8, pady=8)

        self.tab_work = ttk.Frame(self.nb, padding=8)
        self.tab_flash = ttk.Frame(self.nb, padding=8)
        self.nb.add(self.tab_work, text="  Работа, часы и калибровка (NIGHT/1)  ")
        self.nb.add(self.tab_flash, text="  Прошивка и инструменты  ")

        self._build_work_tab()
        self._build_flash_tab()

    # ---------- Вкладка 1 ----------
    def _build_work_tab(self):
        t = self.tab_work
        t.columnconfigure(1, weight=1)
        t.rowconfigure(2, weight=1)

        # Подключение
        conn = ttk.LabelFrame(t, text="Подключение UART0 (115200 8N1)", padding=6)
        conn.grid(row=0, column=0, columnspan=2, sticky="ew", pady=(0, 6))
        ttk.Label(conn, text="Порт:").pack(side="left")
        self.port_cb = ttk.Combobox(conn, textvariable=self.port_var, width=10)
        self.port_cb.pack(side="left", padx=4)
        ttk.Button(conn, text="Обновить", command=self._refresh_ports).pack(side="left", padx=2)
        ttk.Label(conn, text="Baud:").pack(side="left", padx=(8, 2))
        ttk.Entry(conn, textvariable=self.baud_var, width=8).pack(side="left")
        self.btn_connect = ttk.Button(conn, text="Подключить", command=self._toggle_connect)
        self.btn_connect.pack(side="left", padx=6)
        ttk.Button(conn, text="Разбудить UART", command=self._wake_uart).pack(side="left", padx=2)
        ttk.Button(conn, text="Сброс DTR", command=self._dtr_reset).pack(side="left", padx=2)
        ttk.Label(conn, textvariable=self.conn_status_var, style="Val.TLabel").pack(side="right", padx=6)

        # Левая колонка: мнемосхема, режимы, политика, параметры
        left = ttk.Frame(t)
        left.grid(row=1, column=0, rowspan=2, sticky="nsew", padx=(0, 8))

        # 1. Мнемосхема и состояние
        st_box = ttk.LabelFrame(left, text="Состояние контроллера (ATmega328PB)", padding=6)
        st_box.pack(fill="x", pady=(0, 6))
        self.lamp_canvas = tk.Canvas(st_box, width=76, height=174, bg="#1f2933", highlightthickness=0)
        self.lamp_canvas.grid(row=0, column=0, rowspan=7, padx=(2, 10), pady=2)
        self.oval_r = self.lamp_canvas.create_oval(14, 10, 62, 58, fill="#401010", outline="#667")
        self.oval_y = self.lamp_canvas.create_oval(14, 64, 62, 112, fill="#403810", outline="#667")
        self.oval_g = self.lamp_canvas.create_oval(14, 118, 62, 166, fill="#103818", outline="#667")

        for idx, (k, v) in enumerate([
            ("Режим:", self.lbl_op),
            ("Состояние:", self.lbl_run),
            ("Фаза:", self.lbl_phase),
            ("Сон:", self.lbl_sleep),
            ("День/Ночь:", self.lbl_night),
            ("Циклы:", self.lbl_cyc),
        ]):
            ttk.Label(st_box, text=k).grid(row=idx, column=1, sticky="w")
            ttk.Label(st_box, textvariable=v, style="Val.TLabel", width=22).grid(row=idx, column=2, sticky="w")
        ttk.Label(st_box, textvariable=self.lbl_wdt, font=("Consolas", 8.5)).grid(
            row=6, column=1, columnspan=2, sticky="w", pady=(4, 0)
        )

        # 2. Режимы и сон
        m_box = ttk.LabelFrame(left, text="Режим работы и энергосбережение (SMCR / WDT / OC1A)", padding=6)
        m_box.pack(fill="x", pady=(0, 6))
        mr1 = ttk.Frame(m_box)
        mr1.pack(fill="x", pady=2)
        for m in ("SMART", "AUTO", "NIGHT", "MANUAL"):
            ttk.Button(mr1, text=m, width=9, command=lambda x=m: self._send(f"MODE {x}")).pack(side="left", padx=2)

        mr2 = ttk.Frame(m_box)
        mr2.pack(fill="x", pady=3)
        ttk.Radiobutton(mr2, text="PWRDOWN (WDT 500 мс)", variable=self.sleep_var, value="PWRDOWN",
                        command=lambda: self._send("SLEEP PWRDOWN")).pack(side="left")
        ttk.Radiobutton(mr2, text="IDLE (OC1A D9, TIMSK1=0)", variable=self.sleep_var, value="IDLE",
                        command=lambda: self._send("SLEEP IDLE")).pack(side="left", padx=(8, 0))

        mr3 = ttk.Frame(m_box)
        mr3.pack(fill="x", pady=2)
        ttk.Button(mr3, text="Уснуть сейчас", command=self._sleep_now).pack(side="left", padx=2)
        ttk.Button(mr3, text="BTN", width=6, command=lambda: self._send("BTN")).pack(side="left", padx=2)
        ttk.Button(mr3, text="NEXT", width=6, command=lambda: self._send("NEXT")).pack(side="left", padx=2)
        ttk.Button(mr3, text="GET", width=5, command=lambda: self._send("GET")).pack(side="left", padx=2)
        ttk.Button(mr3, text="REGS", width=6, command=lambda: self._send("REGS")).pack(side="left", padx=2)
        ttk.Button(mr3, text="Сброс сч.", width=9, command=lambda: self._send("RESETCNT")).pack(side="left", padx=2)

        # 3. Политика участия часов и фоторезистора
        p_box = ttk.LabelFrame(left, text="Участие часов DS1307Z и фоторезистора RG1 (POLICY)", padding=6)
        p_box.pack(fill="x", pady=(0, 6))
        pol_items = [
            ("AND", "AND — Часы И Свет (ночь только когда темно и ночное окно)"),
            ("OR", "OR — Часы ИЛИ Свет (достаточно любого условия)"),
            ("LDR", "LDR — Только фоторезистор RG1 (часы не участвуют)"),
            ("RTC", "RTC — Только часы DS1307Z (фоторезистор не участвует)"),
        ]
        for code, title in pol_items:
            ttk.Radiobutton(
                p_box, text=title, variable=self.policy_var, value=code,
                command=lambda c=code: self._send(f"POLICY {c}")
            ).pack(anchor="w")

        # 4. Параметры цикла
        c_box = ttk.LabelFrame(left, text="Параметры циклов после пробуждения", padding=6)
        c_box.pack(fill="x", pady=(0, 6))
        cr1 = ttk.Frame(c_box)
        cr1.pack(fill="x", pady=2)
        ttk.Label(cr1, text="CYCLES:").pack(side="left")
        ttk.Entry(cr1, textvariable=self.cycles_var, width=4).pack(side="left", padx=(2, 8))
        ttk.Label(cr1, text="BASE (мс):").pack(side="left")
        ttk.Entry(cr1, textvariable=self.base_var, width=6).pack(side="left", padx=(2, 8))
        ttk.Label(cr1, text="HOLD (мс):").pack(side="left")
        ttk.Entry(cr1, textvariable=self.hold_var, width=6).pack(side="left", padx=2)
        cr2 = ttk.Frame(c_box)
        cr2.pack(fill="x", pady=(4, 0))
        ttk.Checkbutton(cr2, text="ГОСТ-мигание (BLINK)", variable=self.blink_var).pack(side="left")
        ttk.Checkbutton(cr2, text="Звук JP7 (BEEP)", variable=self.beep_var).pack(side="left", padx=(10, 0))
        ttk.Button(cr2, text="Применить", command=self._apply_cycle_params).pack(side="right")

        # Правая колонка: Фоторезистор + Калибровка, Часы DS1307Z, Лог
        right = ttk.Frame(t)
        right.grid(row=1, column=1, rowspan=2, sticky="nsew")
        right.rowconfigure(2, weight=1)
        right.columnconfigure(0, weight=1)

        # A. Фоторезистор и калибровка
        ldr_box = ttk.LabelFrame(right, text="Проверка и калибровка фоторезистора RG1 (ADC0 / A0)", padding=6)
        ldr_box.grid(row=0, column=0, sticky="ew", pady=(0, 6))

        lr0 = ttk.Frame(ldr_box)
        lr0.pack(fill="x")
        ttk.Label(lr0, textvariable=self.ldr_disp_var, style="Val.TLabel").pack(side="left")
        ttk.Checkbutton(lr0, text="Автоопрос SENSOR (500 мс)", variable=self.auto_poll_var).pack(side="right")
        ttk.Button(lr0, text="Опросить", command=lambda: self._send("SENSOR")).pack(side="right", padx=6)

        self.ldr_canvas = tk.Canvas(ldr_box, height=44, bg="#f8fafc", highlightthickness=1, highlightbackground="#cbd5e1")
        self.ldr_canvas.pack(fill="x", pady=4)
        self.ldr_canvas.bind("<Configure>", lambda _e: self._draw_ldr_bar())

        lr1 = ttk.Frame(ldr_box)
        lr1.pack(fill="x", pady=2)
        ttk.Button(lr1, text="1. Запомнить «Светло»", command=self._mark_light).pack(side="left", padx=2)
        ttk.Button(lr1, text="2. Запомнить «Темно»", command=self._mark_dark).pack(side="left", padx=2)
        ttk.Button(lr1, text="3. Рассчитать и применить пороги", command=self._apply_calibrated).pack(side="left", padx=2)
        ttk.Label(lr1, textvariable=self.cal_info_var, font=("Consolas", 8.5)).pack(side="right", padx=4)

        lr2 = ttk.Frame(ldr_box)
        lr2.pack(fill="x", pady=(3, 0))
        ttk.Label(lr2, text="Порог DARK:").pack(side="left")
        ttk.Entry(lr2, textvariable=self.th_dark_var, width=5).pack(side="left", padx=(2, 6))
        ttk.Label(lr2, text="LIGHT:").pack(side="left")
        ttk.Entry(lr2, textvariable=self.th_light_var, width=5).pack(side="left", padx=(2, 6))
        ttk.Button(lr2, text="Задать THRESH", command=self._apply_thresh).pack(side="left", padx=2)
        ttk.Label(lr2, text=" | Симуляция:").pack(side="left", padx=(8, 2))
        ttk.Entry(lr2, textvariable=self.sim_ldr_var, width=5).pack(side="left", padx=2)
        ttk.Button(lr2, text="SIM LDR", command=lambda: self._send(f"SIM LDR {self.sim_ldr_var.get().strip()}")).pack(side="left", padx=2)
        ttk.Button(lr2, text="OFF", width=5, command=lambda: self._send("SIM LDR OFF")).pack(side="left", padx=2)

        # B. Часы DS1307Z
        rtc_box = ttk.LabelFrame(right, text="Часы реального времени DS1307Z (I2C A4/A5, 0x68)", padding=6)
        rtc_box.grid(row=1, column=0, sticky="ew", pady=(0, 6))

        rr1 = ttk.Frame(rtc_box)
        rr1.pack(fill="x", pady=2)
        ttk.Label(rr1, textvariable=self.rtc_disp_var, style="Val.TLabel").pack(side="left")
        ttk.Button(rr1, text="SQW 1Гц ВЫКЛ", command=lambda: self._send("RTC SQW 0")).pack(side="right", padx=2)
        ttk.Button(rr1, text="SQW 1Гц ВКЛ (LED6)", command=lambda: self._send("RTC SQW 1")).pack(side="right", padx=2)
        ttk.Button(rr1, text="Синхронизировать с ПК", command=self._sync_rtc_pc).pack(side="right", padx=2)
        ttk.Button(rr1, text="Прочитать RTC", command=lambda: self._send("RTC GET")).pack(side="right", padx=2)

        rr2 = ttk.Frame(rtc_box)
        rr2.pack(fill="x", pady=(3, 0))
        ttk.Label(rr2, text="Ночное окно с (ч):").pack(side="left")
        ttk.Entry(rr2, textvariable=self.win_start_var, width=4).pack(side="left", padx=2)
        ttk.Label(rr2, text="до (ч):").pack(side="left", padx=(4, 0))
        ttk.Entry(rr2, textvariable=self.win_end_var, width=4).pack(side="left", padx=2)
        ttk.Button(rr2, text="Задать WINDOW", command=self._apply_window).pack(side="left", padx=4)
        ttk.Label(rr2, text=" | Симуляция часа:").pack(side="left", padx=(8, 2))
        ttk.Entry(rr2, textvariable=self.sim_hour_var, width=4).pack(side="left", padx=2)
        ttk.Button(rr2, text="SIM HOUR", command=lambda: self._send(f"SIM HOUR {self.sim_hour_var.get().strip()}")).pack(side="left", padx=2)
        ttk.Button(rr2, text="OFF", width=5, command=lambda: self._send("SIM HOUR OFF")).pack(side="left", padx=2)

        # C. Журнал
        log_box = ttk.LabelFrame(right, text="Журнал UART0 (NIGHT/1)", padding=4)
        log_box.grid(row=2, column=0, sticky="nsew")
        log_box.rowconfigure(1, weight=1)
        log_box.columnconfigure(0, weight=1)
        ttk.Label(log_box, textvariable=self.lbl_regs, font=("Consolas", 8), foreground="#334e68").grid(
            row=0, column=0, columnspan=2, sticky="w", pady=(0, 3)
        )
        self.work_log = tk.Text(log_box, font=("Consolas", 9), wrap="none", bg="#0f172a", fg="#e2e8f0")
        wsb = ttk.Scrollbar(log_box, orient="vertical", command=self.work_log.yview)
        self.work_log.configure(yscrollcommand=wsb.set)
        self.work_log.grid(row=1, column=0, sticky="nsew")
        wsb.grid(row=1, column=1, sticky="ns")

        raw_row = ttk.Frame(log_box)
        raw_row.grid(row=2, column=0, columnspan=2, sticky="ew", pady=(4, 0))
        ttk.Label(raw_row, text="Команда:").pack(side="left")
        ent = ttk.Entry(raw_row, textvariable=self.raw_cmd_var)
        ent.pack(side="left", fill="x", expand=True, padx=4)
        ent.bind("<Return>", lambda _e: self._send_raw())
        ttk.Button(raw_row, text="Отправить", command=self._send_raw).pack(side="left", padx=2)
        ttk.Button(raw_row, text="Сохранить лог", command=lambda: self._save_text(self.work_log, "p02_uart.log")).pack(side="left", padx=2)
        ttk.Button(raw_row, text="Очистить", command=lambda: self.work_log.delete("1.0", "end")).pack(side="left")

    # ---------- Вкладка 2: Прошивка ----------
    def _build_flash_tab(self):
        t = self.tab_flash
        t.columnconfigure(0, weight=1)
        t.rowconfigure(3, weight=1)

        det = ttk.LabelFrame(t, text="Обнаруженные инструменты (arduino-cli / Arduino IDE / avrdude)", padding=8)
        det.grid(row=0, column=0, sticky="ew", pady=(0, 6))
        det.columnconfigure(2, weight=1)
        self.cli_lbl = ttk.Label(det, textvariable=self.cli_status_var, width=14)
        self.ide_lbl = ttk.Label(det, textvariable=self.ide_status_var, width=14)
        self.dude_lbl = ttk.Label(det, textvariable=self.dude_status_var, width=14)
        for idx, (title, lbl, var, kind) in enumerate([
            ("arduino-cli:", self.cli_lbl, self.cli_path_var, "cli"),
            ("Arduino IDE:", self.ide_lbl, self.ide_path_var, "ide"),
            ("avrdude:", self.dude_lbl, self.dude_path_var, "dude"),
        ]):
            ttk.Label(det, text=title, font=("Segoe UI", 9, "bold")).grid(row=idx, column=0, sticky="w", pady=2)
            lbl.grid(row=idx, column=1, sticky="w", padx=6)
            ttk.Entry(det, textvariable=var).grid(row=idx, column=2, sticky="ew", padx=4)
            ttk.Button(det, text="Обзор...", command=lambda k=kind: self._browse_tool(k)).grid(row=idx, column=3, padx=2)
        ttk.Label(det, text="avrdude.conf:").grid(row=3, column=0, sticky="w", pady=(2, 0))
        ttk.Entry(det, textvariable=self.dude_conf_var).grid(row=3, column=2, sticky="ew", padx=4, pady=(2, 0))
        ttk.Button(det, text="Пересканировать", command=self.scan_tools).grid(row=3, column=3, padx=2, pady=(2, 0))

        cfg = ttk.LabelFrame(t, text="Проект, профиль и порт", padding=8)
        cfg.grid(row=1, column=0, sticky="ew", pady=(0, 6))
        cfg.columnconfigure(1, weight=1)
        ttk.Label(cfg, text="Папка скетча:").grid(row=0, column=0, sticky="w", pady=2)
        ttk.Entry(cfg, textvariable=self.sketch_dir_var).grid(row=0, column=1, sticky="ew", padx=4)
        ttk.Button(cfg, text="Обзор...", command=self._browse_sketch).grid(row=0, column=2)
        ttk.Label(cfg, text="Файл .hex:").grid(row=1, column=0, sticky="w", pady=2)
        ttk.Entry(cfg, textvariable=self.hex_path_var).grid(row=1, column=1, sticky="ew", padx=4)
        ttk.Button(cfg, text="Обзор...", command=self._browse_hex).grid(row=1, column=2)
        ttk.Label(cfg, text="FQBN:").grid(row=2, column=0, sticky="w", pady=2)
        ttk.Entry(cfg, textvariable=self.fqbn_var).grid(row=2, column=1, columnspan=2, sticky="ew", padx=4)
        pr = ttk.Frame(cfg)
        pr.grid(row=3, column=0, columnspan=3, sticky="w", pady=(4, 0))
        ttk.Label(pr, text="COM:").pack(side="left")
        self.flash_port_cb = ttk.Combobox(pr, textvariable=self.flash_port_var, width=10)
        self.flash_port_cb.pack(side="left", padx=4)
        ttk.Button(pr, text="Обновить порты", command=self._refresh_ports).pack(side="left", padx=2)
        ttk.Checkbutton(pr, text="Автоподключать вкладку «Работа» после прошивки", variable=self.reconnect_after_var).pack(side="left", padx=(12, 0))

        act = ttk.LabelFrame(t, text="Действия", padding=8)
        act.grid(row=2, column=0, sticky="ew", pady=(0, 6))
        a1 = ttk.Frame(act); a1.pack(fill="x", pady=2)
        ttk.Label(a1, text="arduino-cli:", width=12).pack(side="left")
        ttk.Button(a1, text="Проверить MiniCore", command=lambda: self._run_sub([self.cli_path_var.get(), "core", "list"])).pack(side="left", padx=2)
        ttk.Button(a1, text="Собрать", command=lambda: self._cli_run(False, False)).pack(side="left", padx=2)
        ttk.Button(a1, text="Собрать и прошить", command=lambda: self._cli_run(True, False)).pack(side="left", padx=2)
        ttk.Button(a1, text="Только прошить", command=lambda: self._cli_run(True, True)).pack(side="left", padx=2)
        a2 = ttk.Frame(act); a2.pack(fill="x", pady=2)
        ttk.Label(a2, text="Arduino IDE:", width=12).pack(side="left")
        ttk.Button(a2, text="Открыть скетч в Arduino IDE", command=self._launch_ide).pack(side="left", padx=2)
        ttk.Button(a2, text="avrdude Urclock -n", command=lambda: self._dude_check("urclock")).pack(side="left", padx=8)
        ttk.Button(a2, text="avrdude USBasp -n", command=lambda: self._dude_check("usbasp")).pack(side="left", padx=2)
        ttk.Button(a2, text="Прошить .hex", command=self._dude_flash_hex).pack(side="left", padx=2)
        ttk.Button(a2, text="Стоп", command=self._stop_flash).pack(side="right", padx=2)

        fl_box = ttk.LabelFrame(t, text="Консоль инструментов", padding=4)
        fl_box.grid(row=3, column=0, sticky="nsew")
        fl_box.rowconfigure(0, weight=1); fl_box.columnconfigure(0, weight=1)
        self.flash_log = tk.Text(fl_box, font=("Consolas", 9), wrap="word", bg="#0f172a", fg="#e2e8f0")
        fsb = ttk.Scrollbar(fl_box, orient="vertical", command=self.flash_log.yview)
        self.flash_log.configure(yscrollcommand=fsb.set)
        self.flash_log.grid(row=0, column=0, sticky="nsew")
        fsb.grid(row=0, column=1, sticky="ns")

    # ---------- Утилиты и UART ----------
    def _append_log(self, w: tk.Text, text: str):
        w.insert("end", text + "\n")
        if int(w.index("end-1c").split(".")[0]) > 2000:
            w.delete("1.0", "200.0")
        w.see("end")

    def _save_text(self, w: tk.Text, name: str):
        p = filedialog.asksaveasfilename(defaultextension=".log", initialfile=name, filetypes=[("Log", "*.log *.txt")])
        if p:
            with open(p, "w", encoding="utf-8", newline="\n") as f:
                f.write(w.get("1.0", "end-1c") + "\n")

    def _refresh_ports(self):
        ports = sorted({p.device for p in list_ports.comports()}) if (HAS_SERIAL and list_ports) else []
        self.port_cb["values"] = ports
        self.flash_port_cb["values"] = ports
        if ports:
            if not self.port_var.get() or (self.port_var.get() not in ports and self.port_var.get() == "COM4"):
                self.port_var.set(ports[0])
            if not self.flash_port_var.get() or (self.flash_port_var.get() not in ports and self.flash_port_var.get() == "COM4"):
                self.flash_port_var.set(ports[0])

    def _toggle_connect(self):
        if self.ser is not None:
            self._disconnect()
        else:
            self._connect()

    def _connect(self):
        if not HAS_SERIAL:
            messagebox.showerror("pyserial", "Установите pyserial: pip install pyserial")
            return
        port = normalize_port(self.port_var.get())
        if not port:
            messagebox.showwarning("Порт", "Укажите COM-порт.")
            return
        try:
            baud = int(self.baud_var.get().strip())
        except ValueError:
            messagebox.showwarning("Baud", "Некорректная скорость UART.")
            return
        self.port_var.set(port); self.flash_port_var.set(port)
        try:
            self.ser = serial.Serial(port=port, baudrate=baud, timeout=0.15, write_timeout=1.0)
        except Exception as exc:
            self.ser = None
            messagebox.showerror("UART", f"Не удалось открыть {port}:\n{exc}")
            return
        self.rx_stop.clear()
        self.btn_connect.configure(text="Отключить")
        self.conn_status_var.set(f"Подключено: {port}")
        self._append_log(self.work_log, f"# Подключено к {port} @ {baud} 8N1")
        threading.Thread(target=self._rx_loop, daemon=True).start()
        self.root.after(1800, lambda: self._send("SENSOR") if self.ser else None)

    def _disconnect(self):
        self.auto_poll_var.set(False)
        self.rx_stop.set()
        if self.ser is not None:
            try:
                self.ser.close()
            except Exception:
                pass
            self.ser = None
        self.btn_connect.configure(text="Подключить")
        self.conn_status_var.set("Отключено" if HAS_SERIAL else "pyserial не установлен")
        self._append_log(self.work_log, "# Отключено")

    def _dtr_reset(self):
        if not self.ser:
            return
        try:
            self.ser.dtr = False
            time.sleep(0.12)
            self.ser.dtr = True
            self._append_log(self.work_log, "# Импульс DTR отправлен")
        except Exception as exc:
            self._append_log(self.work_log, f"# Ошибка DTR: {exc}")

    def _send_break_pulse(self, ms: int = 25):
        if not self.ser:
            return
        self.ser.break_condition = True
        time.sleep(ms / 1000.0)
        self.ser.break_condition = False
        self._append_log(self.work_log, f"> <UART_BREAK {ms}ms>")

    def _wake_uart(self):
        if not self.ser:
            return
        try:
            self._send_break_pulse(25)
            self.st.sleeping = False
            self.root.after(100, lambda: self._send("SENSOR") if self.ser else None)
        except Exception as exc:
            self._append_log(self.work_log, f"# Ошибка WAKE: {exc}")

    def _rx_loop(self):
        buf = bytearray()
        while not self.rx_stop.is_set() and self.ser is not None:
            try:
                chunk = self.ser.read(256)
            except Exception as exc:
                self.rx_queue.put(("SYS_ERR", str(exc)))
                break
            if not chunk:
                continue
            buf.extend(chunk)
            while b"\n" in buf:
                line_b, _, rest = buf.partition(b"\n")
                buf = bytearray(rest)
                ln = line_b.decode("ascii", errors="replace").strip("\r")
                if ln:
                    self.rx_queue.put(("LINE", ln))

    def _send(self, cmd: str, quiet: bool = False):
        if not self.ser:
            if not quiet:
                messagebox.showinfo("UART", "Сначала подключитесь к COM-порту.")
            return
        try:
            # Если МК в PWRDOWN, сначала будим его 25 мс UART Break, затем шлём команду
            if self.st.sleeping and self.st.sleep_type == "PWRDOWN":
                self._send_break_pulse(25)
                self.st.sleeping = False
                self.root.after(90, lambda c=cmd.strip(), q=quiet: self._write_line_now(c, q))
                return
            self._write_line_now(cmd.strip(), quiet)
        except Exception as exc:
            self._append_log(self.work_log, f"# Ошибка записи: {exc}")

    def _write_line_now(self, cmd: str, quiet: bool = False):
        if not self.ser:
            return
        try:
            self.ser.write((cmd + "\n").encode("ascii"))
            if not quiet:
                self._append_log(self.work_log, f"> {cmd}")
        except Exception as exc:
            self._append_log(self.work_log, f"# Ошибка записи: {exc}")

    def _send_raw(self):
        c = self.raw_cmd_var.get().strip()
        if c:
            self._send(c)
            self.raw_cmd_var.set("")

    # ---------- Команды вкладки «Работа» ----------
    def _sleep_now(self):
        # Автоматически отключаем автоопрос датчиков, иначе он сразу разбудит МК!
        if self.auto_poll_var.get():
            self.auto_poll_var.set(False)
            self._append_log(self.work_log, "# Автоопрос SENSOR остановлен перед входом в сон")
        self._send("SLEEP NOW")

    def _apply_cycle_params(self):
        self._send(f"CYCLES {self.cycles_var.get().strip()}")
        self._send(f"BASE {self.base_var.get().strip()}")
        self._send(f"HOLD {self.hold_var.get().strip()}")
        self._send(f"BLINK {1 if self.blink_var.get() else 0}")
        self._send(f"BEEP {1 if self.beep_var.get() else 0}")

    def _apply_thresh(self):
        self._send(f"THRESH {self.th_dark_var.get().strip()} {self.th_light_var.get().strip()}")

    def _apply_window(self):
        self._send(f"WINDOW {self.win_start_var.get().strip()} {self.win_end_var.get().strip()}")

    def _sync_rtc_pc(self):
        now = datetime.datetime.now()
        cmd = f"RTC SET {now.year} {now.month} {now.day} {now.hour} {now.minute} {now.second}"
        self._send(cmd)
        self.root.after(150, lambda: self._send("RTC GET") if self.ser else None)

    def _mark_light(self):
        self.cal_light_sample = self.st.raw_ldr if self.st.raw_ldr > 0 else self.st.ldr_val
        self._update_cal_label()

    def _mark_dark(self):
        self.cal_dark_sample = self.st.raw_ldr if self.st.raw_ldr > 0 else self.st.ldr_val
        self._update_cal_label()

    def _update_cal_label(self):
        ls = str(self.cal_light_sample) if self.cal_light_sample is not None else "—"
        ds = str(self.cal_dark_sample) if self.cal_dark_sample is not None else "—"
        self.cal_info_var.set(f"Светло: {ls}  |  Темно: {ds}")

    def _apply_calibrated(self):
        if self.cal_dark_sample is None or self.cal_light_sample is None:
            messagebox.showinfo("Калибровка", "Сначала запомните оба значения: «Светло» (открыт) и «Темно» (прикрыт пальцем).")
            return
        ok, d_th, l_th, msg = calc_ldr_thresholds(self.cal_dark_sample, self.cal_light_sample)
        if not ok:
            messagebox.showwarning("Калибровка", msg)
            return
        self.th_dark_var.set(str(d_th))
        self.th_light_var.set(str(l_th))
        self._send(f"THRESH {d_th} {l_th}")
        self._append_log(self.work_log, f"# Калибровка применена: {msg}")

    def _sensor_poll_tick(self):
        if self.ser is not None and self.auto_poll_var.get() and not self.st.sleeping:
            self._send("SENSOR", quiet=True)
        self.root.after(500, self._sensor_poll_tick)

    # ---------- Обработка ответов MCU ----------
    def _handle_line(self, line: str):
        kind, d = parse_line(line)
        # Не засоряем журнал фоновым автоопросом SENSOR, если он включён
        if not (kind == "SENSOR" and self.auto_poll_var.get()):
            self._append_log(self.work_log, f"< {line}")

        if kind == "STATE":
            self.st.sleeping = False
            self.st.op_mode = d["op_mode"]
            self.st.run_state = d["run_state"]
            self.st.phase = d["phase"]
            self.st.bits = d["bits"]
            self.st.sleep_type = d["sleep_type"]
            self.st.policy = d["policy"]
            self.st.is_night = d["is_night"]
            self.st.is_dark = d["is_dark"]
            self.st.rtc_night = d["rtc_night"]
            self.st.ldr_val = d["ldr_val"]
            if self.st.raw_ldr == 0:
                self.st.raw_ldr = d["ldr_val"]
            self.st.th_dark = d["th_dark"]
            self.st.th_light = d["th_light"]
            self.st.rtc_str = d["rtc_str"]
            self.st.win_start = d["win_start"]
            self.st.win_end = d["win_end"]
            self.st.cyc_done = d["cyc_done"]
            self.st.cyc_target = d["cyc_target"]
            self.st.base_ms = d["base_ms"]
            self.st.beep_en = d["beep_en"]
            self.st.wdt_cnt = d["wdt_cnt"]
            self.st.wakes_cnt = d["wakes_cnt"]
            self.st.t_ms = d["t_ms"]
            self.sleep_var.set(self.st.sleep_type)
            self.policy_var.set(self.st.policy)
            self._sync_ui()
        elif kind == "SENSOR":
            self.st.sleeping = False
            self.st.raw_ldr = d["raw_ldr"]
            self.st.ldr_val = d["ldr_val"]
            self.st.sim_ldr = d["sim_ldr"]
            self.st.is_dark = d["is_dark"]
            self.st.th_dark = d["th_dark"]
            self.st.th_light = d["th_light"]
            self.st.rtc_status = d["rtc_status"]
            self.st.rtc_date = d["rtc_date"]
            self.st.rtc_str = d["rtc_str"]
            self.st.sim_hour = d["sim_hour"]
            self.st.rtc_night = d["rtc_night"]
            self.st.win_start = d["win_start"]
            self.st.win_end = d["win_end"]
            self.st.policy = d["policy"]
            self.st.is_night = d["is_night"]
            self.st.t_ms = d["t_ms"]
            self._sync_ui()
        elif kind == "EV_PHASE":
            self.st.sleeping = False
            self.st.phase = d["phase"]
            self.st.bits = d["bits"]
            self.st.t_ms = d["t_ms"]
            self._sync_ui()
        elif kind == "SLEEP_ENTER":
            self.st.sleeping = True
            self.auto_poll_var.set(False)
            self.st.run_state = "NIGHT_SLEEP"
            self.st.sleep_type = d["sleep_type"]
            self.st.phase = "NIGHT_ON"
            self.st.bits = "010"
            self._sync_ui()
        elif kind == "WAKE":
            self.st.sleeping = False
            self._sync_ui()
        elif kind == "RTC":
            self.st.rtc_status = d["rtc_status"]
            self.st.rtc_date = d["rtc_date"]
            self.st.rtc_str = d["rtc_str"]
            self._sync_ui()
        elif kind == "REGS":
            self.lbl_regs.set(d["raw"])

    def _sync_ui(self):
        s = self.st
        self.lbl_op.set(f"{s.op_mode} (POL={s.policy})")
        self.lbl_run.set(f"{s.run_state} {'[СПИТ]' if s.sleeping else '[АКТИВЕН]'}")
        self.lbl_phase.set(s.phase)
        self.lbl_sleep.set(s.sleep_type)
        self.lbl_night.set(f"{'НОЧЬ' if s.is_night else 'ДЕНЬ'} (DARK={int(s.is_dark)}, RTCN={int(s.rtc_night)})")
        self.lbl_cyc.set(f"{s.cyc_done}/{s.cyc_target} (BASE {s.base_ms} мс)")
        self.lbl_wdt.set(f"WDT={s.wdt_cnt}  WAKES={s.wakes_cnt}  T={s.t_ms} мс")

        volts = s.raw_ldr * 5.0 / 1023.0
        sim_note = f" [SIM={s.sim_ldr}]" if s.sim_ldr >= 0 else ""
        self.ldr_disp_var.set(
            f"RAW ADC0: {s.raw_ldr} ({volts:.2f} В){sim_note} | Пороги: {s.th_dark}/{s.th_light} | {'ТЕМНО' if s.is_dark else 'СВЕТЛО'}"
        )
        sim_h = f" [SIM H={s.sim_hour}]" if s.sim_hour >= 0 else ""
        self.rtc_disp_var.set(
            f"RTC ({s.rtc_status}): {s.rtc_date} {s.rtc_str}{sim_h} | Окно {s.win_start}:00–{s.win_end}:00 | {'НОЧЬ' if s.rtc_night else 'ДЕНЬ'}"
        )

        self.lamp_canvas.itemconfig(self.oval_r, fill="#ef4444" if s.bits[0] == "1" else "#401010")
        self.lamp_canvas.itemconfig(self.oval_y, fill="#facc15" if s.bits[1] == "1" else "#403810")
        self.lamp_canvas.itemconfig(self.oval_g, fill="#22c55e" if s.bits[2] == "1" else "#103818")
        self._draw_ldr_bar()

    def _draw_ldr_bar(self):
        c = self.ldr_canvas
        c.delete("all")
        w = max(c.winfo_width(), 300)
        h = max(c.winfo_height(), 40)
        pad = 12
        pw = w - 2 * pad

        def x_of(val: int) -> float:
            return pad + (max(0, min(1023, val)) / 1023.0) * pw

        xd = x_of(self.st.th_dark)
        xl = x_of(self.st.th_light)
        # Три зоны: темно / гистерезис / светло
        c.create_rectangle(pad, 8, xd, h - 14, fill="#fecaca", outline="")
        c.create_rectangle(xd, 8, xl, h - 14, fill="#fef08a", outline="")
        c.create_rectangle(xl, 8, w - pad, h - 14, fill="#bbf7d0", outline="")
        c.create_rectangle(pad, 8, w - pad, h - 14, outline="#64748b")

        c.create_line(xd, 4, xd, h - 10, fill="#b91c1c", width=2)
        c.create_line(xl, 4, xl, h - 10, fill="#15803d", width=2)
        c.create_text(xd, h - 6, text=str(self.st.th_dark), font=("Consolas", 8), fill="#b91c1c")
        c.create_text(xl, h - 6, text=str(self.st.th_light), font=("Consolas", 8), fill="#15803d")

        # Маркер реального RAW ADC0
        xr = x_of(self.st.raw_ldr)
        c.create_line(xr, 4, xr, h - 12, fill="#0f172a", width=3)
        c.create_oval(xr - 5, 13, xr + 5, 23, fill="#0284c7", outline="#0f172a")
        c.create_text(pad + 2, h - 6, text="0", anchor="w", font=("Consolas", 8), fill="#475569")
        c.create_text(w - pad - 2, h - 6, text="1023", anchor="e", font=("Consolas", 8), fill="#475569")

    # ---------- Прошивка ----------
    def scan_tools(self):
        self._append_log(self.flash_log, "# Поиск arduino-cli, Arduino IDE и avrdude...")
        res = detect_tools()
        for key, pvar, svar, lbl, ok_t, no_t in [
            ("arduino_cli", self.cli_path_var, self.cli_status_var, self.cli_lbl, "НАЙДЕН", "НЕ НАЙДЕН"),
            ("arduino_ide", self.ide_path_var, self.ide_status_var, self.ide_lbl, "НАЙДЕНА", "НЕ НАЙДЕНА"),
            ("avrdude", self.dude_path_var, self.dude_status_var, self.dude_lbl, "НАЙДЕН", "НЕ НАЙДЕН"),
        ]:
            info = res[key]
            if info["found"]:
                pvar.set(info["path"])
                svar.set(ok_t)
                lbl.configure(style="Ok.TLabel")
                self._append_log(self.flash_log, f"[OK] {key}: {info['path']} | {info['info']}")
                if key == "avrdude":
                    self.dude_conf_var.set(info.get("conf", ""))
            else:
                svar.set(no_t)
                lbl.configure(style="Miss.TLabel")

    def _browse_tool(self, kind: str):
        p = filedialog.askopenfilename()
        if not p:
            return
        if kind == "cli":
            self.cli_path_var.set(p); self.cli_status_var.set("ВЫБРАН"); self.cli_lbl.configure(style="Ok.TLabel")
        elif kind == "ide":
            self.ide_path_var.set(p); self.ide_status_var.set("ВЫБРАНА"); self.ide_lbl.configure(style="Ok.TLabel")
        elif kind == "dude":
            self.dude_path_var.set(p); self.dude_conf_var.set(find_avrdude_conf(p)); self.dude_status_var.set("ВЫБРАН"); self.dude_lbl.configure(style="Ok.TLabel")

    def _browse_sketch(self):
        d = filedialog.askdirectory()
        if d:
            self.sketch_dir_var.set(d)

    def _browse_hex(self):
        p = filedialog.askopenfilename(filetypes=[("Intel HEX", "*.hex"), ("All", "*.*")])
        if p:
            self.hex_path_var.set(p)

    def _run_sub(self, cmd: List[str], release_port: bool = False, reconnect: bool = False):
        if self.flash_running:
            return
        if not cmd or not os.path.isfile(cmd[0]):
            messagebox.showwarning("Инструмент", "Файл инструмента не найден.")
            return
        if release_port and self.ser is not None:
            self._disconnect()
        self.flash_running = True
        self._append_log(self.flash_log, "\n>> " + " ".join(cmd))

        def worker():
            rc = -1
            try:
                kw = {"creationflags": getattr(subprocess, "CREATE_NO_WINDOW", 0)} if os.name == "nt" else {}
                self.flash_proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **kw)
                assert self.flash_proc.stdout is not None
                for raw in iter(self.flash_proc.stdout.readline, b""):
                    self.flash_queue.put(("LINE", decode_console_bytes(raw).rstrip("\r\n")))
                rc = self.flash_proc.wait()
            except Exception as exc:
                self.flash_queue.put(("LINE", f"[ERROR] {exc}"))
            finally:
                self.flash_proc = None
                self.flash_queue.put(("DONE", f"{rc}|{1 if (reconnect and rc == 0) else 0}"))

        threading.Thread(target=worker, daemon=True).start()

    def _stop_flash(self):
        if self.flash_proc:
            try:
                self.flash_proc.terminate()
            except Exception:
                pass

    def _cli_run(self, upload: bool, skip_compile: bool):
        cli = self.cli_path_var.get().strip()
        sk = self.sketch_dir_var.get().strip()
        fqbn = self.fqbn_var.get().strip()
        port = normalize_port(self.flash_port_var.get())
        self.flash_port_var.set(port)
        if not upload:
            self._run_sub([cli, "compile", "--fqbn", fqbn, sk])
        elif skip_compile:
            self._run_sub([cli, "upload", "-p", port, "--fqbn", fqbn, sk, "--verbose"], True, self.reconnect_after_var.get())
        else:
            self._run_sub([cli, "compile", "-u", "-p", port, "--fqbn", fqbn, sk], True, self.reconnect_after_var.get())

    def _launch_ide(self):
        ide = self.ide_path_var.get().strip()
        sk = self.sketch_dir_var.get().strip()
        ino = os.path.join(sk, os.path.basename(sk) + ".ino")
        target = ino if os.path.isfile(ino) else sk
        if os.path.exists(ide):
            subprocess.Popen([ide] + ([target] if target else []))

    def _dude_check(self, mode: str):
        dude = self.dude_path_var.get().strip()
        conf = self.dude_conf_var.get().strip()
        base = [dude] + (["-C", conf] if conf and os.path.isfile(conf) else [])
        if mode == "urclock":
            port = normalize_port(self.flash_port_var.get())
            self._run_sub(base + ["-c", "urclock", "-p", "m328pb", "-P", port, "-b", "115200", "-n", "-v"], True)
        else:
            self._run_sub(base + ["-c", "usbasp-clone", "-p", "m328pb", "-P", "usb", "-n", "-v"], False)

    def _dude_flash_hex(self):
        hx = self.hex_path_var.get().strip()
        if not os.path.isfile(hx):
            messagebox.showwarning("HEX", "Выберите существующий .hex файл.")
            return
        port = normalize_port(self.flash_port_var.get())
        if not messagebox.askyesno("Запись Flash", f"Записать {os.path.basename(hx)} через {port}?"):
            return
        dude = self.dude_path_var.get().strip()
        conf = self.dude_conf_var.get().strip()
        base = [dude] + (["-C", conf] if conf and os.path.isfile(conf) else [])
        self._run_sub(base + ["-c", "urclock", "-p", "m328pb", "-P", port, "-b", "115200", "-D", "-xnometadata", "-U", f"flash:w:{hx}:i"],
                      True, self.reconnect_after_var.get())

    def _poll_queues(self):
        try:
            while True:
                kind, payload = self.rx_queue.get_nowait()
                if kind == "LINE":
                    self._handle_line(payload)
                elif kind == "SYS_ERR":
                    self._append_log(self.work_log, f"# Ошибка порта: {payload}")
                    self._disconnect()
        except queue.Empty:
            pass
        try:
            while True:
                kind, payload = self.flash_queue.get_nowait()
                if kind == "LINE":
                    self._append_log(self.flash_log, payload)
                elif kind == "DONE":
                    rc_s, rec_s = payload.split("|")
                    self.flash_running = False
                    self._append_log(self.flash_log, f"# exit code = {rc_s}")
                    if rec_s == "1" and HAS_SERIAL:
                        self.port_var.set(self.flash_port_var.get())
                        self.root.after(450, self._connect)
        except queue.Empty:
            pass
        self.root.after(60, self._poll_queues)

    def _on_close(self):
        self._stop_flash()
        self._disconnect()
        self.root.destroy()


def main():
    root = tk.Tk()
    NightApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
