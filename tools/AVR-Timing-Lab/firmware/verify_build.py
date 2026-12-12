"""NANO-04.6H: derive timing only from actual AVR machine instructions.
Fail closed for unknown instructions or unexpected marker/counter layout."""
import hashlib,json,re
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
F=ROOT/"firmware"
def need(ok,msg):
    if not ok: raise RuntimeError(msg)
CYCLES={"push":2,"pop":2,"in":1,"out":1,"sbi":2,"cbi":2,"lds":2,"sts":2,
        "adiw":2,"sbiw":2,"subi":1,"sbci":1,"eor":1,"clr":1,"ldi":1,"mov":1,
        "movw":1,"add":1,"adc":1,"inc":1,"dec":1,"nop":1,"reti":4}
def operands(q):
    return [s.strip() for s in q["operand"].split(";")[0].split(",")]
def verify():
    nm=(F/"monitor.nm").read_text(encoding="utf-8-sig")
    symbols={m[2]:int(m[0],16) for m in re.findall(r"(?m)^([0-9a-fA-F]+)\s+([A-Za-z])\s+(\S+)\s*$",nm)}
    strong=re.findall(r"(?m)^[0-9a-fA-F]+\s+T\s+(__vector_\d+)\s*$",nm)
    need(set(strong)=={"__vector_11","__vector_12"},"Unexpected strong IRQ vectors")
    need("irq_count" in symbols,"Missing irq_count symbol")
    count=symbols["irq_count"]-0x800000
    need(0x100<=count<0x8ff,"Counter outside SRAM")
    ops={}
    for line in (F/"monitor.disasm").read_text(encoding="utf-8-sig").splitlines():
        m=re.match(r"^[ \t]*([0-9a-fA-F]+):[ \t]+((?:[0-9a-fA-F]{2}[ \t]+){2,4})([a-z][a-z0-9.]*)(?:[ \t]+(.*))?$",line)
        if m:
            raw=bytes.fromhex(m[2]);ops[int(m[1],16)]={"byte":int(m[1],16),"hex":raw.hex(" "),"mnemonic":m[3],"operand":(m[4] or "").strip()}
    for n in (11,12):
        v=ops.get(4*n,{})
        need(v.get("mnemonic")=="jmp",f"Vector {n} not JMP")
        b=bytes.fromhex(v["hex"])
        need(len(b)==4 and int.from_bytes(b[:2],"little")==0x940c and 2*int.from_bytes(b[2:],"little")==symbols[f"__vector_{n}"],"Vector target mismatch")
    profiles={}
    for n,label in [(11,"ASM"),(12,"GCC")]:
        pos=symbols[f"__vector_{n}"]; block=[]
        for _ in range(512):
            q=ops.get(pos);need(q is not None,"Disassembly gap")
            op=q["mnemonic"];need(op in CYCLES,"Unknown/branching ISR instruction: "+op)
            block.append(dict(q,cycles=CYCLES[op]));pos+=len(bytes.fromhex(q["hex"]))
            if op=="reti":break
        need(block[-1]["mnemonic"]=="reti","No RETI")
        start=[i for i,q in enumerate(block) if q["mnemonic"]=="sbi"]
        end=[i for i,q in enumerate(block) if q["mnemonic"]=="cbi"]
        need(len(start)==len(end)==1 and start[0]<end[0],"Marker layout")
        a,b=start[0],end[0]
        for q in (block[a],block[b]):
            z=operands(q);need(len(z)==2 and int(z[0],0)==5 and int(z[1],0)==2,"Wrong D10 marker pin")
        body=block[a:b+1]
        need(sum(q["mnemonic"]=="nop" for q in body)==128,"NOP count")
        need(sum(q["mnemonic"]=="nop" for q in block)==128,"NOP outside marker")
        loads=[int(operands(q)[1],0) for q in block if q["mnemonic"]=="lds"]
        stores=[int(operands(q)[0],0) for q in block if q["mnemonic"]=="sts"]
        need(sorted(loads)==sorted(stores)==[count,count+1],"Counter address/operation count")
        need(all(q["mnemonic"] not in ("lds","sts") for q in block[:a]+block[b+1:]),"Counter outside marker")
        save=[q for q in block[:a] if q["mnemonic"]=="in" and int(operands(q)[1],0)==0x3f]
        restore=[q for q in block[b+1:] if q["mnemonic"]=="out" and int(operands(q)[0],0)==0x3f]
        need(len(save)==len(restore)==1,"SREG not explicitly saved/restored")
        pushes=[operands(q)[0] for q in block if q["mnemonic"]=="push"]
        pops=[operands(q)[0] for q in block if q["mnemonic"]=="pop"]
        need(pushes==pops[::-1],"Stack imbalance")
        total=lambda z:sum(q["cycles"] for q in z)
        profile={"vector_index":n,"vector_byte":4*n,"handler_byte":symbols[f"__vector_{n}"],
                 "entry_cycles":4,"vector_cycles":3,"prologue_cycles":total(block[:a]),
                 "body_cycles":total(body),"epilogue_cycles":total(block[b+1:-1]),"reti_cycles":4,
                 "full_irq_cycles":7+total(block),"marker_delay_from_accept_cycles":7+total(block[:a+1]),
                 "marker_high_cycles":total(block[a+1:b+1]),"push":pushes,"pop":pops,"listing":block}
        profiles[label]=profile
        if label=="ASM":
            need(pushes==["r24","r24","r25"] and profile["full_irq_cycles"]==167 and profile["marker_high_cycles"]==140,"ASM timing mismatch")
    files=["monitor.elf","monitor.hex","monitor.map","monitor.nm","monitor.lst","monitor.disasm","gcc-version.txt"]
    data={"source_revision":(ROOT/"SOURCE_REVISION.txt").read_text(encoding="utf-8-sig").strip(),"gcc":(F/"gcc-version.txt").read_text(encoding="utf-8-sig").strip(),
          "profiles":profiles,"artifacts":{n:hashlib.sha256((F/n).read_bytes()).hexdigest() for n in files}}
    (F/"build-info.json").write_text(json.dumps(data,indent=2),encoding="utf-8")
    print("MACHINE_CODE_PASS",[(k,v["full_irq_cycles"],v["marker_high_cycles"]) for k,v in profiles.items()])
if __name__=="__main__":verify()
