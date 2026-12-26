#!/usr/bin/env python3
"""
KONTAKTS | NANO-P01 TRAFFIC/2 — Python/Tkinter GUI
Две вкладки:
  1. «Работа»   — управление TRAFFIC/2 (Timer1/Timer2/INT0), мнемосхема, график UART-событий.
  2. «Прошивка» — автопоиск arduino-cli, Arduino IDE и avrdude, сборка/загрузка/проверка.

Зависимости: Python 3.8+, tkinter (встроен), pyserial (для вкладки «Работа»).
Вкладка «Прошивка» и автопоиск инструментов работают даже без установленного pyserial.
"""

from __future__ import annotations

import glob
import os
import queue
import re
import shutil
import subprocess
import sys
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


# ===================== Чистая логика протокола (тестируется без железа) =====================

STATE_RE = re.compile(
    r"^STATE\s+(TICK|DIRECT)\s+(AUTO|MANUAL|NIGHT|FAULT)\s+(\S+)\s+([01]{3})\s+"
    r"CNT=(\d+)/(\d+)\s+OCR1A=(\d+)\s+BASE=(\d+)\s+R=(\d+):(\d+):(\d+):(\d+)\s+"
    r"BLINK=(\d+)x(\d+)\s+(IRQ|POLL)\s+RAW=(\d+)\s+IGN=(\d+)\s+ACC=(\d+)\s+"
    r"DROP=(\d+)\s+T=(\d+)$"
)
EV_RE = re.compile(
    r"^EV\s+(\S+)\s+([01]{3})\s+STEP=(\d+)/(\d+)\s+OCR1A=(\d+)\s+T=(\d+)$"
)
TICK_RE = re.compile(
    r"^TICK\s+(\S+)\s+(\d+)/(\d+)\s+OCR1A=(\d+)\s+T=(\d+)$"
)
BTN_ACC_RE = re.compile(r"^BTN\s+ACC\s+(\d+)\s+(\d+)$")
BTN_REL_RE = re.compile(r"^BTN\s+REL\s+(\d+)$")
BOUNCE_RE = re.compile(r"^BOUNCE\s+RAW=(\d+)\s+IGN=(\d+)\s+DT=(\d+)MS\s+T=(\d+)$")


@dataclass
class DeviceState:
    engine: str = "TICK"
    mode: str = "AUTO"
    phase: str = "UNKNOWN"
    bits: str = "000"
    cnt_cur: int = 0
    cnt_tgt: int = 0
    ocr1a: int = 0
    base_ms: int = 1000
    ratio: Tuple[int, int, int, int] = (4, 2, 2, 1)
    blink_pairs: int = 3
    blink_ms: int = 400
    input_mode: str = "IRQ"
    raw: int = 0
    ign: int = 0
    acc: int = 0
    drop: int = 0
    t_ms: int = 0


def normalize_port(value: str) -> str:
    """'4' -> 'COM4', 'com4' -> 'COM4', остальные значения (например '/dev/ttyUSB0') не трогаем."""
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
    """Разбор одной ASCII-строки протокола TRAFFIC/2."""
    s = (line or "").strip()
    if not s:
        return ("EMPTY", {})
    if s == "TRAFFIC/2":
        return ("BANNER", {"proto": s})
    m = STATE_RE.match(s)
    if m:
        return ("STATE", {
            "engine": m.group(1),
            "mode": m.group(2),
            "phase": m.group(3),
            "bits": m.group(4),
            "cnt_cur": int(m.group(5)),
            "cnt_tgt": int(m.group(6)),
            "ocr1a": int(m.group(7)),
            "base_ms": int(m.group(8)),
            "ratio": (int(m.group(9)), int(m.group(10)), int(m.group(11)), int(m.group(12))),
            "blink_pairs": int(m.group(13)),
            "blink_ms": int(m.group(14)),
            "input_mode": m.group(15),
            "raw": int(m.group(16)),
            "ign": int(m.group(17)),
            "acc": int(m.group(18)),
            "drop": int(m.group(19)),
            "t_ms": int(m.group(20)),
        })
    m = EV_RE.match(s)
    if m:
        return ("EV", {
            "phase": m.group(1),
            "bits": m.group(2),
            "step": int(m.group(3)),
            "target": int(m.group(4)),
            "ocr1a": int(m.group(5)),
            "t_ms": int(m.group(6)),
        })
    m = TICK_RE.match(s)
    if m:
        return ("TICK", {
            "phase": m.group(1),
            "cur": int(m.group(2)),
            "tgt": int(m.group(3)),
            "ocr1a": int(m.group(4)),
            "t_ms": int(m.group(5)),
        })
    if s.startswith("REGS "):
        return ("REGS", {"raw": s})
    m = BTN_ACC_RE.match(s)
    if m:
        return ("BTN_ACC", {"acc": int(m.group(1)), "t_ms": int(m.group(2))})
    m = BTN_REL_RE.match(s)
    if m:
        return ("BTN_REL", {"t_ms": int(m.group(1))})
    m = BOUNCE_RE.match(s)
    if m:
        return ("BOUNCE", {
            "raw": int(m.group(1)),
            "ign": int(m.group(2)),
            "dt_ms": int(m.group(3)),
            "t_ms": int(m.group(4)),
        })
    if s.startswith("STALL BEGIN "):
        return ("STALL_BEGIN", {"raw": s})
    if s == "STALL END":
        return ("STALL_END", {})
    if s.startswith("ERR "):
        return ("ERR", {"code": s[4:].strip()})
    return ("OTHER", {"raw": s})


def calc_timing_preview(engine: str, base_ms: int, ratio: Tuple[int, int, int, int]) -> Tuple[bool, str]:
    """Расчёт длительностей фаз и OCR1A (для предпросмотра, не измерение!)."""
    if not (10 <= base_ms <= 1000):
        return (False, "BASE должен быть в диапазоне 10..1000 мс")
    for r in ratio:
        if not (1 <= r <= 255):
            return (False, "RATIO должен быть 1..255 для каждой фазы")
    names = ("G", "Y", "R", "RY")
    parts = []
    if engine == "TICK":
        ticks = (62500 * base_ms + 500) // 1000
        ocr = ticks - 1
        total = sum(r * base_ms for r in ratio)
        for nm, r in zip(names, ratio):
            parts.append(f"{nm}={r * base_ms} мс ({r} тик)")
        return (True, f"TICK /256 · OCR1A={ocr} · " + ", ".join(parts) + f" · сумма={total} мс")
    # DIRECT (/1024, 64 us)
    total = 0
    for nm, r in zip(names, ratio):
        ms = r * base_ms
        if ms > 4194:
            return (False, f"DIRECT переполнение: {nm}={ms} мс > 4194 мс (16 бит OCR1A)")
        ticks = (15625 * ms + 500) // 1000
        total += ms
        parts.append(f"{nm}={ms} мс (OCR1A={ticks - 1})")
    return (True, "DIRECT /1024 · " + ", ".join(parts) + f" · сумма={total} мс")


