// Compare the compiled native generator with the HTML's original implementation.
const fs=require('fs'), vm=require('vm'), cp=require('child_process');
const html=fs.readFileSync(__dirname+'/ancient_rooms_floor_plan.html','utf8');
const scripts=[...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m=>m[1]);
const context=vm.createContext({console});
for(const script of scripts.slice(0,4))vm.runInContext(script,context);
const source=scripts[4].slice(scripts[4].indexOf('function removeCornerContacts('),scripts[4].indexOf('function scalePreview('));
vm.runInContext(source,context);
const generator=process.argv[2];
const stage=Number(process.argv[3]||4);
const finisherType=Number(process.argv[8]||0);
const symmetry=process.argv[5]==='symmetry';
const requestedWidth=Number(process.argv[6]||64),requestedHeight=Number(process.argv[7]||32);
const width=Math.max(16,Math.min(512,Math.floor(requestedWidth)))&~3;
const height=Math.max(16,Math.min(512,Math.floor(requestedHeight)))&~3;
const thickness=Math.min(2,Math.floor((Math.min(width,height)-1)/2));
const names=process.argv[4]==='all'?vm.runInContext('Object.keys(CONFIGURATIONS).filter(n=>n!=="Finisher"&&n!=="Finisher2")',context):['Xerus','Alfa','Apple','Zebra'];
const seeds=process.argv[4]==='all'?[123456]:[1,123456,777777];
let compared=0;
for(const name of names)for(const seed of seeds)for(const rule of [90,150]){
  const original=vm.runInContext(`(()=>{const w=${width},h=${height},engine=createOperations(w,h,foundation(w,h,${seed},50,${symmetry},${rule}));
    if(${stage}===0&&${seed}===1&&${rule}===90&&${JSON.stringify(name)}==='Xerus')console.error('JS foundation',engine.data.reduce((v,c)=>Math.imul(v,33)+c|0,0));
    for(const step of CONFIGURATIONS[${JSON.stringify(name)}]){runStep(engine,step,w,h,${thickness});
      if(${stage}===0&&${seed}===1&&${rule}===90&&${JSON.stringify(name)}==='Xerus')console.error('JS',typeof step==='string'?step:step.label,engine.data.reduce((v,c)=>Math.imul(v,33)+c|0,0),Array.from(engine.data.slice(64,80)).join(''));}
    if(${stage}>=1)for(const step of CONFIGURATIONS[${JSON.stringify(finisherType===1?"Finisher2":"Finisher")}]){runStep(engine,step,w,h,${thickness});
      if(${stage}===1&&${seed}===1&&${rule}===90&&${JSON.stringify(name)}==='Xerus')console.error('JS finisher',step,engine.data.reduce((v,c)=>Math.imul(v,33)+c|0,0));}
    if(${stage}>=2)floodRegions(engine.data,w,h,64);
    if(${stage}>=3)connectRegions(engine.data,w,h,${symmetry});
    if(${stage}>=4)for(const step of ['shave','unchip','clean','uncrust','enclose'])runStep(engine,step,w,h,${thickness});
    removeCornerContacts(engine.data,w,h);
    enforceMinimumFloorArea(engine.data,w,h);
    return Array.from(engine.data).join('');})()`,context);
  const native=cp.execFileSync(generator,[name,String(seed),String(rule),Number(stage>=1),Number(stage>=4),stage>=2?64:0,Number(stage>=3),Number(symmetry),Number(symmetry),requestedWidth,requestedHeight,2,finisherType].map(String),{encoding:'ascii'}).trim();
  if(original!==native){const at=[...original].findIndex((c,i)=>c!==native[i]);throw Error(`${name} seed ${seed} rule ${rule}: first mismatch at cell ${at}, expected ${original.slice(at-8,at+16)}, got ${native.slice(at-8,at+16)}`);}
  compared++;
}
console.log(`${compared} native layouts match the original HTML cell for cell.`);
