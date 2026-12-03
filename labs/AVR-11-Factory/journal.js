/* AVR-11 production journal v1. Local-only; START precedes hardware writes. */
"use strict";
function canonicalUID(input){
  const u=String(input).trim().toUpperCase();
  const m=u.match(/(?:^|\s)UID=([0-9A-F]{20})(?=\s|$|\|)/);
  const x=m?m[1]:u;
  if(!/^[0-9A-F]{20}$/.test(x)||/^0{20}$|^F{20}$/.test(x))throw Error("Invalid 10-byte UID");
  return x;
}
function parseJournal(text){
  if(text!==""&&!text.endsWith("\n"))throw Error("Journal has incomplete last line; do not program");
  const events=text.split("\n").filter(x=>x.trim()).map(x=>JSON.parse(x));
  const map=new Map();
  for(const e of events){
    if(e.schema!==1||typeof e.attemptId!=="string"||!e.attemptId||typeof e.time!=="string")throw Error("Invalid journal event");
    if(e.event==="START"){
      if(map.has(e.attemptId))throw Error("Duplicate START");map.set(e.attemptId,{start:e});
    }else{
      const a=map.get(e.attemptId);if(!a)throw Error("Event without START");
      if(["ISP_PASS","FAIL"].includes(e.event)){
        if(a.end)throw Error("Duplicate terminal event");a.end=e;
      }else if(e.event==="UID"){
        if(a.end?.event!=="ISP_PASS"||a.uid||canonicalUID(e.uid)!==e.uid)throw Error("Invalid UID binding");a.uid=e.uid;
      }else throw Error("Unknown journal event");
    }
  }
  return {events,attempts:map};
}
function statistics(state){
  const a=[...state.attempts.values()],p=a.filter(x=>x.end?.event==="ISP_PASS"),f=a.filter(x=>x.end?.event==="FAIL");
  const identified=p.filter(x=>x.uid);
  return {attempts:a.length,pass:p.length,fail:f.length,pending:a.length-p.length-f.length,unique:new Set(identified.map(x=>x.uid)).size,unidentified:p.length-identified.length,repeat:identified.length-new Set(identified.map(x=>x.uid)).size};
}
class LocalJournal{
  constructor(handle){this.handle=handle;}
  async read(){return parseJournal(await (await this.handle.getFile()).text());}
  async append(event){
    // caller holds navigator.locks for same-origin clients throughout the operation.
    const file=await this.handle.getFile(),before=await file.text();
    const line=JSON.stringify(event)+"\n";parseJournal(before+line);
    const w=await this.handle.createWritable({keepExistingData:true});
    try{await w.seek(file.size);await w.write(line);await w.close();}
    catch(e){try{await w.abort();}catch(_){}throw e;}
    const actual=await (await this.handle.getFile()).text();
    if(actual!==before+line)throw Error("Journal readback mismatch");
    return parseJournal(actual);
  }
}
function journalEvent(event,attemptId,data={}){
  return {...data,schema:1,event,attemptId,time:new Date().toISOString()};
}
