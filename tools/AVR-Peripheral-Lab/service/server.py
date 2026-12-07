"""Local-only GUI and shared instrument owner. Run from a terminal."""
from http.server import HTTPServer, BaseHTTPRequestHandler
from pathlib import Path
import argparse
import datetime as dt
import json
import hashlib
import re
import secrets
import time
import uuid
import serial
from serial.tools import list_ports
from core import preset_commands, measure_csv, CHANNEL

ROOT=Path(__file__).resolve().parents[1]
META=json.loads((ROOT/"devices/ATmega328PB.json").read_text(encoding="utf-8"))
HOST="127.0.0.1:8765"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
class Monitor:
    def __init__(self): self.ser=None;self.seq=0;self.log=[]
    def close(self):
        if self.ser:
            self.ser.close();self.ser=None
    def connect(self,port):
        if port not in {p.device for p in list_ports.comports()}:
            raise ValueError("Select an enumerated local COM port")
        self.close(); self.log=[]
        self.ser=serial.Serial(port,38400,timeout=.1,write_timeout=1)
        try:
            time.sleep(2.5) # auto-reset / verified bootloader
            self.ser.reset_input_buffer()
            if self.request("INFO")!="AVRPL/1 ATmega328PB 16000000":
                raise ValueError("Unexpected monitor identity")
            version=self.request("VERSION")
            if version!=META["monitor_version"]:
                raise ValueError("Firmware version mismatch: "+version)
        except Exception:
            self.close();raise
        return {"port":port,"identity":"AVRPL/1 ATmega328PB 16000000","version":version}
    def request(self,command):
        if not self.ser:raise RuntimeError("Monitor disconnected")
        if type(command) is not str or len(command)>80 or not re.fullmatch(r"[A-Z0-9a-fxX ]+",command):
            raise ValueError("Invalid command frame")
        self.seq=(self.seq%65535)+1
        seq=str(self.seq); frame=f"{seq} {command}\n"
        self.log.append({"utc":dt.datetime.now(dt.timezone.utc).isoformat(),"tx":frame.strip()})
        try:
            self.ser.write(frame.encode("ascii"));self.ser.flush()
            end=time.monotonic()+2; buf=bytearray()
            while time.monotonic()<end:
                b=self.ser.read(1)
                if not b:continue
                if b!=b"\n":
                    buf.extend(b)
                    if len(buf)>256:raise RuntimeError("Oversized reply")
                    continue
                reply=buf.decode("ascii").strip();buf.clear()
                parts=reply.split(" ",2)
                if len(parts)<2 or parts[0]!=seq:
                    raise RuntimeError("Unmatched response; state unknown")
                self.log.append({"rx":reply})
                if parts[1]=="OK":return parts[2] if len(parts)==3 else ""
                if parts[1]=="ERR":raise ValueError(reply)
                raise RuntimeError("Invalid response")
            raise TimeoutError("No matching reply; state unknown; no retry")
        except (serial.SerialException,TimeoutError,UnicodeError,RuntimeError):
            self.close();raise
    def apply(self,timer,hz):
        p,commands=preset_commands(timer,hz)
        try:
            for cmd in commands:self.request(cmd)
        except Exception as e:
            # No implicit retry, rollback, or release after unknown result.
            raise RuntimeError("Preset incomplete; inspect or reset board. "+str(e)) from e
        return p

MON=Monitor()

