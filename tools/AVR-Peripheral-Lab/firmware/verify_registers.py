"""Compare installed compiler device macros with the JSON map."""
import json
from pathlib import Path
import re
import subprocess
import sys

def verify(gcc):
    root=Path(__file__).resolve().parents[1]
    meta=json.loads((root/"devices/ATmega328PB.json").read_text(encoding="utf-8"))
    macros=subprocess.run([gcc,"-mmcu=atmega328pb","-dM","-E","-x","c","-"],
                          input="#include <avr/io.h>\n",text=True,
                          capture_output=True,check=True).stdout
    regs={}
    bits={}
    for line in macros.splitlines():
        m=re.fullmatch(r"#define\s+(\w+)\s+_SFR_(IO|MEM)(8|16)\(\s*(0[xX][0-9a-fA-F]+|\d+)\s*\)",line)
        if m:
            name,space,width,addr=m.groups()
            regs[name]=(int(addr,0)+(0x20 if space=="IO" else 0),int(width))
        m=re.fullmatch(r"#define\s+(\w+)\s+([0-7])",line)
        if m:bits[m[1]]=int(m[2])
    count=0
    for r in meta["registers"]:
        if regs.get(r["name"])!=(r["address"],r["width"]):
            raise ValueError(f"Register mismatch {r['name']}: {regs.get(r['name'])}")
        for i,b in enumerate(r["fields"]):
            if b=="—":continue
            if bits.get(b)!=7-i:raise ValueError(f"Bit mismatch {r['name']}.{b}: {bits.get(b)}")
            count+=1
    print(json.dumps({"registers":len(meta["registers"]),"named_bits":count,
                      "status":"LOCAL_HEADER_PASS"}))

if __name__=="__main__":verify(sys.argv[1])
