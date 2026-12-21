// Inspect KF4.DAT map headers without loading the entire archive into memory.
const fs=require('fs');
const path=process.argv[2];const map=Number(process.argv[3]||0);
const fd=fs.openSync(path,'r'),toc=Buffer.alloc(0x20000);fs.readSync(fd,toc,0,toc.length,0);
for(let i=0;i<toc.readUInt32LE(4);i++){
  const e=0x40+i*0x40,name=toc.toString('ascii',e,e+0x34).split('\0')[0];
  if(name!==String(map).padStart(3,'0')+'.map')continue;
  const off=toc.readUInt32LE(e+0x3c),size=toc.readUInt32LE(e+0x34),header=Buffer.alloc(0x2000);
  fs.readSync(fd,header,0,header.length,off);
  const fields={offset:off,size,first_part:header.readUInt32LE(0),models:header.readUInt32LE(4),collision:header.readUInt32LE(8),
    packet:header.readUInt32LE(0x24),sound:header.readUInt32LE(0x28),script:header.readUInt32LE(0x4c),
    record_models:header.readUInt16LE(0x2c),records:header.readUInt16LE(0x3c),flag_blocks:header.readUInt16LE(0x3e),
    objects:header.readUInt16LE(0x40),spawns:header.readUInt16LE(0x42),items:header.readUInt16LE(0x44)};
  console.log(fields);
  const pos=0x17c0;console.log('first record:',header.subarray(pos,pos+0x80).toString('hex').match(/.{1,32}/g).join(' '));
  break;
}
fs.closeSync(fd);
