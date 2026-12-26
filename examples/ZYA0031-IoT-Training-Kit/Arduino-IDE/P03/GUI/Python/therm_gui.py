#!/usr/bin/env python3
"""
KONTAKTS | NANO-P03 THERM/1 — Python / Tkinter GUI
Универсальный термостат и PID-регулятор (ATmega328PB: Timer1/2/3/4, ADC1 NTC, ADC8, Bandgap VCC, DS1307Z, EEPROM)

Возможности:
  - Живой график T(t), SP(t), OUT1(t), OUT2(t) на встроенном Canvas (без matplotlib)
  - Мнемосхема светофора ZYA0031: Красный (Нагрев OUT1), Жёлтый (Активный элемент / задержка / авария), Зелёный (Охлаждение / Ступень 2)
  - Все 4 топологии (1H, 1C, 2HC, 2ST), 3 типа выхода (PWM, SLOW, RELAY), 4 закона (ONOFF, PID, MANUAL, AUTOTUNE)
  - Настройка PID + опции (Ts, dAlpha, SLOW окно, minPulse) + релейный AUTOTUNE (ZN / TL)
  - Задержки защиты (START, MIN_OFF, MIN_ON, INTERLOCK), выдержка SOAK, 4-шаговый RAMP, расписание DS1307Z
  - Выбор датчика (NTC / PLANT / SIM), параметры модели PLANT, калибровка NTC, EEPROM SAVE/LOAD, вкладка прошивки
"""

from __future__ import annotations

import collections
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
from typing import Deque, Dict, List, Optional, Tuple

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


# ===================== Чистая логика протокола THERM/1 (unit-тестируется) =====================

STATE_RE = re.compile(
    r"^STATE\s+(RUN|STOP)\s+(ONOFF|PID|MANUAL|AUTOTUNE)\s+(1H|1C|2HC|2ST)\s+(PWM|SLOW|RELAY)\s+"
    r"SRC=(NTC|PLANT|SIM)\s+PROG=(OFF|SOAK|RAMP|SCHED)\s+FLT=(\S+)\s+"
    r"TEMP=(-?\d+(?:\.\d+)?)\s+SP=(-?\d+(?:\.\d+)?)\s+"
    r"OUT1=(-?\d+(?:\.\d+)?)\s+OUT2=(-?\d+(?:\.\d+)?)\s+"
    r"P1=(\d+)\s+P2=(\d+)\s+ACT=([01])\s+BLK=([01])\s+"
    r"P=(-?\d+(?:\.\d+)?)\s+I=(-?\d+(?:\.\d+)?)\s+D=(-?\d+(?:\.\d+)?)\s+"
    r"ADC=(\d+)\s+T=(\d+)$"
)

DIAG_RE = re.compile(
    r"^DIAG\s+VCC=(\d+)mV\s+MCUT=(-?\d+(?:\.\d+)?)C\s+(?:ADC8=(\d+)\s+)?ADC1=(\d+)\s+"
    r"B=(\d+)\s+R0=(\d+)\s+KP=(-?\d+(?:\.\d+)?)\s+KI=(-?\d+(?:\.\d+)?)\s+KD=(-?\d+(?:\.\d+)?)\s+"
    r"TS=(\d+)\s+WIN=(\d+)\s+DEL=(\d+)/(\d+)/(\d+)/(\d+)\s+RTC=(\S+)\s+STEPS=(\d+)$"
)

ATUNE_DONE_RE = re.compile(
    r"^EV\s+ATUNE_DONE\s+Ku=(-?\d+(?:\.\d+)?)\s+Tu=(-?\d+(?:\.\d+)?)\s+"
    r"ZN=(-?\d+(?:\.\d+)?)/(-?\d+(?:\.\d+)?)/(-?\d+(?:\.\d+)?)\s+"
    r"TL=(-?\d+(?:\.\d+)?)/(-?\d+(?:\.\d+)?)/(-?\d+(?:\.\d+)?)$"
)


@dataclass
class ThermState:
    running: bool = True
    ctrl: str = "PID"
    topology: str = "2HC"
    out_type: str = "PWM"
    src: str = "NTC"
    prog: str = "OFF"
    fault: str = "NONE"
    temp_c: float = 24.0
    sp_c: float = 35.0
    out1: float = 0.0
    out2: float = 0.0
    p1: int = 0
    p2: int = 0
    act: bool = False
    blk: bool = False
    p_term: float = 0.0
    i_term: float = 0.0
    d_term: float = 0.0
    adc1: int = 512
    t_ms: int = 0
    vcc_mv: int = 5000
    mcu_temp_c: float = 25.0
    adc8: int = 292
    rtc_str: str = "—"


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


