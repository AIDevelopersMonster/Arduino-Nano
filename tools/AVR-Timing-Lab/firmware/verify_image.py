"""Validate Intel HEX records and verified Urboot application boundary."""
from pathlib import Path
import sys

def verify(path):
    base=0; used=set(); eof=False
    for line in Path(path).read_text(encoding="ascii").splitlines():
        if eof or not line.startswith(":"):
            raise ValueError("Unexpected record")
        r=bytes.fromhex(line[1:])
        if len(r)<5 or len(r)!=r[0]+5 or sum(r)%256:
            raise ValueError("Invalid Intel HEX record")
        n,a,t=r[0],int.from_bytes(r[1:3],"big"),r[3]
        d=r[4:-1]
        if t==0:
            for i in range(n):
                x=base+a+i
                if x>=0x7e80 or x in used:
                    raise ValueError(f"Forbidden/duplicate address {x:#x}")
                used.add(x)
        elif t==1 and n==0 and a==0:
            eof=True
        elif t in (2,4) and n==2 and a==0:
            base=int.from_bytes(d,"big")<<(4 if t==2 else 16)
        else:
            raise ValueError("Unsupported record")
    if not eof or not set(range(4)).issubset(used):
        raise ValueError("Missing EOF or complete reset vector")
    print(f"PASS: {len(used)} bytes, max={max(used):#06x}; Urboot boundary 0x7e80")
    return len(used),max(used)

if __name__=="__main__":
    verify(sys.argv[1])
