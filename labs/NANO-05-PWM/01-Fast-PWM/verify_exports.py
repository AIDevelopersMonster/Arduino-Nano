"""Independent validation of ten exported NANO-05.1 browser experiments."""
from pathlib import Path
import math,json,sys
CASES=[(127,64,False,True),(63,64,False,True),(191,64,False,True),(63,64,True,True),(0,64,False,True),(255,64,False,True),(127,8,False,True),(127,64,False,False),(255,64,True,True),(128,64,False,True)]
def near(a,b):
    return type(a) in (float,int) and math.isclose(a,b,abs_tol=1e-10,rel_tol=1e-12)
def eq(x,y,label):
    if x!=y:raise ValueError(label+": "+str(x)+" != "+str(y))
def validate(p,config):
    o,n,inv,ddr=config
    a=json.loads(p.read_text(encoding="utf-8-sig"))
    eq(a["schema"],"NANO-05.1/model/0.1.0","schema")
    eq(a["evidence"],"BROWSER_MODEL_NOT_HARDWARE","evidence")
    expected={"ocr":o,"prescaler":n,"inverted":inv,"ddr":ddr}
    eq(a["configuration"],expected,"configuration")
    d=a["derived"];eq(d["input"],expected,"derived input")
    dt=n/16; h=255-o if inv else o+1
    for name,val in dict(periodTicks=256,highTicks=h,lowTicks=256-h,tickUs=dt,periodUs=256*dt,frequencyHz=16e6/n/256,highUs=h*dt,duty=h/256).items():
        if not near(d[name],val):raise ValueError(name)
    eq(d["constant"],"HIGH" if h==256 else "LOW" if h==0 else None,"constant")
    eq(d["pinDriven"],ddr,"pinDriven")
    eq(d["registers"],{"TCCR0A":195 if inv else 131,"TCCR0B":{8:2,64:3}[n],"OCR0A":o,"DDRD6":int(ddr)},"registers")
    points=a["samples"];eq(len(points),512,"sample count")
    for t,pnt in enumerate(points):
        cnt=t%256; oc=int(cnt<=o)^int(inv)
        for k,v in dict(tick=t,tcnt=cnt,oc=oc,pin=oc if ddr else None,timeUs=t*dt,compare=cnt==o,bottom=cnt==0,top=cnt==255).items():
            eq(pnt[k],v,f"tick {t} {k}")
    sel=a["selected"];eq(sel,points[sel["tick"]],"selected sample")
    return len(points)
def main():
    if len(sys.argv)!=2:raise SystemExit("Usage: python verify_exports.py <directory with P1.json...P10.json>")
    directory=Path(sys.argv[1]);good=0;points=0
    for i,config in enumerate(CASES,1):
        try:points+=validate(directory/f"P{i}.json",config);good+=1;print(f"P{i} MODEL PASS")
        except Exception as exc:print(f"P{i} FAIL: {exc}")
    print(f"{good}/10 MODEL PASS; {points} checked samples")
    return 0 if good==10 and points==5120 else 1
if __name__=="__main__":raise SystemExit(main())
