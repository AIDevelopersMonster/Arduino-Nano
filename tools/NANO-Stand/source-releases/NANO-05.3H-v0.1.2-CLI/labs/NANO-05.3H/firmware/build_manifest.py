"""Strict integrity manifest for the CLI distribution (not a malware scan)."""
from pathlib import Path
import hashlib,json,sys
ROOT=Path(__file__).resolve().parents[1]
F=ROOT/"firmware"
NAMES=("monitor.c","monitor.elf","monitor.hex","monitor.lst","monitor.nm","monitor.map","gcc-version.txt")
SOURCES=frozenset(("README.md","SOURCE_FILES.txt","firmware/monitor.c",
    "firmware/build_manifest.py","firmware/verify_image.py","service/server.py",
    "service/requirements.txt","tests/test_core.py","QA-STATUS.md","UI-STATUS.md",
    "tests/test_manifest.py"))
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def source_names():
    names=(ROOT/"SOURCE_FILES.txt").read_text(encoding="utf-8").splitlines()
    if len(names)!=len(SOURCES) or set(names)!=SOURCES:
        raise RuntimeError("Unexpected CLI source scope")
    return names
def make():
    artifacts={n:digest(F/n) for n in NAMES}
    b={"schema":"NANO-05.3H/build/1","version":"0.4.0-PWM-TOP","target":"atmega328pb","f_cpu":16000000,
       "artifacts":artifacts,"source_files":{},"source_revision":(ROOT/"SOURCE_REVISION.txt").read_text(encoding="ascii").strip() if (ROOT/"SOURCE_REVISION.txt").exists() else "LOCAL_SOURCE_PACKAGE"}
    for path in source_names():
        b["source_files"][path]=digest(ROOT/path)
    (F/"build-info.json").write_text(json.dumps(b,indent=2),encoding="utf-8")
    print("HEX_SHA256="+artifacts["monitor.hex"])
def verify():
    b=json.loads((F/"build-info.json").read_text(encoding="utf-8"))
    if (b["schema"],b["version"],b["target"],b["f_cpu"])!=("NANO-05.3H/build/1","0.4.0-PWM-TOP","atmega328pb",16000000):
        raise RuntimeError("Wrong manifest identity")
    if set(b["artifacts"])!=set(NAMES) or set(b["source_files"])!=set(source_names()):
        raise RuntimeError("Incomplete manifest")
    for name,h in b["artifacts"].items():
        if digest(F/name)!=h:raise RuntimeError("Artifact changed: "+name)
    for name,h in b["source_files"].items():
        if digest(ROOT/name)!=h:raise RuntimeError("Source changed: "+name)
    print("BUILD ARTIFACTS VERIFIED",b["artifacts"]["monitor.hex"])
if __name__=="__main__":
    (verify if len(sys.argv)>1 and sys.argv[1]=="--verify" else make)()
