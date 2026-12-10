"""AVRIRQ/1 local instrument owner. Physical capture only."""
import argparse, datetime as dt, hashlib, json, re, secrets, time, uuid, webbrowser
from pathlib import Path
from http.server import HTTPServer, BaseHTTPRequestHandler
import serial
from serial.tools import list_ports

ROOT=Path(__file__).resolve().parents[1]
HOST="127.0.0.1:8766"
ORIGIN="http://"+HOST
TOKEN=secrets.token_urlsafe(32)
FIELDS="I EICRA EIMSK EIFR PIND count0 count1 remaining0 remaining1 capped DDRD DDRB".split()
class Monitor:
    def __init__(self): self.ser=None; self.seq=0; self.log=[]
    def close(self):
        if self.ser:
            self.ser.close();self.ser=None
    def connect(self,port):
        if port not in {p.device for p in list_ports.comports()}: raise ValueError("COM not enumerated")
        self.close();self.log=[]
        self.ser=serial.Serial(port,38400,timeout=.1,write_timeout=1)
        try:
            time.sleep(2.5);self.ser.reset_input_buffer()
            if self.request("INFO")!="AVRIRQ/1 ATmega328PB 16000000" or self.request("VERSION")!="0.1.0":
                raise ValueError("Wrong firmware")
            self.request("STOP")
        except Exception:
            self.close();raise
        return self.snapshot()
    def request(self,cmd):
        if not self.ser: raise RuntimeError("Monitor disconnected")
        if not isinstance(cmd,str) or len(cmd)>80 or not re.fullmatch(r"[A-Z0-9a-fxX ]+",cmd): raise ValueError("Invalid command")
        self.seq=self.seq%65535+1; seq=str(self.seq)
        self.log.append({"utc":dt.datetime.now(dt.timezone.utc).isoformat(),"tx":seq+" "+cmd})
        try:
            self.ser.write((seq+" "+cmd+"\n").encode("ascii"));self.ser.flush()
            end=time.monotonic()+3; buf=bytearray()
            while time.monotonic()<end:
                b=self.ser.read(1)
                if not b:continue
                if b!=b"\n":
                    buf.extend(b)
                    if len(buf)>256:raise RuntimeError("Reply too long")
                    continue
                reply=buf.decode("ascii").strip();self.log.append({"rx":reply})
                parts=reply.split(" ",2)
                if len(parts)<2 or parts[0]!=seq:raise RuntimeError("Sequence mismatch")
                if parts[1]=="ERR":raise ValueError(reply)
                if parts[1]!="OK":raise RuntimeError("Invalid reply")
                return parts[2] if len(parts)>2 else ""
            raise TimeoutError("No matching reply")
        except (serial.SerialException,TimeoutError,UnicodeError,RuntimeError) as e:
            self.close();raise RuntimeError("State unknown; no automatic retry. Reset board. "+str(e)) from e
    def snapshot(self):
        v=list(map(int,self.request("SNAP").split()))
        if len(v)!=len(FIELDS):raise RuntimeError("Invalid snapshot")
        return dict(zip(FIELDS,v))
MON=Monitor()

def commands(n,mode,budget,cycles,half):
    vals=(n,mode,budget,cycles,half)
    if any(type(x) is not int for x in vals) or not (0<=n<=1 and 0<=mode<=3 and 1<=budget<=1000 and 1<=cycles<=100 and 50<=half<=2000):
        raise ValueError("Invalid experiment parameters")
    return ["STOP",f"LEVEL {n} 1",f"CFG {n} {mode} {budget}",f"MASK {n} 1","GLOBAL 1"]