def capture(args):
    """One physical device, no simulation fallback, fixed run directory."""
    try:
        from saleae import automation
    except ImportError as exc:
        raise RuntimeError("Logic 2 capture requires a compatible logic2-automation installation in the Lab Service Python environment. Register control does not require it.") from exc
    timer=args.get("timer")
    if type(timer) is not int or timer not in CHANNEL:raise ValueError("Timer must be 0..4")
    if not MON.ser:raise RuntimeError("Connect monitor first")
    apply=args.get("apply",False)
    if type(apply) is not bool:raise ValueError("apply must be boolean")
    if apply:p,_=preset_commands(timer,args.get("hz",1000))
    else:p={"timer":timer,"channel":CHANNEL[timer],"expected_hz":None}
    stamp=dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    folder=ROOT/"runs"/(stamp+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    logstart=len(MON.log)
    report={"origin":"PHYSICAL_CAPTURE_REQUEST","configuration":p,"sample_rate":2000000,
            "channels":list(range(8)),"status":"NOT_VERIFIED"}
    try:
        # Ensure marker initially low; no effect on timer settings.
        MON.request("MARK 0")
        with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as manager:
            devs=manager.get_devices(include_simulation_devices=False)
            real=[d for d in devs if not d.is_simulation]
            if len(real)!=1:raise RuntimeError("Exactly one physical Logic device required")
            report["device_id"]=real[0].device_id
            cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=2000000)
            timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=4.0))
            with manager.start_capture(device_id=real[0].device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                try:
                    if apply:MON.apply(timer,args.get("hz",1000))
                    MON.request("MARK 1");time.sleep(.7);MON.request("MARK 0")
                    # Snapshot after the marker window, not a simultaneous hardware trace.
                    a=[0x44,0x80,0xB0,0x90,0xA0][timer]
                    wide=timer in (1,3,4)
                    addresses=[a,a+1,a+(8 if wide else 3),a+(10 if wide else 4),0x2a,0x2b,0x24,0x43]
                    report["register_readback"]={f"0x{x:02X}":MON.request(f"R {x}") for x in addresses}
                    report["readback_simultaneous"]=False
                except Exception as e:
                    report["command_error"]=str(e)
                cap.wait()
                report["origin"]="PHYSICAL_CAPTURE"
                cap.save_capture(filepath=str(folder/"capture.sal"))
                cap.export_raw_data_csv(directory=str(folder),digital_channels=list(range(8)))
        report["artifacts"]={}
        for name in ("capture.sal","digital.csv"):
            path=folder/name
            with path.open("rb") as stream:
                report["artifacts"][name]={"bytes":path.stat().st_size,"sha256":hashlib.file_digest(stream,"sha256").hexdigest()}
        if "command_error" not in report:
            result=measure_csv(folder/"digital.csv",p["channel"])
            report.update(result)
            if result["status"]=="MEASURED" and p["expected_hz"]:
                report["relative_frequency_error"]=result["frequency_hz"]/p["expected_hz"]-1
                report["frequency_within_1_percent"]=abs(report["relative_frequency_error"])<=.01
                report["duty_within_2_percentage_points"]=result["duty_percent"] is not None and abs(result["duty_percent"]-50)<=2
                report["ctc_criterion"]="PASS" if (report["frequency_within_1_percent"] and report["duty_within_2_percentage_points"]) else "FAIL"
    except Exception as e:
        report["error"]=str(e)
    finally:
        report["commands"]=MON.log[logstart:]
        (folder/"report.json").write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding="utf-8")
    return {"folder":str(folder),"report":report}

def dispatch(data):
    op=data.get("op")
    if op=="ports":return [{"port":p.device,"description":p.description} for p in list_ports.comports()]
    if op=="connect":return MON.connect(data.get("port"))
    if op=="disconnect":MON.close();return {"closed":True,"note":"Timers may still run"}
    if op=="command":return {"reply":MON.request(data.get("command"))}
    if op=="snapshot":
        registers=data.get("addresses")
        allowed={r["address"] for r in META["registers"]}
        if not isinstance(registers,list) or len(registers)>len(allowed) or any(type(a) is not int or a not in allowed for a in registers):
            raise ValueError("Invalid register list")
        return {"values":{str(a):int(MON.request(f"R {a}"),0) for a in registers},"simultaneous":False}
    if op=="preset":return MON.apply(data.get("timer"),data.get("hz",1000))
    if op=="capture":return capture(data)
    if op=="status":return {"connected":MON.ser is not None,"port":MON.ser.port if MON.ser else None}
    raise ValueError("Unknown operation")

class Handler(BaseHTTPRequestHandler):
    def send(self,status,data,mime):
        self.send_response(status)
        self.send_header("Content-Type",mime);self.send_header("Content-Length",str(len(data)))
        self.send_header("Cache-Control","no-store")
        self.send_header("X-Content-Type-Options","nosniff")
        self.send_header("X-Frame-Options","DENY")
        self.end_headers();self.wfile.write(data)
    def js(self,obj,status=200):self.send(status,json.dumps(obj,ensure_ascii=False).encode(), "application/json; charset=utf-8")
    def host_ok(self):return self.headers.get("Host")==HOST
    def do_GET(self):
        if not self.host_ok():self.js({"error":"Host rejected"},403);return
        if self.path=="/":
            html=(ROOT/"web/index.html").read_text(encoding="utf-8").replace("__SESSION_TOKEN__",TOKEN)
            self.send(200,html.encode(),"text/html; charset=utf-8")
        elif self.path=="/device.json":self.js(META)
        else:self.js({"error":"Not found"},404)
    def do_POST(self):
        if (not self.host_ok() or self.path!="/api" or
            self.headers.get("Origin")!=ORIGIN or
            self.headers.get("X-Lab-Token")!=TOKEN or
            self.headers.get("Content-Type")!="application/json"):
            self.js({"error":"Local session required"},403);return
        try:
            n=int(self.headers.get("Content-Length","0"))
            if not 0<n<=16384:raise ValueError("Request size")
            data=json.loads(self.rfile.read(n))
            if not isinstance(data,dict):raise ValueError("JSON object required")
            self.js({"ok":True,"result":dispatch(data)})
        except Exception as e:self.js({"ok":False,"error":str(e)},400)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--port",help="Enumerated COM port")
    parser.add_argument("--open",action="store_true")
    args=parser.parse_args()
    server=HTTPServer(("127.0.0.1",8765),Handler)
    try:
        if args.port:print("MONITOR:",MON.connect(args.port),flush=True)
        print("AVR Peripheral Lab: "+ORIGIN,flush=True)
        if args.open:
            import webbrowser
            webbrowser.open(ORIGIN)
        server.serve_forever()
    except KeyboardInterrupt:pass
    finally:MON.close();server.server_close()
