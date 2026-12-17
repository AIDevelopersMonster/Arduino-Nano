import fs from 'node:fs';
import vm from 'node:vm';
import assert from 'node:assert/strict';
const html=fs.readFileSync(new URL('./index.html',import.meta.url),'utf8');
const src=html.match(/<script>([\s\S]*?)<\/script>/)[1];
const sandbox={console,document:{getElementById:()=>({classList:{toggle(){}}})}};
vm.createContext(sandbox);
vm.runInContext(src.slice(0,src.indexOf("document.addEventListener('keydown'")),sandbox);
const result=vm.runInContext('selfTest()',sandbox);
assert.equal(result.pass,true,result.fail);console.log('CORE',result.checks,'PASS');
const cases=vm.runInContext('CASES.map(p=>({id:p.id,c:normalize(p.cfg),m:allowed(p.cfg.timer).map(m=>({mode:m.id,r:regs(m.id,p.cfg),s:series(m.id,normalize(p.cfg))}))}))',sandbox);
for (const {id,c,m} of cases) {
 for(const {mode,s,r} of m){
   const T=c.top,P=mode==='fast'?T+1:2*T;
   assert.equal(s.length,4*T+1);
   for(let i=0;i<s.length;i++){
     const v=i%P;
     assert.equal(s[i].count,mode==='fast'?v:Math.min(v,P-v));
     assert.equal(s[i].k,i);
     if(!c.write){
       let high=mode==='fast'?c.ocr+1:2*c.ocr;
       if(c.inv)high=P-high;
       const measured=s.slice(0,P).reduce((a,p)=>a+p.oc,0);
       assert.equal(measured,high);
       if(mode==='fast')assert.equal(s[i].oc,Number((v<=c.ocr)!==c.inv));
     }
   }
   if(c.write){
     let tick=mode==='pc'?T:P;
     assert.equal(s[95].buffer,63);assert.equal(s[96].buffer,191);
     assert.equal(s[tick-1].active,63);assert.equal(s[tick].active,191);
   }
   if(c.timer===2)assert.equal(r.b&7,4);
 }
 console.log(id,'PASS',m.length,'modes');
}
console.log('Independent case checks PASS');