def capture(data):
    from saleae import automation
    n,mode,budget,cycles,half=(data.get(k) for k in ("channel","mode","budget","cycles","half"))
    setup=commands(n,mode,budget,cycles,half)
    if not MON.ser:raise RuntimeError("Connect monitor first")
    folder=ROOT/"runs"/(dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")+"-"+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    report={"origin":"PHYSICAL_CAPTURE_REQUEST","status":"NOT_VERIFIED","channel":n,"mode":mode,"budget":budget,"cycles":cycles,"half_us_requested":half,"sample_rate":2000000}
    start=len(MON.log)
    try:
        for cmd in setup:MON.request(cmd)
        with automation.Manager.connect(address="127.0.0.1",port=10430,connect_timeout_seconds=5) as manager:
            devs=[d for d in manager.get_devices(include_simulation_devices=False) if not d.is_simulation]
            if len(devs)!=1:raise RuntimeError("Exactly one physical Logic device required")
            cfg=automation.LogicDeviceConfiguration(enabled_digital_channels=list(range(8)),digital_sample_rate=2000000)
            timed=automation.CaptureConfiguration(capture_mode=automation.TimedCaptureMode(duration_seconds=4.0))
            with manager.start_capture(device_id=devs[0].device_id,device_configuration=cfg,capture_configuration=timed) as cap:
                try:
                    time.sleep(.2);MON.request("MARK 1")
                    MON.request(f"BURST {n} {cycles} {half}")
                    MON.request("MARK 0");report["snapshot"]=MON.snapshot()
                    MON.request("STOP")
                except Exception as e:report["command_error"]=str(e)
                cap.wait()
                cap.save_capture(filepath=str(folder/"capture.sal"))
                cap.export_raw_data_csv(directory=str(folder),digital_channels=list(range(8)))
        report["origin"]="PHYSICAL_CAPTURE"
        report["artifacts"]={p.name:{"bytes":p.stat().st_size,"sha256":hashlib.sha256(p.read_bytes()).hexdigest()} for p in folder.iterdir() if p.is_file()}
        if not report["artifacts"]:raise RuntimeError("Missing capture files")
        report["status"]="CAPTURED_NOT_VALIDATED" if "command_error" not in report else "INCOMPLETE"
    except Exception as e:report["error"]=str(e)
    finally:
        if MON.ser:
            try:MON.request("STOP")
            except Exception as e:report["stop_error"]=str(e)
        report["commands"]=MON.log[start:]
        (folder/"report.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    return {"folder":str(folder),"report":report}

def dispatch(d):
    op=d.get("op")
    if op=="connect":return MON.connect(d.get("port"))
    if op=="ports":return [p.device for p in list_ports.comports()]
    if op=="snapshot":return MON.snapshot()
    if op=="command":return {"reply":MON.request(d.get("command"))}
    if op=="capture":return capture(d)
    if op=="status":return {"connected":MON.ser is not None}
    raise ValueError("Unknown operation")

class Handler(BaseHTTPRequestHandler):
    def send(self,status,data,mime):
        self.send_response(status);self.send_header("Content-Type",mime);self.send_header("Content-Length",str(len(data)));self.send_header("Cache-Control","no-store");self.send_header("X-Content-Type-Options","nosniff");self.send_header("X-Frame-Options","DENY");self.end_headers();self.wfile.write(data)
    def js(self,obj,status=200):self.send(status,json.dumps(obj,ensure_ascii=False).encode(),"application/json; charset=utf-8")
    def do_GET(self):
        if self.headers.get("Host")!=HOST or self.path!="/":self.js({"error":"Rejected"},403);return
        self.send(200,(ROOT/"web/index.html").read_text(encoding="utf-8").replace("__SESSION_TOKEN__",TOKEN).encode(),"text/html; charset=utf-8")
    def do_POST(self):
        if self.headers.get("Host")!=HOST or self.path!="/api" or self.headers.get("Origin")!=ORIGIN or self.headers.get("X-Lab-Token")!=TOKEN or self.headers.get("Content-Type")!="application/json":
            self.js({"error":"Rejected"},403);return
        try:
            n=int(self.headers.get("Content-Length","0"))
            if not 0<n<=16384:raise ValueError("Invalid length")
            d=json.loads(self.rfile.read(n))
            if not isinstance(d,dict):raise ValueError("Expected object")
            self.js({"ok":True,"result":dispatch(d)})
        except Exception as e:self.js({"ok":False,"error":str(e)},400)

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--port");p.add_argument("--open",action="store_true");a=p.parse_args()
    server=HTTPServer(("127.0.0.1",8766),Handler)
    try:
        if a.port:print(MON.connect(a.port),flush=True)
        print(ORIGIN,flush=True)
        if a.open:webbrowser.open(ORIGIN)
        server.serve_forever()
    except KeyboardInterrupt:pass
    finally:
        if MON.ser:
            try:MON.request("STOP")
            except Exception as e:print("STOP unconfirmed:",e)
        MON.close();server.server_close()
