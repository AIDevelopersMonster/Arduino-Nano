"""NANO-P00 interactive serial client. Python 3 + Tkinter + pyserial."""
import time
import tkinter as tk
from tkinter import ttk, messagebox
import serial
from serial.tools import list_ports

class BlinkGUI:
    def __init__(self, root):
        self.root = root
        self.port = None
        self.buffer = bytearray()
        self.ready = False
        self.deadline = 0
        self.pending = False
        self.portname = tk.StringVar(value="COM4")
        self.on = tk.StringVar(value="500")
        self.off = tk.StringVar(value="500")
        self.status = tk.StringVar(value="Disconnected")
        self.actual = tk.StringVar(value="No device state")
        self.led_text = tk.StringVar(value="UNKNOWN")
        self.note = tk.StringVar(value="Connect to the Nano to begin.")
        root.title("KONTAKTS | NANO-P00 Blink Control")
        root.minsize(580, 420)
        root.geometry("660x470")
        root.columnconfigure(0, weight=1)
        s = ttk.Style(root)
        s.configure("Title.TLabel", font=("Segoe UI", 19, "bold"))
        s.configure("Sub.TLabel", font=("Segoe UI", 10))
        s.configure("Action.TButton", padding=8)
        f = ttk.Frame(root, padding=20)
        f.grid(sticky="nsew")
        f.columnconfigure(0, weight=1)
        ttk.Label(f, text="Blink Control", style="Title.TLabel").grid(sticky="w")
        ttk.Label(f, text="ATmega328PB  /  UART0  /  115200 baud", style="Sub.TLabel").grid(sticky="w", pady=(1, 16))
        conn = ttk.LabelFrame(f, text="Connection", padding=10)
        conn.grid(sticky="ew")
        conn.columnconfigure(0, weight=1)
        self.combo = ttk.Combobox(conn, textvariable=self.portname, width=15)
        self.combo.grid(row=0, column=0, sticky="ew")
        ttk.Button(conn, text="Refresh", command=self.refresh).grid(row=0, column=1, padx=5)
        self.connect_button = ttk.Button(conn, text="Connect", command=self.toggle)
        self.connect_button.grid(row=0, column=2)
        ttk.Label(conn, textvariable=self.status).grid(row=1, column=0, columnspan=3, sticky="w", pady=(8,0))
        settings = ttk.LabelFrame(f, text="Timing (100–60000 ms)", padding=10)
        settings.grid(sticky="ew", pady=(12,0))
        for i, (name, var) in enumerate((("ON time (ms)", self.on), ("OFF time (ms)", self.off))):
            settings.columnconfigure(i, weight=1)
            ttk.Label(settings, text=name).grid(row=0, column=i, sticky="w")
            ttk.Entry(settings, textvariable=var, width=12).grid(row=1,column=i,sticky="ew",padx=(0,8))
        self.apply = ttk.Button(settings, text="Apply", command=self.apply_timing, style="Action.TButton")
        self.apply.grid(row=1,column=2)
        action = ttk.Frame(f)
        action.grid(sticky="ew", pady=12)
        for i in (0,1): action.columnconfigure(i, weight=1)
        self.start = ttk.Button(action, text="Start blink", command=lambda:self.send("RUN"), style="Action.TButton")
        self.stop = ttk.Button(action, text="Stop blink", command=lambda:self.send("STOP"), style="Action.TButton")
        self.start.grid(row=0,column=0,sticky="ew",padx=(0,5))
        self.stop.grid(row=0,column=1,sticky="ew",padx=(5,0))
        result = ttk.LabelFrame(f, text="Actual device state", padding=10)
        result.grid(sticky="ew")
        self.canvas = tk.Canvas(result, width=42, height=42, highlightthickness=0, background="#f0f0f0")
        self.canvas.grid(row=0,column=0,rowspan=2,padx=(0,10))
        self.dot = self.canvas.create_oval(5,5,37,37,fill="#9ca3af",outline="#374151")
        ttk.Label(result, textvariable=self.led_text, font=("Segoe UI", 12,"bold")).grid(row=0,column=1,sticky="w")
        ttk.Label(result, textvariable=self.actual).grid(row=1,column=1,sticky="w")
        ttk.Label(f,textvariable=self.note,wraplength=550).grid(sticky="w",pady=(10,0))
        self.controls(False)
        self.refresh()
        root.protocol("WM_DELETE_WINDOW", self.close)
        root.after(25,self.poll)

    def controls(self, enabled):
        for widget in (self.apply,self.start,self.stop):
            widget.configure(state="normal" if enabled else "disabled")

    def refresh(self):
        names = [p.device for p in list_ports.comports()]
        self.combo["values"] = names
        if names and self.portname.get() not in names:
            self.portname.set(names[0])

    def toggle(self):
        if self.port:
            self.disconnect()
            return
        try:
            self.port = serial.Serial(self.portname.get().strip(),115200,timeout=0,write_timeout=0.25)
            self.buffer.clear()
            self.ready = False
            self.status.set("Waiting for device handshake...")
            self.connect_button.configure(text="Disconnect")
            self.deadline = time.monotonic()+6
            self.root.after(1800,self.handshake)
        except (serial.SerialException,ValueError,OSError) as exc:
            self.disconnect()
            messagebox.showerror("Connection failed",str(exc))

    def handshake(self):
        if self.port and not self.ready:
            self.send("GET")

    def send(self, command):
        if not self.port: return
        try:
            self.port.write((command+"\n").encode("ascii"))
            self.pending = True
            self.deadline = time.monotonic()+3
            self.note.set("Sent: "+command)
        except (serial.SerialException,OSError) as exc:
            self.disconnect(str(exc))

    def apply_timing(self):
        try:
            a,b = int(self.on.get()),int(self.off.get())
            if not (100<=a<=60000 and 100<=b<=60000): raise ValueError
        except ValueError:
            messagebox.showwarning("Timing","Enter integer values from 100 to 60000 ms.")
            return
        self.send(f"SET {a} {b}")

    def show_led(self, on):
        self.led_text.set("LED ON" if on else "LED OFF")
        self.canvas.itemconfigure(self.dot,fill="#22c55e" if on else "#475569")

    def handle(self, line):
        bits=line.split()
        if len(bits)==5 and bits[0]=="STATE" and bits[1] in ("RUN","STOP") and bits[4] in ("ON","OFF"):
            try:
                a,b=int(bits[2]),int(bits[3])
                if not (100<=a<=60000 and 100<=b<=60000): return
            except ValueError: return
            self.ready=True
            self.pending=False
            self.controls(True)
            self.status.set("Connected / device state received")
            self.on.set(str(a)); self.off.set(str(b))
            self.actual.set(f"{bits[1]} | ON {a} ms | OFF {b} ms | T = {a+b} ms")
            self.show_led(bits[4]=="ON")
            self.note.set("Device confirmed state.")
        elif self.ready and bits in (["LED","ON"],["LED","OFF"]):
            self.show_led(bits[1]=="ON")
        elif line.startswith("ERR "):
            self.pending=False
            self.note.set(line)

    def poll(self):
        if self.port:
            try:
                available = self.port.in_waiting
                if available:
                    self.buffer.extend(self.port.read(min(available,4096)))
                    while b"\n" in self.buffer:
                        msg,_,rest=self.buffer.partition(b"\n")
                        self.buffer=bytearray(rest)
                        self.handle(msg.decode("ascii",errors="replace").strip())
                    if len(self.buffer)>4096: self.buffer.clear()
                if (not self.ready or self.pending) and time.monotonic()>self.deadline:
                    self.disconnect("Device response timeout")
            except (serial.SerialException,OSError) as exc:
                self.disconnect(str(exc))
        self.root.after(25,self.poll)

    def disconnect(self, reason="Disconnected"):
        if self.port:
            try: self.port.close()
            except (serial.SerialException,OSError): pass
        self.port=None
        self.ready=False
        self.pending=False
        self.controls(False)
        self.status.set(reason)
        self.connect_button.configure(text="Connect")
        self.actual.set("No device state")
        self.led_text.set("UNKNOWN")
        self.canvas.itemconfigure(self.dot,fill="#9ca3af")
        self.note.set("Disconnect does not stop the running firmware.")

    def close(self):
        self.disconnect()
        self.root.destroy()

if __name__=="__main__":
    root=tk.Tk()
    BlinkGUI(root)
    root.mainloop()
