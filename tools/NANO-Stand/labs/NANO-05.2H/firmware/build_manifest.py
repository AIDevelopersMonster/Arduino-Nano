from pathlib import Path
import hashlib,json,sys
ROOT=Path(__file__).resolve().parents[1]
F=ROOT/"firmware"
NAMES=("monitor.c","monitor.elf","monitor.hex","monitor.lst","monitor.nm","monitor.map","gcc-version.txt")
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def make():
    artifacts={n:digest(F/n) for n in NAMES}
    b={"schema":"NANO-05.2H/build/1","version":"0.3.0-PWM-MODES","target":"atmega328pb","f_cpu":16000000,
       "artifacts":artifacts,"source_files":{},"source_revision":(ROOT/"SOURCE_REVISION.txt").read_text(encoding="ascii").strip() if (ROOT/"SOURCE_REVISION.txt").exists() else "LOCAL_SOURCE_PACKAGE"}
    for path in (ROOT/"SOURCE_FILES.txt").read_text(encoding="utf-8").splitlines():
        p=ROOT/path
        b["source_files"][path]=digest(p)
    (F/"build-info.json").write_text(json.dumps(b,indent=2),encoding="utf-8")
    print("HEX_SHA256="+artifacts["monitor.hex"])
def verify():
    b=json.loads((F/"build-info.json").read_text())
    for name,h in b["artifacts"].items():
        if digest(F/name)!=h:raise RuntimeError("Artifact changed: "+name)
    for name,h in b["source_files"].items():
        if digest(ROOT/name)!=h:raise RuntimeError("Source changed: "+name)
    print("BUILD ARTIFACTS VERIFIED",b["artifacts"]["monitor.hex"])
if __name__=="__main__":
    (verify if len(sys.argv)>1 and sys.argv[1]=="--verify" else make)()
