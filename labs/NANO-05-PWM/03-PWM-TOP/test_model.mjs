// Проверка модели без внешних модулей. Node.js 20+.
import fs from 'node:fs';
import vm from 'node:vm';
import assert from 'node:assert/strict';
const html=fs.readFileSync(new URL('./index.html',import.meta.url),'utf8');
const src=html.match(/<script>([\s\S]*?)<\/script>/)[1];
new vm.Script(src);
const m=vm.runInNewContext(src.slice(0,src.indexOf('// Интерфейс.'))+
 '\n;({selfTest,calc,registers,experiments,sample,edges,pick,validate,cfg})');
console.log('Самопроверка',m.selfTest(),'PASS');
const refs=[
 [256,128,976.5625,0x83,0x03,'PD6 / D6'],[250,125,1000,0x23,0x0B,'PD5 / D5'],
 [250,125,2000,0x23,0x0B,'PD3 / D3'],[1024,512,1953.125,0x83,0x0A,'PB1 / D9'],
 [2000,1000,1000,0x82,0x1A,'PB1 / D9'],[16000,8000,1000,0x82,0x19,'PB1 / D9'],
 [16000,8000,1000,0x23,0x19,'PB2 / D10'],[16000,8000,1000,0x82,0x11,'PB1 / D9'],
 [800,200,20000,0x20,0x11,'PD2 / D2'],[363,182,16000000/363,0x82,0x19,'PB1 / D9']
];
assert.equal(m.experiments.length,10);
for(const [i,{c,id}] of m.experiments.entries()){
 const r=m.calc(c);
 assert.deepEqual([r.ticks,r.highTicks,r.counterHz,r.tccrA,r.tccrB,r.pin],refs[i]);
 assert.equal(id,'P'+(i+1));console.log(id,'PASS');
}
const modes=['fast','pc','pfc'],timers=[0,1,2,3,4],short=t=>[0,2].includes(t);
const w8=[['255','ocr'],['255','ocr'],[]],w16=[['255','511','1023','icr','ocr'],['255','511','1023','icr','ocr'],['icr','ocr']];
const codes8=[[3,7],[1,5],[]],codes16=[[5,6,7,14,15],[1,2,3,10,11],[8,9]];
const div=t=>t===2?[1,8,32,64,128,256,1024]:[1,8,64,256,1024];
let configs=0,points=0;
// Независимый автомат с инкрементом, декрементом и срабатыванием сравнения.
for(const t of timers)for(const [j,mode] of modes.entries()){
 const sourceList=(short(t)?w8:w16)[j];
 for(const [idx,s] of sourceList.entries()){
  const M=+s||(short(t)?255:65535),base=[0x44,0x80,0xB0,0x90,0xA0][t];
  const w=(short(t)?codes8:codes16)[j][idx];
  for(const [idxN,N] of div(t).entries())for(const ch of s==='ocr'?['B']:['A','B']){
   const c=m.cfg(t,mode,s,M,N,ch,1),v=m.calc(c),regs=m.registers(c);
   assert.equal(v.wgm,w);
   assert.equal(v.tccrA,(ch==='A'?128:32)+w%4);
   assert.equal(v.tccrB,8*Math.floor(w/4)+idxN+1);
   assert.equal(regs.at(-1).addr,base+(short(t)?(ch==='A'?3:4):(ch==='A'?8:10)));
   if(s==='icr')assert.equal(regs[3].addr,base+6);
   if(s==='ocr')assert.equal(regs[3].addr,base+(short(t)?3:8));
   configs++;
  }
  for(const top of +s?[M]:[3,4,7,62,M])for(const C of [0,1,Math.floor(top/2),top-1,top])for(const inv of [false,true]){
   const c={...m.cfg(t,mode,s,top,1,'B',C),inv},r=m.calc(c),P=j===0?top+1:2*top;
   let y=0,d=1,bit=Number(!j||C>0),h=0,edges=[];
   for(let tick=0;tick<P;tick++){
    const a=m.sample(c,tick,r);
    if(a.count!==y||a.dir!==(d>0?'up':'down')||a.level!==(inv?1-bit:bit))throw Error(JSON.stringify({c,tick,a,y,d,bit}));
    points++;h+=a.level;
    const before=bit;
    if(j===0){
     if(y===C)bit=0;
     if(y===top){y=0;bit=1;}else y++;
    }else{
     if(C>0&&C<top&&y===C)bit=Number(d<0);
     y+=d;if(y===top||y===0)d=-d;
    }
    if(bit!==before)edges.push((tick+1)%P);
   }
   assert.deepEqual([...m.edges(c,r)],edges.sort((a,b)=>a-b));assert.equal(h,r.highTicks);
   assert.equal(r.ticks,P);assert.equal(r.outputHz===null,h===0||h===P);
  }
 }
}
console.log('Конфигураций регистров',configs,'тактов проверено',points,'PASS');
for(const wrong of [{N:32},{source:'ocr',channel:'A'},{mode:'pfc'},{timer:4,source:'icr',top:65536},{ocr:256},{ocr:-1},{top:10},{top:NaN},{source:'icr'}]){
 assert.throws(()=>m.calc({...m.experiments[0].c,...wrong}));
}
// Полный перебор по частоте. Для всех N перечислить каждый разрешённый TOP.
let goals=0,scanned=0;
for(const t of [0,1,2,3,4])for(const [j,mode] of modes.entries())for(const source of ['fixed','ocr','icr','any']){
 for(const hz of [0.001,1,50,976.5625,1000,20000,44100,123456.7,16000000]){
  const expected=(short(t)?w8:w16)[j].filter(s=>source==='any'||s===source||(source==='fixed'&&+s));
  let err=Infinity,max=0;
  for(const s of expected)for(const N of div(t)){
   const upper=+s||(short(t)?255:65535);
   for(let M=+s||3;M<=upper;M++){
    const e=Math.abs(16e6/(N*(j?2*M:M+1))-hz);
    if(e<err||(e===err&&M>max)){err=e;max=M;}
    scanned++;
   }
  }
  const v=m.pick(t,mode,source,hz,50);
  if(!max)assert.equal(v,null);else {assert.equal(v.err,err);assert.equal(v.c.top,max);assert.equal(v.c.channel,'B')}
  goals++;
 }
}
console.log('Задач подбора',goals,'кандидатов перебрано',scanned,'PASS');
console.log('BROWSER MODEL PASS. Аппаратные измерения не выполнялись.');
