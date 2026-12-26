"""Reject malformed Intel HEX and any write into 0x7E80..0x7FFF."""
import sys
from pathlib import Path
base=0
count=0
low=65536
high=-1
eof=False
for line in Path(sys.argv[1]).read_text().splitlines():
    line=line.strip()
    if not line:
        continue
    if eof or not line.startswith(":"):
        raise ValueError("Invalid EOF/record")
    b=bytes.fromhex(line[1:])
    if len(b)<5 or len(b)!=b[0]+5 or sum(b)%256:
        raise ValueError("Bad record size/checksum")
    n, addr, typ=b[0],int.from_bytes(b[1:3],"big"),b[3]
    if typ==0:
        if n:
            start=base+addr
            if start+n>0x7e80:
                raise ValueError("Urboot overlap")
            low=min(low,start);high=max(high,start+n-1);count+=n
    elif typ==1 and n==0 and addr==0:
        eof=True
    elif typ in (2,4) and n==2 and addr==0:
        base=int.from_bytes(b[4:6],"big")<<(4 if typ==2 else 16)
    else:
        raise ValueError("Unexpected record type/size")
if not eof or not count or low!=0:
    raise ValueError("Missing data/reset vector/EOF")
print(f"HEX PASS: {count} data bytes, highest 0x{high:04X}; Urboot boundary 0x7E80")