def parse_line(line: str) -> Tuple[str, dict]:
    s = (line or "").strip()
    if not s:
        return ("EMPTY", {})
    if s == "THERM/1":
        return ("BANNER", {"proto": s})
    m = STATE_RE.match(s)
    if m:
        return ("STATE", {
            "running": m.group(1) == "RUN",
            "ctrl": m.group(2),
            "topology": m.group(3),
            "out_type": m.group(4),
            "src": m.group(5),
            "prog": m.group(6),
            "fault": m.group(7),
            "temp_c": float(m.group(8)),
            "sp_c": float(m.group(9)),
            "out1": float(m.group(10)),
            "out2": float(m.group(11)),
            "p1": int(m.group(12)),
            "p2": int(m.group(13)),
            "act": m.group(14) == "1",
            "blk": m.group(15) == "1",
            "p_term": float(m.group(16)),
            "i_term": float(m.group(17)),
            "d_term": float(m.group(18)),
            "adc1": int(m.group(19)),
            "t_ms": int(m.group(20)),
        })
    m = DIAG_RE.match(s)
    if m:
        return ("DIAG", {
            "vcc_mv": int(m.group(1)),
            "mcu_temp_c": float(m.group(2)),
            "adc8": int(m.group(3)) if m.group(3) is not None else 0,
            "adc1": int(m.group(4)),
            "beta": int(m.group(5)),
            "r0": int(m.group(6)),
            "kp": float(m.group(7)),
            "ki": float(m.group(8)),
            "kd": float(m.group(9)),
            "ts": int(m.group(10)),
            "win": int(m.group(11)),
            "del_start": int(m.group(12)),
            "del_minoff": int(m.group(13)),
            "del_minon": int(m.group(14)),
            "del_ilk": int(m.group(15)),
            "rtc_str": m.group(16),
            "steps": int(m.group(17)),
        })
    m = ATUNE_DONE_RE.match(s)
    if m:
        return ("ATUNE_DONE", {
            "ku": float(m.group(1)),
            "tu": float(m.group(2)),
            "zn": (float(m.group(3)), float(m.group(4)), float(m.group(5))),
            "tl": (float(m.group(6)), float(m.group(7)), float(m.group(8))),
        })
    if s.startswith("REGS "):
        return ("REGS", {"raw": s})
    if s.startswith("EV "):
        return ("EV", {"raw": s})
    if s.startswith("ERR "):
        return ("ERR", {"code": s[4:].strip()})
    return ("OTHER", {"raw": s})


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
        c1 = os.path.join(cur, "NANO_P03_ThermostatPID", "NANO_P03_ThermostatPID.ino")
        if os.path.isfile(c1):
            return os.path.dirname(c1)
        c2 = os.path.join(cur, "NANO_P03_ThermostatPID.ino")
        if os.path.isfile(c2):
            return cur
        parent = os.path.dirname(cur)
        if parent == cur:
            break
        cur = parent
    return ""


def detect_tools() -> Dict[str, str]:
    env = os.environ
    pf = env.get("ProgramFiles", r"C:\Program Files")
    local = env.get("LOCALAPPDATA", "")
    cli_cands = [
        shutil.which("arduino-cli") or "",
        r"C:\Tools\arduino-cli\arduino-cli.exe",
        os.path.join(local, "Programs", "Arduino CLI", "arduino-cli.exe") if local else "",
        os.path.join(pf, "Arduino IDE", "resources", "app", "lib", "backend", "resources", "arduino-cli.exe"),
        "/usr/local/bin/arduino-cli", "/usr/bin/arduino-cli",
    ]
    cli = _first_existing([c for c in cli_cands if c])
    return {"arduino_cli": cli[0] if cli else ""}


# ===================== GUI =====================

class ThermApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("KONTAKTS | NANO-P03 THERM/1 — Термостат и PID-регулятор (ATmega328PB)")
        self.root.geometry("1260x840")
        self.root.minsize(1060, 740)

        self.ser = None
        self.rx_stop = threading.Event()
        self.rx_queue: "queue.Queue[Tuple[str, str]]" = queue.Queue()
        self.flash_queue: "queue.Queue[Tuple[str, str]]" = queue.Queue()
        self.flash_running = False
        self.flash_proc: Optional[subprocess.Popen] = None

        self.st = ThermState()
        self.history: Deque[Tuple[float, float, float, float]] = collections.deque(maxlen=240)

        script_dir = os.path.dirname(os.path.abspath(__file__))
        self.sketch_dir_var = tk.StringVar(value=find_sketch_dir(script_dir))
        self.cli_path_var = tk.StringVar(value=detect_tools()["arduino_cli"])
        self.fqbn_var = tk.StringVar(value=DEFAULT_FQBN)

        # Подключение
        self.port_var = tk.StringVar(value="COM4")
        self.baud_var = tk.StringVar(value=str(DEFAULT_BAUD))
        self.conn_status_var = tk.StringVar(value="Отключено" if HAS_SERIAL else "pyserial не установлен")
        self.stream_en_var = tk.BooleanVar(value=True)

        # Телеметрия
        self.lbl_big_temp = tk.StringVar(value="—.— °C")
        self.lbl_big_sp = tk.StringVar(value="SP: —.— °C")
        self.lbl_status_line = tk.StringVar(value="STOP | PID | 2HC | PWM | SRC=NTC | FLT=NONE")
        self.lbl_pid_terms = tk.StringVar(value="OUT1=0.0%  OUT2=0.0%  |  P=0.0  I=0.0  D=0.0  |  ADC1=—")
        self.lbl_diag = tk.StringVar(value="DIAG: нажмите DIAG (VCC, MCUT, RTC)")
        self.lbl_atune = tk.StringVar(value="AUTOTUNE: ожидание")

        # Параметры управления
        self.top_var = tk.StringVar(value="2HC")
        self.out_var = tk.StringVar(value="PWM")
        self.ctrl_var = tk.StringVar(value="PID")
        self.src_var = tk.StringVar(value="NTC")
        self.sp_var = tk.StringVar(value="35.0")
        self.hyst_lo_var = tk.StringVar(value="1.0")
        self.hyst_hi_var = tk.StringVar(value="1.0")
        self.db_var = tk.StringVar(value="1.0")
        self.boost_var = tk.StringVar(value="5.0")

        self.kp_var = tk.StringVar(value="12.0")
        self.ki_var = tk.StringVar(value="0.40")
        self.kd_var = tk.StringVar(value="4.0")
        self.ts_var = tk.StringVar(value="200")
        self.dalpha_var = tk.StringVar(value="0.30")
        self.slow_win_var = tk.StringVar(value="4")
        self.min_pulse_var = tk.StringVar(value="200")
        self.man1_var = tk.StringVar(value="50")
        self.man2_var = tk.StringVar(value="0")

        # Задержки, программы, модель, калибровка
        self.del_start_var = tk.StringVar(value="0")
        self.del_minoff_var = tk.StringVar(value="0")
        self.del_minon_var = tk.StringVar(value="0")
        self.del_ilk_var = tk.StringVar(value="2")

        self.soak_sp_var = tk.StringVar(value="45.0")
        self.soak_sec_var = tk.StringVar(value="30")
        self.soak_band_var = tk.StringVar(value="1.0")

        self.sched_hd_var = tk.StringVar(value="7")
        self.sched_hn_var = tk.StringVar(value="22")
        self.sched_spd_var = tk.StringVar(value="35.0")
        self.sched_spn_var = tk.StringVar(value="22.0")

        self.plant_amb_var = tk.StringVar(value="24.0")
        self.plant_tau_var = tk.StringVar(value="12.0")
        self.plant_gh_var = tk.StringVar(value="0.90")
        self.plant_gc_var = tk.StringVar(value="0.45")
        self.sim_temp_var = tk.StringVar(value="30.0")

        self.ntc_beta_var = tk.StringVar(value="3950")
        self.ntc_r0_var = tk.StringVar(value="10000")
        self.ntc_rser_var = tk.StringVar(value="10000")
        self.ntc_off_var = tk.StringVar(value="0.0")

        self.beep_var = tk.BooleanVar(value=False)
        self.raw_cmd_var = tk.StringVar(value="")

        self._build_style()
        self._build_ui()
        self._refresh_ports()
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)
        self.root.after(50, self._poll_queues)

    def _build_style(self):
        style = ttk.Style(self.root)
        try:
            if "clam" in style.theme_names():
                style.theme_use("clam")
        except Exception:
            pass
        style.configure("Hdr.TFrame", background="#102a43")
        style.configure("HdrT.TLabel", background="#102a43", foreground="#ffffff", font=("Segoe UI", 13, "bold"))
        style.configure("HdrS.TLabel", background="#102a43", foreground="#bcccdc", font=("Segoe UI", 9))
        style.configure("BigT.TLabel", font=("Consolas", 20, "bold"), foreground="#0f172a")
        style.configure("Val.TLabel", font=("Consolas", 10, "bold"))

    def _build_ui(self):
        hdr = ttk.Frame(self.root, style="Hdr.TFrame", padding=(14, 8))
        hdr.pack(fill="x")
        ttk.Label(hdr, text="KONTAKTS  |  NANO-P03 THERM/1 — Термостат и PID-регулятор", style="HdrT.TLabel").pack(anchor="w")
        ttk.Label(hdr, text="ATmega328PB (16 МГц) · Timer1 (PWM 250 Гц) + Timer2 (1 мс) + Timer3 (Ts PID) + Timer4 (SLOW_PWM) + NTC + PLANT + DS1307Z", style="HdrS.TLabel").pack(anchor="w")

        conn = ttk.Frame(self.root, padding=(10, 6))
        conn.pack(fill="x")
        ttk.Label(conn, text="Порт:").pack(side="left")
        self.port_cb = ttk.Combobox(conn, textvariable=self.port_var, width=10)
        self.port_cb.pack(side="left", padx=4)
        ttk.Button(conn, text="Обновить", command=self._refresh_ports).pack(side="left", padx=2)
        ttk.Entry(conn, textvariable=self.baud_var, width=8).pack(side="left", padx=4)
        self.btn_connect = ttk.Button(conn, text="Подключить", command=self._toggle_connect)
        self.btn_connect.pack(side="left", padx=4)
        ttk.Checkbutton(conn, text="Поток графика 250 мс", variable=self.stream_en_var, command=self._toggle_stream).pack(side="left", padx=8)
        ttk.Button(conn, text="RUN", width=6, command=lambda: self._send("RUN 1")).pack(side="left", padx=2)
        ttk.Button(conn, text="STOP", width=6, command=lambda: self._send("RUN 0")).pack(side="left", padx=2)
        ttk.Button(conn, text="ACK аварии", command=lambda: self._send("ACK")).pack(side="left", padx=2)
        ttk.Button(conn, text="DIAG", width=6, command=lambda: self._send("DIAG")).pack(side="left", padx=2)
        ttk.Button(conn, text="REGS", width=6, command=lambda: self._send("REGS")).pack(side="left", padx=2)
        ttk.Label(conn, textvariable=self.conn_status_var, style="Val.TLabel").pack(side="right", padx=6)

        nb = ttk.Notebook(self.root)
        nb.pack(fill="both", expand=True, padx=8, pady=(0, 8))
        self.tab_main = ttk.Frame(nb, padding=6)
        self.tab_prog = ttk.Frame(nb, padding=8)
        self.tab_flash = ttk.Frame(nb, padding=8)
        nb.add(self.tab_main, text="  Регулятор, график и PID  ")
        nb.add(self.tab_prog, text="  Задержки, SOAK / RAMP / Расписание, NTC и EEPROM  ")
        nb.add(self.tab_flash, text="  Прошивка (arduino-cli)  ")

        self._build_main_tab()
        self._build_prog_tab()
        self._build_flash_tab()

    def _build_main_tab(self):
        t = self.tab_main
        t.columnconfigure(1, weight=1)
        t.rowconfigure(1, weight=1)

        # Левая панель управления
        left = ttk.Frame(t)
        left.grid(row=0, column=0, rowspan=2, sticky="ns", padx=(0, 8))

        # Светофор индикации + цифровые показания
        st_box = ttk.LabelFrame(left, text="Индикация стенда ZYA0031 (JP12)", padding=6)
        st_box.pack(fill="x", pady=(0, 6))
        self.lamp_cv = tk.Canvas(st_box, width=62, height=136, bg="#1f2933", highlightthickness=0)
        self.lamp_cv.grid(row=0, column=0, rowspan=4, padx=(2, 10))
        self.ov_r = self.lamp_cv.create_oval(12, 8, 50, 46, fill="#401010", outline="#64748b")
        self.ov_y = self.lamp_cv.create_oval(12, 50, 50, 88, fill="#403810", outline="#64748b")
        self.ov_g = self.lamp_cv.create_oval(12, 92, 50, 130, fill="#103818", outline="#64748b")
        ttk.Label(st_box, textvariable=self.lbl_big_temp, style="BigT.TLabel").grid(row=0, column=1, sticky="w")
        ttk.Label(st_box, textvariable=self.lbl_big_sp, style="Val.TLabel").grid(row=1, column=1, sticky="w")
        ttk.Label(st_box, text="Кр=Нагрев  Жёлт=Активен  Зел=Охл/Ст2", font=("Segoe UI", 8), foreground="#475569").grid(row=2, column=1, sticky="w")
        ttk.Label(st_box, textvariable=self.lbl_diag, font=("Consolas", 8), foreground="#334e68", wraplength=270).grid(row=3, column=1, sticky="w")

        # Конфигурация выходов и закона
        cfg_box = ttk.LabelFrame(left, text="Топология, тип выхода и закон регулирования", padding=6)
        cfg_box.pack(fill="x", pady=(0, 6))

        r1 = ttk.Frame(cfg_box); r1.pack(fill="x", pady=2)
        ttk.Label(r1, text="Выходы:", width=9).pack(side="left")
        for code, lbl in [("1H", "1H Нагр"), ("1C", "1C Охл"), ("2HC", "2HC Н+О"), ("2ST", "2ST 2-ст")]:
            ttk.Radiobutton(r1, text=lbl, variable=self.top_var, value=code, command=lambda c=code: self._send(f"TOPOLOGY {c}")).pack(side="left", padx=2)

        r2 = ttk.Frame(cfg_box); r2.pack(fill="x", pady=2)
        ttk.Label(r2, text="Каскад:", width=9).pack(side="left")
        for code, lbl in [("PWM", "PWM (T1)"), ("SLOW", "SLOW (T4)"), ("RELAY", "RELAY")]:
            ttk.Radiobutton(r2, text=lbl, variable=self.out_var, value=code, command=lambda c=code: self._send(f"OUTTYPE {c}")).pack(side="left", padx=3)

        r3 = ttk.Frame(cfg_box); r3.pack(fill="x", pady=2)
        ttk.Label(r3, text="Закон:", width=9).pack(side="left")
        for code in ("ONOFF", "PID", "MANUAL"):
            ttk.Radiobutton(r3, text=code, variable=self.ctrl_var, value=code, command=lambda c=code: self._send(f"CTRL {c}")).pack(side="left", padx=4)

        r4 = ttk.Frame(cfg_box); r4.pack(fill="x", pady=2)
        ttk.Label(r4, text="Датчик:", width=9).pack(side="left")
        for code, lbl in [("NTC", "NTC (A1)"), ("PLANT", "Модель PLANT"), ("SIM", "Ручн. SIM")]:
            ttk.Radiobutton(r4, text=lbl, variable=self.src_var, value=code, command=lambda c=code: self._send(f"SENSOR {c}")).pack(side="left", padx=3)

        # Уставка и термостат
        sp_box = ttk.LabelFrame(left, text="Уставка SP, гистерезис и ручное управление", padding=6)
        sp_box.pack(fill="x", pady=(0, 6))
        sr1 = ttk.Frame(sp_box); sr1.pack(fill="x", pady=2)
        ttk.Label(sr1, text="SP (°C):").pack(side="left")
        ttk.Entry(sr1, textvariable=self.sp_var, width=6).pack(side="left", padx=3)
        ttk.Button(sr1, text="Задать SP", command=lambda: self._send(f"SP {self.sp_var.get().strip()}")).pack(side="left", padx=2)
        ttk.Label(sr1, text="  SIM T:").pack(side="left")
        ttk.Entry(sr1, textvariable=self.sim_temp_var, width=5).pack(side="left", padx=2)
        ttk.Button(sr1, text="SIM", width=5, command=lambda: self._send(f"SIM TEMP {self.sim_temp_var.get().strip()}")).pack(side="left")

        sr2 = ttk.Frame(sp_box); sr2.pack(fill="x", pady=2)
        ttk.Label(sr2, text="HYST lo/hi:").pack(side="left")
        ttk.Entry(sr2, textvariable=self.hyst_lo_var, width=4).pack(side="left", padx=2)
        ttk.Entry(sr2, textvariable=self.hyst_hi_var, width=4).pack(side="left", padx=2)
        ttk.Label(sr2, text="DB:").pack(side="left", padx=(4, 0))
        ttk.Entry(sr2, textvariable=self.db_var, width=4).pack(side="left", padx=2)
        ttk.Label(sr2, text="Boost:").pack(side="left", padx=(4, 0))
        ttk.Entry(sr2, textvariable=self.boost_var, width=4).pack(side="left", padx=2)
        ttk.Button(sr2, text="OK", width=4, command=self._apply_hyst_db).pack(side="right")

        sr3 = ttk.Frame(sp_box); sr3.pack(fill="x", pady=2)
        ttk.Label(sr3, text="MANUAL OUT1/2 (%):").pack(side="left")
        ttk.Entry(sr3, textvariable=self.man1_var, width=5).pack(side="left", padx=2)
        ttk.Entry(sr3, textvariable=self.man2_var, width=5).pack(side="left", padx=2)
        ttk.Button(sr3, text="Задать MAN", command=lambda: self._send(f"MAN {self.man1_var.get().strip()} {self.man2_var.get().strip()}")).pack(side="right")

        # PID и Автонастройка
        pid_box = ttk.LabelFrame(left, text="PID-регулятор и релейный AUTOTUNE (Острём–Хегглунд)", padding=6)
        pid_box.pack(fill="x", pady=(0, 6))
        pr1 = ttk.Frame(pid_box); pr1.pack(fill="x", pady=2)
        ttk.Label(pr1, text="Kp:").pack(side="left"); ttk.Entry(pr1, textvariable=self.kp_var, width=6).pack(side="left", padx=2)
        ttk.Label(pr1, text="Ki:").pack(side="left"); ttk.Entry(pr1, textvariable=self.ki_var, width=6).pack(side="left", padx=2)
        ttk.Label(pr1, text="Kd:").pack(side="left"); ttk.Entry(pr1, textvariable=self.kd_var, width=6).pack(side="left", padx=2)
        ttk.Button(pr1, text="Применить PID", command=lambda: self._send(f"PID {self.kp_var.get().strip()} {self.ki_var.get().strip()} {self.kd_var.get().strip()}")).pack(side="right")

        pr2 = ttk.Frame(pid_box); pr2.pack(fill="x", pady=2)
        ttk.Label(pr2, text="Ts(мс):").pack(side="left"); ttk.Entry(pr2, textvariable=self.ts_var, width=5).pack(side="left", padx=2)
        ttk.Label(pr2, text="dA:").pack(side="left"); ttk.Entry(pr2, textvariable=self.dalpha_var, width=4).pack(side="left", padx=2)
        ttk.Label(pr2, text="Win(с):").pack(side="left"); ttk.Entry(pr2, textvariable=self.slow_win_var, width=4).pack(side="left", padx=2)
        ttk.Button(pr2, text="PIDOPT", command=lambda: self._send(f"PIDOPT {self.ts_var.get().strip()} {self.dalpha_var.get().strip()} {self.slow_win_var.get().strip()} {self.min_pulse_var.get().strip()}")).pack(side="right")

        pr3 = ttk.Frame(pid_box); pr3.pack(fill="x", pady=(4, 2))
        ttk.Button(pr3, text="AUTOTUNE Старт", command=lambda: self._send("AUTOTUNE START 80 0.5")).pack(side="left", padx=2)
        ttk.Button(pr3, text="Стоп", width=6, command=lambda: self._send("AUTOTUNE STOP")).pack(side="left", padx=2)
        ttk.Button(pr3, text="Применить TL", command=lambda: self._send("AUTOTUNE APPLY TL")).pack(side="left", padx=2)
        ttk.Button(pr3, text="Применить ZN", command=lambda: self._send("AUTOTUNE APPLY ZN")).pack(side="left", padx=2)
        ttk.Label(pid_box, textvariable=self.lbl_atune, font=("Consolas", 8), foreground="#1d4ed8", wraplength=340).pack(anchor="w")

        # Правая панель: живой график + журнал
        right = ttk.Frame(t)
        right.grid(row=0, column=1, rowspan=2, sticky="nsew")
        right.columnconfigure(0, weight=1)
        right.rowconfigure(0, weight=3)
        right.rowconfigure(1, weight=2)

        plt_box = ttk.LabelFrame(right, text="Живой график процесса: T(t) синий · SP(t) оранжевый · OUT1(t) красный · OUT2(t) зелёный", padding=4)
        plt_box.grid(row=0, column=0, sticky="nsew", pady=(0, 6))
        plt_box.columnconfigure(0, weight=1)
        plt_box.rowconfigure(1, weight=1)
        hdr_p = ttk.Frame(plt_box); hdr_p.grid(row=0, column=0, sticky="ew")
        ttk.Label(hdr_p, textvariable=self.lbl_status_line, style="Val.TLabel").pack(side="left")
        ttk.Button(hdr_p, text="Очистить график", command=self._clear_plot).pack(side="right")
        self.plot_cv = tk.Canvas(plt_box, bg="#0f172a", highlightthickness=1, highlightbackground="#334155", height=280)
        self.plot_cv.grid(row=1, column=0, sticky="nsew", pady=4)
        self.plot_cv.bind("<Configure>", lambda _e: self._draw_plot())
        ttk.Label(plt_box, textvariable=self.lbl_pid_terms, font=("Consolas", 9), foreground="#1e293b").grid(row=2, column=0, sticky="w")

        log_box = ttk.LabelFrame(right, text="Журнал UART0 (THERM/1)", padding=4)
        log_box.grid(row=1, column=0, sticky="nsew")
        log_box.columnconfigure(0, weight=1); log_box.rowconfigure(0, weight=1)
        self.work_log = tk.Text(log_box, font=("Consolas", 9), wrap="none", bg="#0f172a", fg="#e2e8f0")
        sb = ttk.Scrollbar(log_box, orient="vertical", command=self.work_log.yview)
        self.work_log.configure(yscrollcommand=sb.set)
        self.work_log.grid(row=0, column=0, sticky="nsew"); sb.grid(row=0, column=1, sticky="ns")
        rr = ttk.Frame(log_box); rr.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(4, 0))
        ttk.Label(rr, text="Команда:").pack(side="left")
        ent = ttk.Entry(rr, textvariable=self.raw_cmd_var)
        ent.pack(side="left", fill="x", expand=True, padx=4)
        ent.bind("<Return>", lambda _e: self._send_raw())
        ttk.Button(rr, text="Отправить", command=self._send_raw).pack(side="left", padx=2)
        ttk.Button(rr, text="Очистить", command=lambda: self.work_log.delete("1.0", "end")).pack(side="left")

    def _build_prog_tab(self):
        t = self.tab_prog
        t.columnconfigure(0, weight=1); t.columnconfigure(1, weight=1)

        # Задержки защиты
        d_box = ttk.LabelFrame(t, text="Задержки и защита исполнительного механизма (секунды)", padding=8)
        d_box.grid(row=0, column=0, sticky="ew", padx=(0, 6), pady=4)
        for idx, (lbl, var) in enumerate([
            ("START_DELAY (задержка первого пуска):", self.del_start_var),
            ("MIN_OFF (защита компрессора / пауза):", self.del_minoff_var),
            ("MIN_ON (мин. удержание реле):", self.del_minon_var),
            ("INTERLOCK (пауза нагрев ↔ охлаждение):", self.del_ilk_var),
        ]):
            ttk.Label(d_box, text=lbl).grid(row=idx, column=0, sticky="w", pady=2)
            ttk.Entry(d_box, textvariable=var, width=8).grid(row=idx, column=1, padx=6)
        ttk.Button(d_box, text="Применить DELAY", command=lambda: self._send(
            f"DELAY {self.del_start_var.get().strip()} {self.del_minoff_var.get().strip()} {self.del_minon_var.get().strip()} {self.del_ilk_var.get().strip()}"
        )).grid(row=4, column=0, columnspan=2, sticky="w", pady=(6, 0))

        # Таймер выдержки SOAK и профиль RAMP
        s_box = ttk.LabelFrame(t, text="Таймер выдержки (SOAK) и 4-шаговый профиль RAMP", padding=8)
        s_box.grid(row=0, column=1, sticky="ew", padx=(6, 0), pady=4)
        sr = ttk.Frame(s_box); sr.pack(fill="x", pady=2)
        ttk.Label(sr, text="SOAK SP:").pack(side="left"); ttk.Entry(sr, textvariable=self.soak_sp_var, width=6).pack(side="left", padx=2)
        ttk.Label(sr, text="Сек:").pack(side="left"); ttk.Entry(sr, textvariable=self.soak_sec_var, width=6).pack(side="left", padx=2)
        ttk.Label(sr, text="±Band:").pack(side="left"); ttk.Entry(sr, textvariable=self.soak_band_var, width=5).pack(side="left", padx=2)
        sr2 = ttk.Frame(s_box); sr2.pack(fill="x", pady=4)
        ttk.Button(sr2, text="Запустить SOAK", command=lambda: self._send(f"PROG SOAK {self.soak_sp_var.get().strip()} {self.soak_sec_var.get().strip()} {self.soak_band_var.get().strip()}")).pack(side="left", padx=2)
        ttk.Button(sr2, text="Запустить RAMP (4 шага)", command=lambda: self._send("PROG RAMP")).pack(side="left", padx=2)
        ttk.Button(sr2, text="Остановить PROG", command=lambda: self._send("PROG OFF")).pack(side="left", padx=2)

        # Суточное расписание по DS1307Z
        sc_box = ttk.LabelFrame(t, text="Суточное расписание уставок (часы DS1307Z)", padding=8)
        sc_box.grid(row=1, column=0, sticky="ew", padx=(0, 6), pady=4)
        r1 = ttk.Frame(sc_box); r1.pack(fill="x", pady=2)
        ttk.Label(r1, text="День с (ч):").pack(side="left"); ttk.Entry(r1, textvariable=self.sched_hd_var, width=4).pack(side="left", padx=2)
        ttk.Label(r1, text="Ночь с (ч):").pack(side="left"); ttk.Entry(r1, textvariable=self.sched_hn_var, width=4).pack(side="left", padx=2)
        ttk.Label(r1, text="SP день:").pack(side="left"); ttk.Entry(r1, textvariable=self.sched_spd_var, width=5).pack(side="left", padx=2)
        ttk.Label(r1, text="SP ночь:").pack(side="left"); ttk.Entry(r1, textvariable=self.sched_spn_var, width=5).pack(side="left", padx=2)
        r2 = ttk.Frame(sc_box); r2.pack(fill="x", pady=4)
        ttk.Button(r2, text="Включить SCHED", command=lambda: self._send(f"PROG SCHED {self.sched_hd_var.get().strip()} {self.sched_hn_var.get().strip()} {self.sched_spd_var.get().strip()} {self.sched_spn_var.get().strip()}")).pack(side="left", padx=2)
        ttk.Button(r2, text="Синхр. DS1307Z с ПК", command=self._sync_rtc).pack(side="left", padx=6)
        ttk.Button(r2, text="RTC GET", command=lambda: self._send("RTC GET")).pack(side="left", padx=2)

        # Встроенная тепловая модель PLANT и калибровка NTC
        pl_box = ttk.LabelFrame(t, text="Модель объекта PLANT, калибровка NTC и EEPROM", padding=8)
        pl_box.grid(row=1, column=1, sticky="ew", padx=(6, 0), pady=4)
        p1 = ttk.Frame(pl_box); p1.pack(fill="x", pady=2)
        ttk.Label(p1, text="PLANT Amb/Tau/gH/gC:").pack(side="left")
        for v in (self.plant_amb_var, self.plant_tau_var, self.plant_gh_var, self.plant_gc_var):
            ttk.Entry(p1, textvariable=v, width=5).pack(side="left", padx=2)
        ttk.Button(p1, text="Задать", command=lambda: self._send(f"PLANT {self.plant_amb_var.get().strip()} {self.plant_tau_var.get().strip()} {self.plant_gh_var.get().strip()} {self.plant_gc_var.get().strip()}")).pack(side="right")

        p2 = ttk.Frame(pl_box); p2.pack(fill="x", pady=2)
        ttk.Label(p2, text="NTC Beta/R0/Rser/Off:").pack(side="left")
        for v in (self.ntc_beta_var, self.ntc_r0_var, self.ntc_rser_var, self.ntc_off_var):
            ttk.Entry(p2, textvariable=v, width=6).pack(side="left", padx=2)
        ttk.Button(p2, text="NTC", command=lambda: self._send(f"NTC {self.ntc_beta_var.get().strip()} {self.ntc_r0_var.get().strip()} {self.ntc_rser_var.get().strip()} {self.ntc_off_var.get().strip()}")).pack(side="right")

        p3 = ttk.Frame(pl_box); p3.pack(fill="x", pady=(6, 0))
        ttk.Button(p3, text="EEPROM SAVE", command=lambda: self._send("EEPROM SAVE")).pack(side="left", padx=2)
        ttk.Button(p3, text="EEPROM LOAD", command=lambda: self._send("EEPROM LOAD")).pack(side="left", padx=2)
        ttk.Button(p3, text="DEFAULTS", command=lambda: self._send("EEPROM DEFAULTS")).pack(side="left", padx=2)
        ttk.Checkbutton(p3, text="Зуммер JP7 (BEEP)", variable=self.beep_var, command=lambda: self._send(f"BEEP {1 if self.beep_var.get() else 0}")).pack(side="right")

    def _build_flash_tab(self):
        t = self.tab_flash
        t.columnconfigure(1, weight=1); t.rowconfigure(3, weight=1)
        ttk.Label(t, text="arduino-cli:").grid(row=0, column=0, sticky="w", pady=2)
        ttk.Entry(t, textvariable=self.cli_path_var).grid(row=0, column=1, sticky="ew", padx=4)
        ttk.Label(t, text="Скетч P03:").grid(row=1, column=0, sticky="w", pady=2)
        ttk.Entry(t, textvariable=self.sketch_dir_var).grid(row=1, column=1, sticky="ew", padx=4)
        fr = ttk.Frame(t); fr.grid(row=2, column=0, columnspan=2, sticky="w", pady=6)
        ttk.Button(fr, text="Собрать", command=lambda: self._cli_flash(False)).pack(side="left", padx=2)
        ttk.Button(fr, text="Собрать и прошить", command=lambda: self._cli_flash(True)).pack(side="left", padx=4)
        self.flash_log = tk.Text(t, font=("Consolas", 9), bg="#0f172a", fg="#e2e8f0")
        self.flash_log.grid(row=3, column=0, columnspan=2, sticky="nsew")

    # ---------- UART и логика ----------
    def _append_log(self, w: tk.Text, s: str):
        w.insert("end", s + "\n")
        if int(w.index("end-1c").split(".")[0]) > 1500:
            w.delete("1.0", "200.0")
        w.see("end")

    def _refresh_ports(self):
        ports = sorted({p.device for p in list_ports.comports()}) if (HAS_SERIAL and list_ports) else []
        self.port_cb["values"] = ports
        if ports and (not self.port_var.get() or (self.port_var.get() not in ports and self.port_var.get() == "COM4")):
            self.port_var.set(ports[0])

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
        try:
            baud = int(self.baud_var.get().strip())
        except ValueError:
            return
        self.port_var.set(port)
        try:
            self.ser = serial.Serial(port=port, baudrate=baud, timeout=0.15, write_timeout=1.0)
        except Exception as exc:
            self.ser = None
            messagebox.showerror("UART", str(exc))
            return
        self.rx_stop.clear()
        self.btn_connect.configure(text="Отключить")
        self.conn_status_var.set(f"Подключено: {port}")
        self._append_log(self.work_log, f"# Подключено к {port} @ {baud}")
        threading.Thread(target=self._rx_loop, daemon=True).start()
        self.root.after(1800, self._on_post_connect)

    def _on_post_connect(self):
        if not self.ser:
            return
        self._send("DIAG")
        if self.stream_en_var.get():
            self._send("STREAM 250")

    def _disconnect(self):
        self.rx_stop.set()
        if self.ser is not None:
            try:
                self.ser.write(b"STREAM 0\n")
                self.ser.close()
            except Exception:
                pass
            self.ser = None
        self.btn_connect.configure(text="Подключить")
        self.conn_status_var.set("Отключено")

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
            self.ser.write((cmd.strip() + "\n").encode("ascii"))
            if not quiet:
                self._append_log(self.work_log, f"> {cmd.strip()}")
        except Exception as exc:
            self._append_log(self.work_log, f"# Ошибка: {exc}")

    def _send_raw(self):
        c = self.raw_cmd_var.get().strip()
        if c:
            self._send(c)
            self.raw_cmd_var.set("")

    def _toggle_stream(self):
        if self.ser:
            self._send("STREAM 250" if self.stream_en_var.get() else "STREAM 0")

    def _apply_hyst_db(self):
        self._send(f"HYST {self.hyst_lo_var.get().strip()} {self.hyst_hi_var.get().strip()}")
        self._send(f"DEADBAND {self.db_var.get().strip()}")
        self._send(f"BOOST {self.boost_var.get().strip()}")

    def _sync_rtc(self):
        n = datetime.datetime.now()
        self._send(f"RTC SET {n.year} {n.month} {n.day} {n.hour} {n.minute} {n.second}")
        self.root.after(150, lambda: self._send("RTC GET") if self.ser else None)

    def _clear_plot(self):
        self.history.clear()
        self._draw_plot()

    def _handle_line(self, line: str):
        kind, d = parse_line(line)
        if not (kind == "STATE" and self.stream_en_var.get()):
            self._append_log(self.work_log, f"< {line}")

        if kind == "STATE":
            s = self.st
            s.running = d["running"]; s.ctrl = d["ctrl"]; s.topology = d["topology"]; s.out_type = d["out_type"]
            s.src = d["src"]; s.prog = d["prog"]; s.fault = d["fault"]
            s.temp_c = d["temp_c"]; s.sp_c = d["sp_c"]; s.out1 = d["out1"]; s.out2 = d["out2"]
            s.p1 = d["p1"]; s.p2 = d["p2"]; s.act = d["act"]; s.blk = d["blk"]
            s.p_term = d["p_term"]; s.i_term = d["i_term"]; s.d_term = d["d_term"]
            s.adc1 = d["adc1"]; s.t_ms = d["t_ms"]
            self.history.append((s.temp_c, s.sp_c, s.out1, s.out2))
            self.top_var.set(s.topology); self.out_var.set(s.out_type)
            if s.ctrl in ("ONOFF", "PID", "MANUAL"):
                self.ctrl_var.set(s.ctrl)
            self.src_var.set(s.src)
            self._sync_ui()
        elif kind == "DIAG":
            self.st.vcc_mv = d["vcc_mv"]; self.st.mcu_temp_c = d["mcu_temp_c"]
            self.st.adc8 = d["adc8"]; self.st.rtc_str = d["rtc_str"]
            self.kp_var.set(f"{d['kp']:.2f}"); self.ki_var.set(f"{d['ki']:.3f}"); self.kd_var.set(f"{d['kd']:.2f}")
            self.ts_var.set(str(d["ts"])); self.slow_win_var.set(str(d["win"]))
            self.del_start_var.set(str(d["del_start"])); self.del_minoff_var.set(str(d["del_minoff"]))
            self.del_minon_var.set(str(d["del_minon"])); self.del_ilk_var.set(str(d["del_ilk"]))
            self.lbl_diag.set(f"VCC={d['vcc_mv']}мВ | Кристалл={d['mcu_temp_c']:.1f}°C (ADC8={d['adc8']}) | RTC={d['rtc_str']}")
        elif kind == "ATUNE_DONE":
            zn = d["zn"]; tl = d["tl"]
            self.lbl_atune.set(f"Ku={d['ku']:.2f} Tu={d['tu']:.2f}с | TL={tl[0]:.2f}/{tl[1]:.3f}/{tl[2]:.2f} | ZN={zn[0]:.2f}/{zn[1]:.3f}/{zn[2]:.2f}")

    def _sync_ui(self):
        s = self.st
        self.lbl_big_temp.set(f"{s.temp_c:6.2f} °C")
        self.lbl_big_sp.set(f"SP: {s.sp_c:.2f} °C  ({'RUN' if s.running else 'STOP'})")
        self.lbl_status_line.set(f"{'RUN' if s.running else 'STOP'} | {s.ctrl} | {s.topology} | {s.out_type} | SRC={s.src} | PROG={s.prog} | FLT={s.fault}")
        self.lbl_pid_terms.set(f"OUT1={s.out1:.1f}% (P1={s.p1})  OUT2={s.out2:.1f}% (P2={s.p2})  |  P={s.p_term:.1f}  I={s.i_term:.1f}  D={s.d_term:.1f}  |  ADC1={s.adc1}")

        self.lamp_cv.itemconfig(self.ov_r, fill="#ef4444" if s.p1 > 0 else "#401010")
        y_col = "#ef4444" if s.fault != "NONE" else ("#f59e0b" if s.blk else ("#facc15" if s.act else "#403810"))
        self.lamp_cv.itemconfig(self.ov_y, fill=y_col)
        self.lamp_cv.itemconfig(self.ov_g, fill="#22c55e" if s.p2 > 0 else "#103818")
        self._draw_plot()

    def _draw_plot(self):
        c = self.plot_cv
        c.delete("all")
        w = max(c.winfo_width(), 320)
        h = max(c.winfo_height(), 180)
        pad_l, pad_r, pad_t, pad_b = 46, 42, 14, 22
        pw = max(20, w - pad_l - pad_r)
        ph = max(20, h - pad_t - pad_b)

        # Автомасштаб по температуре
        if self.history:
            vals = [v for pt in self.history for v in (pt[0], pt[1])]
            tmin = min(vals) - 3.0
            tmax = max(vals) + 3.0
            if tmax - tmin < 10.0:
                mid = 0.5 * (tmin + tmax)
                tmin, tmax = mid - 5.0, mid + 5.0
        else:
            tmin, tmax = 15.0, 55.0

        # Сетка
        for k in range(5):
            y = pad_t + ph * k / 4.0
            c.create_line(pad_l, y, pad_l + pw, y, fill="#1e293b")
            tv = tmax - (tmax - tmin) * k / 4.0
            pv = 100.0 * (4 - k) / 4.0
            c.create_text(pad_l - 4, y, text=f"{tv:.0f}°", anchor="e", fill="#94a3b8", font=("Consolas", 8))
            c.create_text(pad_l + pw + 4, y, text=f"{pv:.0f}%", anchor="w", fill="#64748b", font=("Consolas", 8))

        c.create_rectangle(pad_l, pad_t, pad_l + pw, pad_t + ph, outline="#475569")
        n = len(self.history)
        if n < 2:
            c.create_text(pad_l + pw / 2, pad_t + ph / 2, text="Ожидание потока данных (STREAM 250)...", fill="#64748b", font=("Segoe UI", 10))
            return

        def y_temp(v: float) -> float:
            return pad_t + ph * (1.0 - (v - tmin) / (tmax - tmin))

        def y_pct(v: float) -> float:
            return pad_t + ph * (1.0 - max(0.0, min(100.0, v)) / 100.0)

        pts_t, pts_sp, pts_o1, pts_o2 = [], [], [], []
        for idx, (tv, spv, o1, o2) in enumerate(self.history):
            x = pad_l + pw * idx / max(1, n - 1)
            pts_t.extend((x, y_temp(tv)))
            pts_sp.extend((x, y_temp(spv)))
            pts_o1.extend((x, y_pct(o1)))
            pts_o2.extend((x, y_pct(o2)))

        c.create_line(*pts_o1, fill="#ef4444", width=1.5)
        c.create_line(*pts_o2, fill="#22c55e", width=1.5)
        c.create_line(*pts_sp, fill="#f59e0b", width=2, dash=(5, 3))
        c.create_line(*pts_t,  fill="#38bdf8", width=2.5)

    def _cli_flash(self, upload: bool):
        if self.flash_running:
            return
        cli = self.cli_path_var.get().strip()
        sk = self.sketch_dir_var.get().strip()
        if not os.path.isfile(cli):
            messagebox.showwarning("arduino-cli", "Укажите путь к arduino-cli.")
            return
        if upload and self.ser is not None:
            self._disconnect()
        port = normalize_port(self.port_var.get())
        cmd = [cli, "compile", "--fqbn", self.fqbn_var.get().strip(), sk]
        if upload:
            cmd = [cli, "compile", "-u", "-p", port, "--fqbn", self.fqbn_var.get().strip(), sk]
        self.flash_running = True
        self._append_log(self.flash_log, ">> " + " ".join(cmd))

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
                self.flash_queue.put(("DONE", f"{rc}|{1 if (upload and rc == 0) else 0}"))

        threading.Thread(target=worker, daemon=True).start()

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
                        self.root.after(450, self._connect)
        except queue.Empty:
            pass
        self.root.after(50, self._poll_queues)

    def _on_close(self):
        if self.flash_proc:
            try:
                self.flash_proc.terminate()
            except Exception:
                pass
        self._disconnect()
        self.root.destroy()


def main():
    root = tk.Tk()
    ThermApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
