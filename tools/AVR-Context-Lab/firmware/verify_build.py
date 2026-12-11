"""Check actual linked machine code and record provenance before upload."""
import hashlib, json, re, sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
F=ROOT/"firmware"
def need(ok,msg):
    if not ok: raise RuntimeError(msg)
def verify():
    symbols={m[2]:int(m[0],16) for m in re.findall(r"(?m)^([0-9a-fA-F]+)\s+([Tt])\s+(\S+)\s*$",(F/"monitor.nm").read_text(encoding="utf-8-sig"))}
    for key in ("__vector_7","__vector_8","probe_run","probe_resume"):need(key in symbols,"Missing "+key)
    need(sorted(k for k in symbols if re.fullmatch(r"__vector_\d+",k))==["__vector_7","__vector_8"],"Unexpected strong ISR")
    text=(F/"monitor.disasm").read_text(encoding="utf-8-sig")
    ops={}
    for line in text.splitlines():
        m=re.match(r"^[ \t]*([0-9a-fA-F]+):[ \t]+((?:[0-9a-fA-F]{2}[ \t]+){2,4})([a-z][a-z0-9.]*)(?:[ \t]+(.*))?$",line)
        if m is None:continue
        addr=int(m[1],16);raw=bytes.fromhex(m[2]);ops[addr]={"byte":addr,"hex":raw.hex(" "),"mnemonic":m[3],"operand":(m[4] or "").strip()}
    for n in (7,8):
        v=ops.get(4*n,{});need(v.get("mnemonic")=="jmp",f"Vector {n} not JMP")
        b=bytes.fromhex(v["hex"]);need(len(b)==4 and int.from_bytes(b[:2],"little")==0x940c and 2*int.from_bytes(b[2:],"little")==symbols[f"__vector_{n}"],"Vector target mismatch")
    resume=symbols["probe_resume"]
    need(resume%2==0 and ops.get(resume-4,{}).get("mnemonic")=="sei" and ops.get(resume-2,{}).get("mnemonic")=="nop","SEI/NOP/resume boundary mismatch")
    def block(n):
        pos=symbols[f"__vector_{n}"];out=[]
        for _ in range(1024):
            q=ops.get(pos);need(q is not None,"Disassembly gap in ISR")
            out.append(q)
            if q["mnemonic"]=="reti":return out
            need(q["mnemonic"] not in ("ret","jmp","rjmp","call","rcall","icall","ijmp"),"Unexpected control transfer in selected ISR")
            pos+=len(bytes.fromhex(q["hex"]))
        raise RuntimeError("No RETI")
    a,b=block(7),block(8)
    def regs(block,op):return [q["operand"].split(";")[0].strip() for q in block if q["mnemonic"]==op]
    need(regs(a,"push")==["r1","r0","r0","r18"] and regs(a,"pop")==["r18","r0","r0","r1"],"ASM frame mismatch")
    files=["monitor.elf","monitor.hex","monitor.map","monitor.nm","monitor.lst","monitor.disasm","gcc-version.txt"]
    data={"source_revision":(ROOT/"SOURCE_REVISION.txt").read_text(encoding="utf-8-sig").strip(),"resume_byte":resume,"resume_word":resume//2,
          "vectors":{"7":symbols["__vector_7"],"8":symbols["__vector_8"]},"gcc":(F/"gcc-version.txt").read_text(encoding="utf-8-sig").strip(),
          "asm_push":regs(a,"push"),"asm_pop":regs(a,"pop"),"c_push":regs(b,"push"),"c_pop":regs(b,"pop"),
          "asm_listing":a,"c_listing":b,"artifacts":{n:hashlib.sha256((F/n).read_bytes()).hexdigest() for n in files}}
    (F/"build-info.json").write_text(json.dumps(data,indent=2),encoding="utf-8")
    print("MACHINE_CODE_PASS: linked vector 7/8, SEI/NOP/resume, ASM PUSH/POP, both RETI; resume word",hex(resume//2))
if __name__=="__main__":verify()