# ===================== Поиск инструментов и декодирование вывода =====================

def decode_console_bytes(data: bytes) -> str:
    """Умное декодирование: сначала UTF-8 (arduino-cli), затем CP1251/CP866 (Win32 ошибки avrdude)."""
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
        if any(ch in pat for ch in "*?"):
            matches = sorted(glob.glob(pat), reverse=True)
        else:
            matches = [pat] if os.path.exists(pat) else []
        for m in matches:
            norm = os.path.normpath(m)
            key = norm.lower()
            if key not in seen and os.path.exists(norm):
                seen.add(key)
                found.append(norm)
    return found


def find_sketch_dir(start_dir: str) -> str:
    """Ищет папку NANO_P01_TrafficUnified рядом со скриптом (до 4 уровней вверх)."""
    cur = os.path.abspath(start_dir)
    for _ in range(5):
        cand1 = os.path.join(cur, "NANO_P01_TrafficUnified", "NANO_P01_TrafficUnified.ino")
        if os.path.isfile(cand1):
            return os.path.dirname(cand1)
        cand_tl = os.path.join(cur, "Traffic-Light", "NANO_P01_TrafficUnified", "NANO_P01_TrafficUnified.ino")
        if os.path.isfile(cand_tl):
            return os.path.dirname(cand_tl)
        cand2 = os.path.join(cur, "NANO_P01_TrafficUnified.ino")
        if os.path.isfile(cand2):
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
    kwargs = {}
    if os.name == "nt":
        kwargs["creationflags"] = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    try:
        proc = subprocess.run(
            [exe] + args,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=timeout,
            **kwargs,
        )
        txt = decode_console_bytes(proc.stdout).strip()
        for ln in txt.splitlines():
            ln = ln.strip()
            if ln:
                return ln[:120]
        return f"exit={proc.returncode}"
    except Exception as exc:
        return f"(не удалось получить версию: {exc})"


def detect_tools() -> Dict[str, dict]:
    """Автопоиск arduino-cli, Arduino IDE и avrdude (PATH + типовые каталоги)."""
    env = os.environ
    pf = env.get("ProgramFiles", r"C:\Program Files")
    pf86 = env.get("ProgramFiles(x86)", r"C:\Program Files (x86)")
    local = env.get("LOCALAPPDATA", "")
    home = os.path.expanduser("~")

    # 1. arduino-cli
    cli_cands: List[str] = []
    w = shutil.which("arduino-cli")
    if w:
        cli_cands.append(w)
    cli_cands += [
        r"C:\Tools\arduino-cli\arduino-cli.exe",
        os.path.join(local, "Programs", "Arduino CLI", "arduino-cli.exe") if local else "",
        os.path.join(pf, "Arduino CLI", "arduino-cli.exe"),
        os.path.join(pf, "Arduino IDE", "resources", "app", "lib", "backend", "resources", "arduino-cli.exe"),
        os.path.join(local, "Programs", "Arduino IDE", "resources", "app", "lib", "backend", "resources", "arduino-cli.exe") if local else "",
        "/usr/local/bin/arduino-cli",
        "/usr/bin/arduino-cli",
        "/opt/homebrew/bin/arduino-cli",
    ]
    cli_found = _first_existing([c for c in cli_cands if c])
    cli_path = cli_found[0] if cli_found else ""
    cli_ver = _probe_version(cli_path, ["version"]) if cli_path else ""

    # 2. Arduino IDE
    ide_cands: List[str] = []
    for nm in ("arduino-ide", "Arduino IDE", "arduino"):
        w = shutil.which(nm)
        if w:
            ide_cands.append(w)
    ide_cands += [
        os.path.join(pf, "Arduino IDE", "Arduino IDE.exe"),
        os.path.join(local, "Programs", "Arduino IDE", "Arduino IDE.exe") if local else "",
        os.path.join(pf86, "Arduino", "arduino.exe"),
        os.path.join(pf, "Arduino", "arduino.exe"),
        "/Applications/Arduino IDE.app",
        "/usr/bin/arduino-ide",
        "/usr/bin/arduino",
    ]
    ide_found = _first_existing([c for c in ide_cands if c])
    ide_path = ide_found[0] if ide_found else ""
    ide_note = ""
    if ide_path:
        bundled_cli = os.path.join(
            os.path.dirname(ide_path), "resources", "app", "lib", "backend", "resources", "arduino-cli.exe"
        )
        ide_note = "встроенный arduino-cli найден" if os.path.isfile(bundled_cli) else "графическая IDE"

    # 3. avrdude
    dude_cands: List[str] = []
    w = shutil.which("avrdude")
    if w:
        dude_cands.append(w)
    dude_cands += [
        r"C:\Tools\avrdude\avrdude.exe",
        r"C:\avrdude\avrdude.exe",
        os.path.join(pf, "avrdude", "avrdude.exe"),
        os.path.join(pf, "AVRDUDESS", "avrdude.exe"),
        os.path.join(pf86, "AVRDUDESS", "avrdude.exe"),
        os.path.join(local, "Arduino15", "packages", "MiniCore", "tools", "avrdude", "*", "bin", "avrdude.exe") if local else "",
        os.path.join(local, "Arduino15", "packages", "MiniCore", "tools", "avrdude", "*", "avrdude.exe") if local else "",
        os.path.join(local, "Arduino15", "packages", "arduino", "tools", "avrdude", "*", "bin", "avrdude.exe") if local else "",
        os.path.join(home, ".arduino15", "packages", "MiniCore", "tools", "avrdude", "*", "bin", "avrdude"),
        os.path.join(home, ".arduino15", "packages", "arduino", "tools", "avrdude", "*", "bin", "avrdude"),
        "/usr/bin/avrdude",
        "/usr/local/bin/avrdude",
        "/opt/homebrew/bin/avrdude",
    ]
    dude_found = _first_existing([c for c in dude_cands if c])
    dude_path = dude_found[0] if dude_found else ""
    dude_conf = find_avrdude_conf(dude_path)
    dude_ver = _probe_version(dude_path, ["--version"]) if dude_path else ""
    if not dude_ver and dude_path:
        dude_ver = _probe_version(dude_path, ["-?"])

    return {
        "arduino_cli": {"found": bool(cli_path), "path": cli_path, "info": cli_ver, "all": cli_found},
        "arduino_ide": {"found": bool(ide_path), "path": ide_path, "info": ide_note, "all": ide_found},
        "avrdude": {"found": bool(dude_path), "path": dude_path, "info": dude_ver, "conf": dude_conf, "all": dude_found},
    }


# ===================== GUI =====================

