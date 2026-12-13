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
    # avr-objdump -d -z with GCC 15.1 emits .Loc.* labels inside ISR bodies.
    # Parse by byte address, never split a function at a debug/local label.
    ops={}
    for line in text.splitlines():
        m=re.match(r"^[ \t]*([0-9a-fA-F]+):[ \t]+((?:[0-9a-fA-F]{2}[ \t]+){2,4})([a-z][a-z0-9.]*)(?:[ \t]+(.*))?$",line)
        if m:
            a=int(m[1],16)
            ops[a]=(bytes.fromhex(m[2]),m[3],(m[4] or "").strip())
    return ops
def block(ops,start,stop,limit=1024):
    result=[];pos=start
    for _ in range(limit):
        need(pos in ops,"Disassembly gap at "+hex(pos))
        raw,op,arg=ops[pos];result.append((pos,op,arg))
        pos+=len(raw)
        if op==stop:return result
    raise RuntimeError("Missing "+stop)
def verify():
    artifacts="monitor.elf monitor.hex monitor.map monitor.nm monitor.lst monitor.disasm gcc-version.txt".split()
    for n in artifacts:need((F/n).is_file() and (F/n).stat().st_size>0,"Missing "+n)
    nm=(F/"monitor.nm").read_text(encoding="utf-8-sig")
    strong=sorted(int(n) for n in re.findall(r"(?m)^[0-9a-fA-F]+\s+T\s+__vector_(\d+)\s*$",nm))
    need(strong==[7,11,14],"Strong vectors must be 7,11,14")
    symbols={m[2]:int(m[0],16) for m in re.findall(r"(?m)^([0-9a-fA-F]+)\s+([A-Za-z])\s+(\S+)\s*$",nm)}
    instructions=parse_disasm((F/"monitor.disasm").read_text(encoding="utf-8-sig"))
    info={}
    for n in strong:
        name="__vector_"+str(n)
        need(name in symbols and n*4 in instructions,"Missing vector "+name)
        raw,op,arg=instructions[n*4]
        need(op=="jmp" and len(raw)==4 and int.from_bytes(raw[:2],"little")==0x940c and 2*int.from_bytes(raw[2:],"little")==symbols[name],"Vector jump "+name)
        ops=block(instructions,symbols[name],"reti")
        mn=[op for a,op,arg in ops]
        need(mn and mn[-1]=="reti" and "cli" in mn,"ISR lacks CLI/RETI "+name)
        pushes=[arg.split(";")[0].strip() for a,op,arg in ops if op=="push"]
        pops=[arg.split(";")[0].strip() for a,op,arg in ops if op=="pop"]
        need(pushes and pushes==pops[::-1],"Static PUSH/POP mismatch "+name)
        need(not any(op in ("call","rcall","icall","eicall") for op in mn),"Unexpected call in ISR "+name)
        if n in (7,11):need("sei" in mn,"Missing nesting instruction "+name)
        if n==14:need("sei" not in mn,"Unexpected C nesting")
        need(any(op=="in" and re.search(r"\b0x3f\b",arg,re.I) for a,op,arg in ops),"SREG save "+name)
        need(any(op=="out" and re.search(r"\b0x3f\b",arg,re.I) for a,op,arg in ops),"SREG restore "+name)
        info[name]={"instructions":len(ops),"push":mn.count("push"),"pop":mn.count("pop"),"sei":mn.count("sei"),"cli":mn.count("cli")}
    need("h7_probe" in symbols,"Missing h7_probe")
    h=block(instructions,symbols["h7_probe"],"ret")
    need([op for a,op,arg in h]==["sei","sbi","sbi","cli","ret"],"H7 sequence")
    for pos,bit in [(1,0),(2,1)]:
        need(re.match(r"\s*0x1e\s*,\s*"+str(bit)+r"\b",h[pos][2],re.I),"H7 GPIOR0 bit")
    report={"status":"BUILD_GATE_PASS_REVIEW_REQUIRED","source_revision":(F.parent/"SOURCE_REVISION.txt").read_text(encoding="ascii").strip(),
            "image":verify_hex(F/"monitor.hex"),"vectors":info,"h7":[list(x) for x in h],
            "artifacts":{n:hashlib.sha256((F/n).read_bytes()).hexdigest() for n in artifacts}}
    (F/"build-info.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
    print(json.dumps(report,indent=2))
def self_test():
    sample="""000002d8 <__vector_12>:
 2d8: 8f 93        push r24
000002da <.Loc.167>:
 2da: 8f b7        in r24, 0x3f ; 63
 2dc: 8f 93        push r24
000002de <.L_internal>:
 2de: 8f 91        pop r24
 2e0: 8f bf        out 0x3f, r24 ; 63
 2e2: 8f 91        pop r24
 2e4: 18 95        reti
"""
    ops=parse_disasm(sample)
    seq=block(ops,0x2d8,"reti")
    need([x[1] for x in seq]==["push","in","push","pop","out","pop","reti"],"Local-label parser regression")
    try:block(ops,0x2d8,"ret")
    except RuntimeError:pass
    else:raise RuntimeError("Missing terminal accepted")
    print("BUILD PARSER SELF TESTS PASS 2/2")
if __name__=="__main__":
    import sys
    self_test()
    if "--self-test" not in sys.argv:verify()

