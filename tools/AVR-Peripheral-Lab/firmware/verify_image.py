"""Verify Intel HEX application data for AVR-11 Urboot profile."""
import hashlib
import json
from pathlib import Path
import sys

BOOT_START=0x7E80

def inspect_hex(path):
    path=Path(path)
    data={}
    base=0
    eof=False
    for line_no,text in enumerate(path.read_text(encoding="ascii").splitlines(),1):
        text=text.strip()
        if not text:continue
        if eof or not text.startswith(":"):raise ValueError("Bad record or after EOF")
        raw=bytes.fromhex(text[1:])
        if len(raw)<5 or len(raw)!=raw[0]+5 or sum(raw)&255:
            raise ValueError(f"Bad length/checksum at {line_no}")
        size,addr,kind=raw[0],int.from_bytes(raw[1:3],"big"),raw[3]
        payload=raw[4:-1]
        if kind==0:
            if addr+size>65536:raise ValueError("Segment overflow")
            for i,b in enumerate(payload):
                a=base+addr+i
                if a>=BOOT_START:raise ValueError(f"Urboot overlap: 0x{a:X}")
                if a in data:raise ValueError(f"Duplicate byte 0x{a:X}")
                data[a]=b
        elif kind==1:
            if size or addr:raise ValueError("Bad EOF")
            eof=True
        elif kind in (2,4):
            if size!=2 or addr:raise ValueError("Bad extended address")
            base=int.from_bytes(payload,"big")<<(4 if kind==2 else 16)
        elif kind in (3,5):
            if size!=4 or addr:raise ValueError("Bad start address")
        else:raise ValueError("Unsupported record type")
    if not eof or not all(a in data for a in range(4)):
        raise ValueError("EOF or reset vector missing")
    if all(data[a]==255 for a in range(4)):raise ValueError("Erased reset vector")
    return dict(status="APP_RANGE_PASS",boot_start="0x7E80",limit_bytes=BOOT_START,
                hex_data_bytes=len(data),highest_written_address=f"0x{max(data):04X}",
                sha256=hashlib.sha256(path.read_bytes()).hexdigest())

if __name__=="__main__":
    try:print(json.dumps(inspect_hex(sys.argv[1]),indent=2))
    except (ValueError,OSError,IndexError) as e:sys.exit("HEX REJECTED: "+str(e))