class TrafficApp:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.root.title("KONTAKTS | NANO-P01 TRAFFIC/2 (Работа + Прошивка)")
        self.root.geometry("1080x760")
        self.root.minsize(920, 660)

        self.ser = None
        self.rx_stop = threading.Event()
        self.rx_queue: "queue.Queue[Tuple[str, str]]" = queue.Queue()
        self.flash_queue: "queue.Queue[Tuple[str, str]]" = queue.Queue()
        self.flash_proc: Optional[subprocess.Popen] = None
        self.flash_running = False

        self.state = DeviceState()
        self.history: List[Tuple[int, str, str]] = []  # (t_ms, bits, phase)
        self.max_history = 120

        script_dir = os.path.dirname(os.path.abspath(__file__))
        self.sketch_dir_var = tk.StringVar(value=find_sketch_dir(script_dir))
        self.hex_path_var = tk.StringVar(value="")

        # Переменные подключения
        self.port_var = tk.StringVar(value="COM4")
        self.baud_var = tk.StringVar(value=str(DEFAULT_BAUD))
        self.conn_status_var = tk.StringVar(value="Отключено" if HAS_SERIAL else "pyserial не установлен")

        # Переменные индикаторов вкладки «Работа»
        self.lbl_mode = tk.StringVar(value="—")
        self.lbl_engine = tk.StringVar(value="—")
        self.lbl_phase = tk.StringVar(value="—")
        self.lbl_cnt = tk.StringVar(value="—")
        self.lbl_ocr = tk.StringVar(value="—")
        self.lbl_t = tk.StringVar(value="—")
        self.lbl_btn_stats = tk.StringVar(value="RAW=0  IGN=0  ACC=0  DROP=0")
        self.lbl_regs = tk.StringVar(value="REGS: (нет данных)")

        # Переменные настроек TRAFFIC/2
        self.engine_var = tk.StringVar(value="TICK")
        self.base_var = tk.StringVar(value="1000")
        self.rg_var = tk.StringVar(value="4")
        self.ry_var = tk.StringVar(value="2")
        self.rr_var = tk.StringVar(value="2")
        self.rry_var = tk.StringVar(value="1")
        self.preview_var = tk.StringVar(value="")

        self.blink_en_var = tk.BooleanVar(value=True)
        self.blink_pairs_var = tk.StringVar(value="3")
        self.blink_ms_var = tk.StringVar(value="400")
        self.stall_ms_var = tk.StringVar(value="3000")
        self.raw_cmd_var = tk.StringVar(value="")
        self.trace_var = tk.BooleanVar(value=False)

        # Переменные вкладки «Прошивка»
        self.cli_path_var = tk.StringVar(value="")
        self.cli_status_var = tk.StringVar(value="Проверка...")
        self.ide_path_var = tk.StringVar(value="")
        self.ide_status_var = tk.StringVar(value="Проверка...")
        self.dude_path_var = tk.StringVar(value="")
        self.dude_conf_var = tk.StringVar(value="")
        self.dude_status_var = tk.StringVar(value="Проверка...")
        self.fqbn_var = tk.StringVar(value=DEFAULT_FQBN)
        self.flash_port_var = tk.StringVar(value="COM4")
        self.reconnect_after_var = tk.BooleanVar(value=True)

        self._build_style()
        self._build_ui()
        self._refresh_ports()
        self._update_preview()
        self.scan_tools()

        for v in (self.engine_var, self.base_var, self.rg_var, self.ry_var, self.rr_var, self.rry_var):
            v.trace_add("write", lambda *_: self._update_preview())

        self.root.protocol("WM_DELETE_WINDOW", self._on_close)
        self.root.after(60, self._poll_queues)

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
        # Шапка KONTAKTS
        hdr = ttk.Frame(self.root, style="Header.TFrame", padding=(14, 10))
        hdr.pack(fill="x")
        ttk.Label(hdr, text="KONTAKTS  |  NANO-P01 TRAFFIC/2", style="HeaderTitle.TLabel").pack(anchor="w")
        ttk.Label(
            hdr,
            text="ZYA0031 IoT Training Kit · ATmega328PB (16 МГц) · Timer1 + Timer2 + INT0 · UART0 115200",
            style="HeaderSub.TLabel",
        ).pack(anchor="w")

        self.nb = ttk.Notebook(self.root)
        self.nb.pack(fill="both", expand=True, padx=8, pady=8)

        self.tab_work = ttk.Frame(self.nb, padding=8)
        self.tab_flash = ttk.Frame(self.nb, padding=8)
        self.nb.add(self.tab_work, text="  Работа (TRAFFIC/2)  ")
        self.nb.add(self.tab_flash, text="  Прошивка и инструменты  ")

        self._build_work_tab()
        self._build_flash_tab()

    # ---------- Вкладка 1: Работа ----------
    def _build_work_tab(self):
        t = self.tab_work
        t.columnconfigure(1, weight=1)
        t.rowconfigure(2, weight=1)

        # Панель подключения
        conn = ttk.LabelFrame(t, text="Подключение UART", padding=6)
        conn.grid(row=0, column=0, columnspan=2, sticky="ew", pady=(0, 6))
        ttk.Label(conn, text="Порт:").pack(side="left")
        self.port_cb = ttk.Combobox(conn, textvariable=self.port_var, width=12)
        self.port_cb.pack(side="left", padx=4)
        ttk.Button(conn, text="Обновить", command=self._refresh_ports).pack(side="left", padx=2)
        ttk.Label(conn, text="Baud:").pack(side="left", padx=(10, 2))
        ttk.Entry(conn, textvariable=self.baud_var, width=8).pack(side="left")
        self.btn_connect = ttk.Button(conn, text="Подключить", command=self._toggle_connect)
        self.btn_connect.pack(side="left", padx=8)
        ttk.Button(conn, text="Сброс DTR", command=self._dtr_reset).pack(side="left", padx=2)
        ttk.Label(conn, textvariable=self.conn_status_var, style="Val.TLabel").pack(side="right", padx=6)

        if not HAS_SERIAL:
            ttk.Label(
                t,
                text="pyserial не установлен: вкладка «Работа» недоступна (выполните: pip install pyserial). Вкладка «Прошивка» работает.",
                foreground="#b42318",
            ).grid(row=0, column=0, columnspan=2, sticky="e", padx=8, pady=(42, 0))

        # Левая колонка: управление
        left = ttk.Frame(t)
        left.grid(row=1, column=0, rowspan=2, sticky="nsew", padx=(0, 8))

        # Мнемосхема светофора
        lamp_box = ttk.LabelFrame(left, text="Состояние устройства (из UART)", padding=6)
        lamp_box.pack(fill="x", pady=(0, 6))
        self.lamp_canvas = tk.Canvas(lamp_box, width=86, height=196, bg="#1f2933", highlightthickness=0)
        self.lamp_canvas.grid(row=0, column=0, rowspan=7, padx=(2, 10), pady=2)
        self.oval_r = self.lamp_canvas.create_oval(16, 12, 70, 66, fill="#401010", outline="#667")
        self.oval_y = self.lamp_canvas.create_oval(16, 72, 70, 126, fill="#403810", outline="#667")
        self.oval_g = self.lamp_canvas.create_oval(16, 132, 70, 186, fill="#103818", outline="#667")

        info = [
            ("Режим:", self.lbl_mode),
            ("Движок:", self.lbl_engine),
            ("Фаза:", self.lbl_phase),
            ("Счёт/Шаг:", self.lbl_cnt),
            ("OCR1A:", self.lbl_ocr),
            ("T (Timer2):", self.lbl_t),
        ]
        for idx, (k, v) in enumerate(info):
            ttk.Label(lamp_box, text=k).grid(row=idx, column=1, sticky="w")
            ttk.Label(lamp_box, textvariable=v, style="Val.TLabel", width=15).grid(row=idx, column=2, sticky="w")
        ttk.Label(lamp_box, textvariable=self.lbl_btn_stats, font=("Consolas", 9)).grid(
            row=6, column=1, columnspan=2, sticky="w", pady=(4, 0)
        )

        # Движок и соотношения
        eng_box = ttk.LabelFrame(left, text="Таймер 1: движок и соотношение (G:Y:R:RY)", padding=6)
        eng_box.pack(fill="x", pady=(0, 6))
        r0 = ttk.Frame(eng_box)
        r0.pack(fill="x", pady=2)
        ttk.Radiobutton(r0, text="TICK (/256 + счётчик)", variable=self.engine_var, value="TICK").pack(side="left")
        ttk.Radiobutton(r0, text="DIRECT (/1024 OCR1A)", variable=self.engine_var, value="DIRECT").pack(side="left", padx=(8, 0))

        r1 = ttk.Frame(eng_box)
        r1.pack(fill="x", pady=2)
        ttk.Label(r1, text="BASE (мс):").pack(side="left")
        ttk.Entry(r1, textvariable=self.base_var, width=6).pack(side="left", padx=(2, 8))
        for nm, var in (("G", self.rg_var), ("Y", self.ry_var), ("R", self.rr_var), ("RY", self.rry_var)):
            ttk.Label(r1, text=nm + ":").pack(side="left")
            ttk.Entry(r1, textvariable=var, width=3).pack(side="left", padx=(1, 4))

        ttk.Label(eng_box, textvariable=self.preview_var, wraplength=330, font=("Consolas", 8), foreground="#334e68").pack(
            anchor="w", pady=(2, 4)
        )
        r2 = ttk.Frame(eng_box)
        r2.pack(fill="x")
        ttk.Button(r2, text="Применить ENGINE/BASE/RATIO", command=self._apply_timing).pack(side="left")
        ttk.Button(r2, text="4:2:2:1", width=7, command=lambda: self._preset_ratio("4", "2", "2", "1")).pack(side="left", padx=2)
        ttk.Button(r2, text="2:1:4:1", width=7, command=lambda: self._preset_ratio("2", "1", "4", "1")).pack(side="left")

        # Мигание зелёного
        bl_box = ttk.LabelFrame(left, text="ГОСТ-мигание зелёного (GREEN_BLINK)", padding=6)
        bl_box.pack(fill="x", pady=(0, 6))
        ttk.Checkbutton(bl_box, text="Вкл", variable=self.blink_en_var).pack(side="left")
        ttk.Label(bl_box, text="Пар:").pack(side="left", padx=(6, 1))
        ttk.Entry(bl_box, textvariable=self.blink_pairs_var, width=3).pack(side="left")
        ttk.Label(bl_box, text="мс:").pack(side="left", padx=(6, 1))
        ttk.Entry(bl_box, textvariable=self.blink_ms_var, width=5).pack(side="left")
        ttk.Button(bl_box, text="Применить", command=self._apply_blink).pack(side="right")

        # Режимы и проверки
        mode_box = ttk.LabelFrame(left, text="Режимы, кнопка и автономность", padding=6)
        mode_box.pack(fill="x", pady=(0, 6))
        m1 = ttk.Frame(mode_box)
        m1.pack(fill="x", pady=2)
        for m in ("AUTO", "MANUAL", "NIGHT", "FAULT"):
            ttk.Button(m1, text=m, width=8, command=lambda x=m: self._send(f"MODE {x}")).pack(side="left", padx=1)

        m2 = ttk.Frame(mode_box)
        m2.pack(fill="x", pady=2)
        ttk.Button(m2, text="NEXT", width=7, command=lambda: self._send("NEXT")).pack(side="left", padx=1)
        ttk.Button(m2, text="BTN", width=6, command=lambda: self._send("BTN")).pack(side="left", padx=1)
        ttk.Button(m2, text="RESETCNT", width=9, command=lambda: self._send("RESETCNT")).pack(side="left", padx=1)
        ttk.Button(m2, text="GET", width=5, command=lambda: self._send("GET")).pack(side="left", padx=1)
        ttk.Button(m2, text="REGS", width=6, command=lambda: self._send("REGS")).pack(side="left", padx=1)

        m3 = ttk.Frame(mode_box)
        m3.pack(fill="x", pady=2)
        ttk.Button(m3, text="IRQ", width=6, command=lambda: self._send("INPUT IRQ")).pack(side="left", padx=1)
        ttk.Button(m3, text="POLL", width=6, command=lambda: self._send("INPUT POLL")).pack(side="left", padx=1)
        ttk.Checkbutton(
            m3, text="TRACE", variable=self.trace_var,
            command=lambda: self._send("TRACE 1" if self.trace_var.get() else "TRACE 0")
        ).pack(side="left", padx=(6, 8))
        ttk.Label(m3, text="STALL:").pack(side="left")
        ttk.Entry(m3, textvariable=self.stall_ms_var, width=5).pack(side="left", padx=2)
        ttk.Button(m3, text="мс", width=4, command=self._send_stall).pack(side="left")

        # Правая колонка: диаграмма UART-событий + логи
        chart_box = ttk.LabelFrame(t, text="Временная диаграмма UART-событий (не измерение Saleae!)", padding=4)
        chart_box.grid(row=1, column=1, sticky="ew", pady=(0, 6))
        self.chart = tk.Canvas(chart_box, height=130, bg="#f8fafc", highlightthickness=1, highlightbackground="#cbd5e1")
        self.chart.pack(fill="x", expand=True)
        self.chart.bind("<Configure>", lambda _e: self._draw_chart())

        log_box = ttk.LabelFrame(t, text="Журнал UART0 (TRAFFIC/2)", padding=4)
        log_box.grid(row=2, column=1, sticky="nsew")
        log_box.rowconfigure(1, weight=1)
        log_box.columnconfigure(0, weight=1)
        ttk.Label(log_box, textvariable=self.lbl_regs, font=("Consolas", 8), foreground="#334e68").grid(
            row=0, column=0, columnspan=2, sticky="w", pady=(0, 3)
        )
        self.work_log = tk.Text(log_box, font=("Consolas", 9), wrap="none", bg="#0f172a", fg="#e2e8f0", height=12)
        wsb = ttk.Scrollbar(log_box, orient="vertical", command=self.work_log.yview)
        self.work_log.configure(yscrollcommand=wsb.set)
        self.work_log.grid(row=1, column=0, sticky="nsew")
        wsb.grid(row=1, column=1, sticky="ns")

        raw_row = ttk.Frame(log_box)
        raw_row.grid(row=2, column=0, columnspan=2, sticky="ew", pady=(4, 0))
        ttk.Label(raw_row, text="Команда:").pack(side="left")
        raw_entry = ttk.Entry(raw_row, textvariable=self.raw_cmd_var)
        raw_entry.pack(side="left", fill="x", expand=True, padx=4)
        raw_entry.bind("<Return>", lambda _e: self._send_raw())
        ttk.Button(raw_row, text="Отправить", command=self._send_raw).pack(side="left", padx=2)
        ttk.Button(raw_row, text="Сохранить лог", command=lambda: self._save_text(self.work_log, "p01_uart.log")).pack(side="left", padx=2)
        ttk.Button(raw_row, text="Очистить", command=lambda: self._clear_log(self.work_log)).pack(side="left")

    # ---------- Вкладка 2: Прошивка и инструменты ----------
    def _build_flash_tab(self):
        t = self.tab_flash
        t.columnconfigure(0, weight=1)
        t.rowconfigure(3, weight=1)

        # Детектор инструментов
        det = ttk.LabelFrame(t, text="Обнаруженные инструменты (arduino-cli / Arduino IDE / avrdude)", padding=8)
        det.grid(row=0, column=0, sticky="ew", pady=(0, 6))
        det.columnconfigure(2, weight=1)

        self.cli_lbl = ttk.Label(det, textvariable=self.cli_status_var, width=16)
        self.ide_lbl = ttk.Label(det, textvariable=self.ide_status_var, width=16)
        self.dude_lbl = ttk.Label(det, textvariable=self.dude_status_var, width=16)

        rows = [
            ("arduino-cli:", self.cli_lbl, self.cli_path_var, "cli"),
            ("Arduino IDE:", self.ide_lbl, self.ide_path_var, "ide"),
            ("avrdude:", self.dude_lbl, self.dude_path_var, "dude"),
        ]
        for idx, (title, st_lbl, pvar, kind) in enumerate(rows):
            ttk.Label(det, text=title, font=("Segoe UI", 9, "bold")).grid(row=idx, column=0, sticky="w", pady=2)
            st_lbl.grid(row=idx, column=1, sticky="w", padx=6)
            ttk.Entry(det, textvariable=pvar).grid(row=idx, column=2, sticky="ew", padx=4)
            ttk.Button(det, text="Обзор...", command=lambda k=kind: self._browse_tool(k)).grid(row=idx, column=3, padx=2)

        ttk.Label(det, text="avrdude.conf:").grid(row=3, column=0, sticky="w", pady=(2, 0))
        ttk.Entry(det, textvariable=self.dude_conf_var).grid(row=3, column=2, sticky="ew", padx=4, pady=(2, 0))
        ttk.Button(det, text="Пересканировать", command=self.scan_tools).grid(row=3, column=3, padx=2, pady=(2, 0))

        # Параметры скетча / HEX / порта
        cfg = ttk.LabelFrame(t, text="Проект, профиль и порт", padding=8)
        cfg.grid(row=1, column=0, sticky="ew", pady=(0, 6))
        cfg.columnconfigure(1, weight=1)

        ttk.Label(cfg, text="Папка скетча:").grid(row=0, column=0, sticky="w", pady=2)
        ttk.Entry(cfg, textvariable=self.sketch_dir_var).grid(row=0, column=1, sticky="ew", padx=4)
        ttk.Button(cfg, text="Обзор...", command=self._browse_sketch).grid(row=0, column=2)

        ttk.Label(cfg, text="Файл .hex (для avrdude):").grid(row=1, column=0, sticky="w", pady=2)
        ttk.Entry(cfg, textvariable=self.hex_path_var).grid(row=1, column=1, sticky="ew", padx=4)
        ttk.Button(cfg, text="Обзор...", command=self._browse_hex).grid(row=1, column=2)

        ttk.Label(cfg, text="FQBN (MiniCore):").grid(row=2, column=0, sticky="w", pady=2)
        ttk.Entry(cfg, textvariable=self.fqbn_var).grid(row=2, column=1, columnspan=2, sticky="ew", padx=4)

        pr = ttk.Frame(cfg)
        pr.grid(row=3, column=0, columnspan=3, sticky="w", pady=(4, 0))
        ttk.Label(pr, text="COM-порт:").pack(side="left")
        self.flash_port_cb = ttk.Combobox(pr, textvariable=self.flash_port_var, width=12)
        self.flash_port_cb.pack(side="left", padx=4)
        ttk.Button(pr, text="Обновить порты", command=self._refresh_ports).pack(side="left", padx=2)
        ttk.Checkbutton(
            pr, text="Автоподключать вкладку «Работа» после успешной загрузки",
            variable=self.reconnect_after_var,
        ).pack(side="left", padx=(14, 0))

        # Кнопки действий
        act = ttk.LabelFrame(t, text="Действия (COM-порт вкладки «Работа» освобождается автоматически)", padding=8)
        act.grid(row=2, column=0, sticky="ew", pady=(0, 6))

        a1 = ttk.Frame(act)
        a1.pack(fill="x", pady=2)
        ttk.Label(a1, text="arduino-cli:", width=12).pack(side="left")
        ttk.Button(a1, text="Проверить MiniCore", command=self._cli_check_core).pack(side="left", padx=2)
        ttk.Button(a1, text="Собрать (Compile)", command=lambda: self._cli_run(upload=False, compile_only=True)).pack(side="left", padx=2)
        ttk.Button(a1, text="Собрать и прошить", command=lambda: self._cli_run(upload=True, compile_only=False)).pack(side="left", padx=2)
        ttk.Button(a1, text="Только прошить", command=lambda: self._cli_run(upload=True, compile_only=False, skip_compile=True)).pack(side="left", padx=2)

        a2 = ttk.Frame(act)
        a2.pack(fill="x", pady=2)
        ttk.Label(a2, text="Arduino IDE:", width=12).pack(side="left")
        ttk.Button(a2, text="Открыть скетч в Arduino IDE", command=self._launch_ide).pack(side="left", padx=2)

        a3 = ttk.Frame(act)
        a3.pack(fill="x", pady=2)
        ttk.Label(a3, text="avrdude:", width=12).pack(side="left")
        ttk.Button(a3, text="Тест UART (Urclock -n)", command=lambda: self._dude_check("urclock")).pack(side="left", padx=2)
        ttk.Button(a3, text="Тест USBasp (-n)", command=lambda: self._dude_check("usbasp")).pack(side="left", padx=2)
        ttk.Button(a3, text="Прошить .hex (Urclock)", command=self._dude_flash_hex).pack(side="left", padx=2)
        ttk.Button(a3, text="Стоп", command=self._stop_flash).pack(side="right", padx=2)

        # Лог прошивки
        fl_box = ttk.LabelFrame(t, text="Консоль инструментов", padding=4)
        fl_box.grid(row=3, column=0, sticky="nsew")
        fl_box.rowconfigure(0, weight=1)
        fl_box.columnconfigure(0, weight=1)
        self.flash_log = tk.Text(fl_box, font=("Consolas", 9), wrap="word", bg="#0f172a", fg="#e2e8f0")
        fsb = ttk.Scrollbar(fl_box, orient="vertical", command=self.flash_log.yview)
        self.flash_log.configure(yscrollcommand=fsb.set)
        self.flash_log.grid(row=0, column=0, sticky="nsew")
        fsb.grid(row=0, column=1, sticky="ns")
        fb = ttk.Frame(fl_box)
        fb.grid(row=1, column=0, columnspan=2, sticky="e", pady=(4, 0))
        ttk.Button(fb, text="Сохранить лог", command=lambda: self._save_text(self.flash_log, "p01_flash.log")).pack(side="left", padx=2)
        ttk.Button(fb, text="Очистить", command=lambda: self._clear_log(self.flash_log)).pack(side="left")

    # ---------- Общие утилиты ----------
    def _append_log(self, widget: tk.Text, text: str):
        widget.insert("end", text + "\n")
        if int(widget.index("end-1c").split(".")[0]) > 2000:
            widget.delete("1.0", "200.0")
        widget.see("end")

    def _clear_log(self, widget: tk.Text):
        widget.delete("1.0", "end")

    def _save_text(self, widget: tk.Text, default_name: str):
        path = filedialog.asksaveasfilename(
            defaultextension=".log",
            initialfile=default_name,
            filetypes=[("Log files", "*.log *.txt"), ("All files", "*.*")],
        )
        if not path:
            return
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(widget.get("1.0", "end-1c") + "\n")

    def _refresh_ports(self):
        ports: List[str] = []
        if HAS_SERIAL and list_ports is not None:
            ports = sorted({p.device for p in list_ports.comports()})
        self.port_cb["values"] = ports
        self.flash_port_cb["values"] = ports
        if ports:
            if not self.port_var.get() or (self.port_var.get() not in ports and self.port_var.get() == "COM4"):
                self.port_var.set(ports[0])
            if not self.flash_port_var.get() or (self.flash_port_var.get() not in ports and self.flash_port_var.get() == "COM4"):
                self.flash_port_var.set(ports[0])

    # ---------- Логика вкладки «Работа» ----------
    def _update_preview(self):
        try:
            b = int(self.base_var.get().strip())
            r = (int(self.rg_var.get()), int(self.ry_var.get()), int(self.rr_var.get()), int(self.rry_var.get()))
            ok, msg = calc_timing_preview(self.engine_var.get(), b, r)
            self.preview_var.set(("OK: " if ok else "ОШИБКА: ") + msg)
        except Exception:
            self.preview_var.set("Введите целые числа для BASE и RATIO.")

    def _preset_ratio(self, g: str, y: str, r: str, ry: str):
        self.rg_var.set(g)
        self.ry_var.set(y)
        self.rr_var.set(r)
        self.rry_var.set(ry)

    def _toggle_connect(self):
        if self.ser is not None:
            self._disconnect()
        else:
            self._connect()

    def _connect(self):
        if not HAS_SERIAL:
            messagebox.showerror("pyserial", "Не установлен pyserial.\nВыполните: python -m pip install pyserial")
            return
        port = normalize_port(self.port_var.get())
        if not port:
            messagebox.showwarning("Порт", "Укажите COM-порт (например COM4).")
            return
        try:
            baud = int(self.baud_var.get().strip())
        except ValueError:
            messagebox.showwarning("Baud", "Некорректная скорость UART.")
            return
        self.port_var.set(port)
        self.flash_port_var.set(port)
        try:
            self.ser = serial.Serial(port=port, baudrate=baud, timeout=0.15, write_timeout=1.0)
        except Exception as exc:
            self.ser = None
            messagebox.showerror("Ошибка подключения", f"Не удалось открыть {port}:\n{exc}")
            return
        self.rx_stop.clear()
        self.btn_connect.configure(text="Отключить")
        self.conn_status_var.set(f"Подключено: {port} ({baud})")
        self._append_log(self.work_log, f"# Подключено к {port} @ {baud} 8N1")
        threading.Thread(target=self._rx_loop, daemon=True).start()
        self.root.after(1800, lambda: self._send("GET") if self.ser else None)

    def _disconnect(self):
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
                line = line_b.decode("ascii", errors="replace").strip("\r")
                if line:
                    self.rx_queue.put(("LINE", line))

    def _send(self, cmd: str):
        if not self.ser:
            messagebox.showinfo("UART", "Сначала подключитесь к COM-порту.")
            return
        try:
            self.ser.write((cmd.strip() + "\n").encode("ascii"))
            self._append_log(self.work_log, f"> {cmd.strip()}")
        except Exception as exc:
            self._append_log(self.work_log, f"# Ошибка записи: {exc}")

    def _send_raw(self):
        cmd = self.raw_cmd_var.get().strip()
        if cmd:
            self._send(cmd)
            self.raw_cmd_var.set("")

    def _apply_timing(self):
        eng = self.engine_var.get()
        try:
            b = int(self.base_var.get().strip())
            r = (int(self.rg_var.get()), int(self.ry_var.get()), int(self.rr_var.get()), int(self.rry_var.get()))
        except ValueError:
            messagebox.showwarning("Параметры", "BASE и RATIO должны быть целыми числами.")
            return
        ok, msg = calc_timing_preview(eng, b, r)
        if not ok:
            messagebox.showwarning("Ограничение", msg)
            return
        self._send(f"ENGINE {eng}")
        self._send(f"BASE {b}")
        self._send(f"RATIO {r[0]} {r[1]} {r[2]} {r[3]}")

    def _apply_blink(self):
        en = 1 if self.blink_en_var.get() else 0
        try:
            pairs = int(self.blink_pairs_var.get().strip())
            ms = int(self.blink_ms_var.get().strip())
        except ValueError:
            messagebox.showwarning("BLINK", "Некорректные значения пар / мс.")
            return
        self._send(f"BLINK {en} {pairs} {ms}")

    def _send_stall(self):
        try:
            ms = int(self.stall_ms_var.get().strip())
        except ValueError:
            messagebox.showwarning("STALL", "Введите целое число мс (0..3000).")
            return
        self._send(f"STALL {ms}")

    def _handle_uart_line(self, line: str):
        self._append_log(self.work_log, f"< {line}")
        kind, data = parse_line(line)
        if kind == "STATE":
            self.state = DeviceState(**data)
            self._sync_ui_from_state()
            self._push_history(data["t_ms"], data["bits"], data["phase"])
        elif kind == "EV":
            self.state.phase = data["phase"]
            self.state.bits = data["bits"]
            self.state.cnt_cur = data["step"]
            self.state.cnt_tgt = data["target"]
            self.state.ocr1a = data["ocr1a"]
            self.state.t_ms = data["t_ms"]
            self._sync_ui_from_state()
            self._push_history(data["t_ms"], data["bits"], data["phase"])
        elif kind == "TICK":
            self.state.phase = data["phase"]
            self.state.cnt_cur = data["cur"]
            self.state.cnt_tgt = data["tgt"]
            self.state.ocr1a = data["ocr1a"]
            self.state.t_ms = data["t_ms"]
            self._sync_ui_from_state()
        elif kind == "BTN_ACC":
            self.state.acc = data["acc"]
            self.state.t_ms = data["t_ms"]
            self._sync_ui_from_state()
        elif kind == "BOUNCE":
            self.state.raw = data["raw"]
            self.state.ign = data["ign"]
            self._sync_ui_from_state()
        elif kind == "REGS":
            self.lbl_regs.set(data["raw"])

    def _sync_ui_from_state(self):
        st = self.state
        self.lbl_mode.set(f"{st.mode} ({st.input_mode})")
        self.lbl_engine.set(f"{st.engine} (BASE {st.base_ms} мс)")
        self.lbl_phase.set(st.phase)
        self.lbl_cnt.set(f"{st.cnt_cur}/{st.cnt_tgt}")
        self.lbl_ocr.set(f"{st.ocr1a} (0x{st.ocr1a:04X})")
        self.lbl_t.set(f"{st.t_ms} мс")
        self.lbl_btn_stats.set(f"RAW={st.raw}  IGN={st.ign}  ACC={st.acc}  DROP={st.drop}")

        r_on = st.bits[0] == "1"
        y_on = st.bits[1] == "1"
        g_on = st.bits[2] == "1"
        self.lamp_canvas.itemconfig(self.oval_r, fill="#ef4444" if r_on else "#401010")
        self.lamp_canvas.itemconfig(self.oval_y, fill="#facc15" if y_on else "#403810")
        self.lamp_canvas.itemconfig(self.oval_g, fill="#22c55e" if g_on else "#103818")

    def _push_history(self, t_ms: int, bits: str, phase: str):
        if self.history and self.history[-1][0] > t_ms:
            self.history.clear()
        self.history.append((t_ms, bits, phase))
        if len(self.history) > self.max_history:
            self.history = self.history[-self.max_history:]
        self._draw_chart()

    def _draw_chart(self):
        c = self.chart
        c.delete("all")
        w = max(c.winfo_width(), 200)
        h = max(c.winfo_height(), 100)
        lanes = [("R (D8)", 0, "#dc2626"), ("Y (D7)", 1, "#ca8a04"), ("G (D4)", 2, "#16a34a")]
        left_pad = 58
        right_pad = 10
        plot_w = max(w - left_pad - right_pad, 10)
        lane_h = (h - 24) / 3.0

        for label, idx, color in lanes:
            y_base = 8 + idx * lane_h + lane_h - 6
            c.create_text(8, y_base - lane_h / 2 + 4, text=label, anchor="w", font=("Consolas", 8, "bold"), fill=color)
            c.create_line(left_pad, y_base, w - right_pad, y_base, fill="#cbd5e1", dash=(2, 2))

        if len(self.history) < 2:
            c.create_text(left_pad + plot_w / 2, h / 2, text="Ожидание UART-событий EV / STATE...", fill="#64748b", font=("Segoe UI", 9))
            return

        t0 = self.history[0][0]
        t1 = max(self.history[-1][0], t0 + 1)
        span = float(t1 - t0)

        for _, idx, color in lanes:
            y_low = 8 + idx * lane_h + lane_h - 6
            y_high = 8 + idx * lane_h + 6
            pts: List[float] = []
            for i in range(len(self.history)):
                ti, bits, _ = self.history[i]
                x = left_pad + ((ti - t0) / span) * plot_w
                y = y_high if bits[idx] == "1" else y_low
                if i == 0:
                    pts.extend([x, y])
                else:
                    prev_y = y_high if self.history[i - 1][1][idx] == "1" else y_low
                    pts.extend([x, prev_y, x, y])
            if len(pts) >= 4:
                c.create_line(*pts, fill=color, width=2)

        c.create_text(left_pad, h - 8, text=f"{t0} мс", anchor="w", font=("Consolas", 8), fill="#475569")
        c.create_text(w - right_pad, h - 8, text=f"{t1} мс (UART)", anchor="e", font=("Consolas", 8), fill="#475569")

    # ---------- Логика вкладки «Прошивка» ----------
    def scan_tools(self):
        self._append_log(self.flash_log, "# Поиск arduino-cli, Arduino IDE и avrdude...")
        res = detect_tools()

        cli = res["arduino_cli"]
        if cli["found"]:
            self.cli_path_var.set(cli["path"])
            self.cli_status_var.set("НАЙДЕН")
            self.cli_lbl.configure(style="Ok.TLabel")
            self._append_log(self.flash_log, f"[OK] arduino-cli: {cli['path']} | {cli['info']}")
        else:
            self.cli_status_var.set("НЕ НАЙДЕН")
            self.cli_lbl.configure(style="Miss.TLabel")
            self._append_log(self.flash_log, "[--] arduino-cli не обнаружен")

        ide = res["arduino_ide"]
        if ide["found"]:
            self.ide_path_var.set(ide["path"])
            self.ide_status_var.set("НАЙДЕНА")
            self.ide_lbl.configure(style="Ok.TLabel")
            self._append_log(self.flash_log, f"[OK] Arduino IDE: {ide['path']} | {ide['info']}")
        else:
            self.ide_status_var.set("НЕ НАЙДЕНА")
            self.ide_lbl.configure(style="Miss.TLabel")
            self._append_log(self.flash_log, "[--] Arduino IDE не обнаружена")

        dude = res["avrdude"]
        if dude["found"]:
            self.dude_path_var.set(dude["path"])
            self.dude_conf_var.set(dude["conf"])
            self.dude_status_var.set("НАЙДЕН")
            self.dude_lbl.configure(style="Ok.TLabel")
            self._append_log(self.flash_log, f"[OK] avrdude: {dude['path']} | {dude['info']}")
            if dude["conf"]:
                self._append_log(self.flash_log, f"     avrdude.conf: {dude['conf']}")
        else:
            self.dude_status_var.set("НЕ НАЙДЕН")
            self.dude_lbl.configure(style="Miss.TLabel")
            self._append_log(self.flash_log, "[--] avrdude не обнаружен")

    def _browse_tool(self, kind: str):
        path = filedialog.askopenfilename(title="Выберите исполняемый файл")
        if not path:
            return
        if kind == "cli":
            self.cli_path_var.set(path)
            self.cli_status_var.set("ВЫБРАН")
            self.cli_lbl.configure(style="Ok.TLabel")
        elif kind == "ide":
            self.ide_path_var.set(path)
            self.ide_status_var.set("ВЫБРАНА")
            self.ide_lbl.configure(style="Ok.TLabel")
        elif kind == "dude":
            self.dude_path_var.set(path)
            self.dude_conf_var.set(find_avrdude_conf(path))
            self.dude_status_var.set("ВЫБРАН")
            self.dude_lbl.configure(style="Ok.TLabel")

    def _browse_sketch(self):
        d = filedialog.askdirectory(title="Выберите папку скетча (с файлом .ino)")
        if d:
            self.sketch_dir_var.set(d)

    def _browse_hex(self):
        p = filedialog.askopenfilename(filetypes=[("Intel HEX", "*.hex"), ("All files", "*.*")])
        if p:
            self.hex_path_var.set(p)

    def _run_subprocess(self, cmd: List[str], release_port: bool = False, reconnect_port: bool = False):
        if self.flash_running:
            messagebox.showinfo("Занят", "Дождитесь завершения текущего процесса или нажмите «Стоп».")
            return
        if release_port and self.ser is not None:
            self._append_log(self.flash_log, "# Освобождение COM-порта вкладки «Работа»...")
            self._disconnect()

        self.flash_running = True
        self._append_log(self.flash_log, "\n>> " + " ".join(f'"{x}"' if " " in x else x for x in cmd))

        def worker():
            rc = -1
            try:
                kwargs = {}
                if os.name == "nt":
                    kwargs["creationflags"] = getattr(subprocess, "CREATE_NO_WINDOW", 0)
                self.flash_proc = subprocess.Popen(
                    cmd,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                    **kwargs,
                )
                assert self.flash_proc.stdout is not None
                for raw in iter(self.flash_proc.stdout.readline, b""):
                    txt = decode_console_bytes(raw).rstrip("\r\n")
                    self.flash_queue.put(("LINE", txt))
                rc = self.flash_proc.wait()
            except Exception as exc:
                self.flash_queue.put(("LINE", f"[ERROR] {exc}"))
            finally:
                self.flash_proc = None
                self.flash_queue.put(("DONE", f"{rc}|{1 if (reconnect_port and rc == 0) else 0}"))

        threading.Thread(target=worker, daemon=True).start()

    def _stop_flash(self):
        if self.flash_proc is not None:
            try:
                self.flash_proc.terminate()
                self._append_log(self.flash_log, "# Отправлен сигнал остановки процессу.")
            except Exception as exc:
                self._append_log(self.flash_log, f"# Не удалось остановить: {exc}")

    def _cli_check_core(self):
        cli = self.cli_path_var.get().strip()
        if not cli or not os.path.isfile(cli):
            messagebox.showwarning("arduino-cli", "Инструмент arduino-cli не найден. Укажите путь вручную.")
            return
        self._run_subprocess([cli, "core", "list"])

    def _cli_run(self, upload: bool, compile_only: bool, skip_compile: bool = False):
        cli = self.cli_path_var.get().strip()
        if not cli or not os.path.isfile(cli):
            messagebox.showwarning("arduino-cli", "Инструмент arduino-cli не найден.")
            return
        sketch = self.sketch_dir_var.get().strip()
        if not sketch or not os.path.isdir(sketch):
            messagebox.showwarning("Скетч", "Укажите папку скетча (с файлом .ino).")
            return
        fqbn = self.fqbn_var.get().strip()
        port = normalize_port(self.flash_port_var.get())
        self.flash_port_var.set(port)

        if compile_only:
            self._run_subprocess([cli, "compile", "--fqbn", fqbn, sketch])
        elif skip_compile:
            if not port:
                messagebox.showwarning("Порт", "Укажите COM-порт для загрузки.")
                return
            self._run_subprocess(
                [cli, "upload", "-p", port, "--fqbn", fqbn, sketch, "--verbose"],
                release_port=True,
                reconnect_port=self.reconnect_after_var.get(),
            )
        else:
            if not port:
                messagebox.showwarning("Порт", "Укажите COM-порт для загрузки.")
                return
            self._run_subprocess(
                [cli, "compile", "-u", "-p", port, "--fqbn", fqbn, sketch],
                release_port=True,
                reconnect_port=self.reconnect_after_var.get(),
            )

    def _launch_ide(self):
        ide = self.ide_path_var.get().strip()
        if not ide or not os.path.exists(ide):
            messagebox.showwarning("Arduino IDE", "Arduino IDE не найдена. Укажите путь вручную.")
            return
        sketch = self.sketch_dir_var.get().strip()
        target = ""
        if sketch and os.path.isdir(sketch):
            ino = os.path.join(sketch, os.path.basename(sketch) + ".ino")
            target = ino if os.path.isfile(ino) else sketch
        cmd = [ide] + ([target] if target else [])
        try:
            subprocess.Popen(cmd)
            self._append_log(self.flash_log, f"# Запущена Arduino IDE: {' '.join(cmd)}")
        except Exception as exc:
            messagebox.showerror("Arduino IDE", f"Не удалось запустить IDE:\n{exc}")

    def _dude_base_cmd(self) -> Optional[List[str]]:
        dude = self.dude_path_var.get().strip()
        if not dude or not os.path.isfile(dude):
            messagebox.showwarning("avrdude", "avrdude не найден. Укажите путь вручную.")
            return None
        cmd = [dude]
        conf = self.dude_conf_var.get().strip()
        if conf and os.path.isfile(conf):
            cmd += ["-C", conf]
        return cmd

    def _dude_check(self, mode: str):
        base = self._dude_base_cmd()
        if not base:
            return
        if mode == "urclock":
            port = normalize_port(self.flash_port_var.get())
            if not port:
                messagebox.showwarning("Порт", "Укажите COM-порт для проверки Urclock.")
                return
            self.flash_port_var.set(port)
            self._run_subprocess(
                base + ["-c", "urclock", "-p", "m328pb", "-P", port, "-b", "115200", "-n", "-v"],
                release_port=True,
            )
        else:
            self._run_subprocess(
                base + ["-c", "usbasp-clone", "-p", "m328pb", "-P", "usb", "-n", "-v"],
                release_port=False,
            )

    def _dude_flash_hex(self):
        base = self._dude_base_cmd()
        if not base:
            return
        hx = self.hex_path_var.get().strip()
        if not hx or not os.path.isfile(hx):
            messagebox.showwarning("HEX", "Выберите существующий .hex файл.")
            return
        port = normalize_port(self.flash_port_var.get())
        if not port:
            messagebox.showwarning("Порт", "Укажите COM-порт.")
            return
        self.flash_port_var.set(port)
        if not messagebox.askyesno(
            "Подтверждение записи Flash",
            f"Записать {os.path.basename(hx)} в ATmega328PB через {port} (urclock, 115200)?\nТекущее приложение будет перезаписано.",
        ):
            return
        self._run_subprocess(
            base + [
                "-c", "urclock", "-p", "m328pb", "-P", port, "-b", "115200",
                "-D", "-xnometadata", "-U", f"flash:w:{hx}:i",
            ],
            release_port=True,
            reconnect_port=self.reconnect_after_var.get(),
        )

    # ---------- Цикл опроса очередей ----------
    def _poll_queues(self):
        try:
            while True:
                kind, payload = self.rx_queue.get_nowait()
                if kind == "LINE":
                    self._handle_uart_line(payload)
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
                    self._append_log(self.flash_log, f"# Завершено (exit code = {rc_s})")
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
    TrafficApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
