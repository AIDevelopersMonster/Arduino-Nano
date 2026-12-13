"""NANO-04.7H: conservative build gate; manual machine-code review before flash."""
import hashlib,json,re
from pathlib import Path
F=Path(__file__).resolve().parent
def need(ok,msg):
    if not ok: raise RuntimeError(msg)
def verify_hex(path):
    base=0;used=set();eof=False
    for line in path.read_text(encoding="ascii").splitlines():
        need(not eof and line.startswith(":"),"Unexpected HEX record")
        r=bytes.fromhex(line[1:])
        need(len(r)>=5 and len(r)==r[0]+5 and sum(r)%256==0,"HEX checksum")
        n,a,t=r[0],int.from_bytes(r[1:3],"big"),r[3]
        d=r[4:-1]
        if t==0:
            for i in range(n):
                x=base+a+i
                need(x<0x7e80 and x not in used,"Forbidden/duplicate address "+hex(x))
                used.add(x)
        elif t==1 and n==0 and a==0:eof=True
        elif t in (2,4) and n==2 and a==0:base=int.from_bytes(d,"big")<<(4 if t==2 else 16)
        else:raise RuntimeError("Unsupported HEX record")
    need(eof and set(range(4)).issubset(used),"Missing EOF/reset")
    return {"bytes":len(used),"max_address":max(used),"limit":0x7e80}
def parse_disasm(text):
    blocks={};name=None
    for line in text.splitlines():
        m=re.match(r"^\s*([0-9a-fA-F]+)\s+<([^>]+)>:\s*$",line)
        if m:name=m[2];blocks.setdefault(name,[]);continue
        m=re.match(r"^\s*([0-9a-fA-F]+):\s+((?:[0-9a-fA-F]{2}\s+)+)([a-z][a-z0-9.]*)\s*(.*)$",line)
        if m and name is not None:blocks[name].append((int(m[1],16),m[3],m[4]))
    return blocks
def verify():
    artifacts="monitor.elf monitor.hex monitor.map monitor.nm monitor.lst monitor.disasm gcc-version.txt".split()
    for n in artifacts:need((F/n).is_file() and (F/n).stat().st_size>0,"Missing "+n)
    nm=(F/"monitor.nm").read_text(encoding="utf-8-sig")
    strong=sorted(int(n) for n in re.findall(r"(?m)^[0-9a-fA-F]+\s+T\s+__vector_(\d+)\s*$",nm))
    need(strong==[7,11,14],"Strong vectors must be 7,11,14")
    blocks=parse_disasm((F/"monitor.disasm").read_text(encoding="utf-8-sig"))
    v=blocks.get("__vectors",[])
    info={}
    for n in strong:
        name="__vector_"+str(n);ops=blocks.get(name,[])
        need(any(a==n*4 and op=="jmp" and ("<"+name+">") in arg for a,op,arg in v),"Vector jump "+name)
        mn=[op for a,op,arg in ops]
        need(mn and mn[-1]=="reti" and "cli" in mn,"ISR lacks CLI/RETI "+name)
        need(mn.count("push")==mn.count("pop") and mn.count("push")>=1,"Static PUSH/POP mismatch "+name)
        need(not any(op in ("call","rcall","icall","eicall") for op in mn),"Unexpected call in ISR "+name)
        if n in (7,11):need("sei" in mn,"Missing nesting instruction "+name)
        if n==14:need("sei" not in mn,"Unexpected C nesting")
        need(any(op=="in" and re.search(r"\b0x3f\b",arg,re.I) for a,op,arg in ops),"SREG save "+name)
        need(any(op=="out" and re.search(r"\b0x3f\b",arg,re.I) for a,op,arg in ops),"SREG restore "+name)
        info[name]={"instructions":len(ops),"push":mn.count("push"),"pop":mn.count("pop"),"sei":mn.count("sei"),"cli":mn.count("cli")}
    h=blocks.get("h7_probe",[])
    need([op for a,op,arg in h]==["sei","sbi","sbi","cli","ret"],"H7 sequence")
    for pos,bit in [(1,0),(2,1)]:
        need(re.match(r"\s*0x1e\s*,\s*"+str(bit)+r"\b",h[pos][2],re.I),"H7 GPIOR0 bit")
    report={"status":"BUILD_GATE_PASS_REVIEW_REQUIRED","source_revision":(F.parent/"SOURCE_REVISION.txt").read_text(encoding="ascii").strip(),
            "image":verify_hex(F/"monitor.hex"),"vectors":info,"h7":[list(x) for x in h],
            "artifacts":{n:hashlib.sha256((F/n).read_bytes()).hexdigest() for n in artifacts}}
    (F/"build-info.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    print(json.dumps(report,indent=2))
if __name__=="__main__":verify()
