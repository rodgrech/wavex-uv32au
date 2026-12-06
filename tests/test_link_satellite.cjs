const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const s=fs.readFileSync('link.html','utf8'),index=fs.readFileSync('index.html','utf8');
const a=s.indexOf('// A small orbit model:'),b=s.indexOf('function applyRadioTimezone',a);
assert.equal(s.slice(a,s.indexOf('\nfunction patchLinkSatImage',a)).trim(),index.slice(index.indexOf('// A small orbit model:'),index.indexOf('\nfunction programImage()')).trim());
const ctx=vm.createContext({Uint8Array,DataView,Math,Date,Number,isFinite,Error});
vm.runInContext('const SAT_PASSES=120;'+s.slice(a,b),ctx);
const img=new Uint8Array(fs.readFileSync(process.argv[2]));ctx.img=img;ctx.table=new Uint8Array(4432);ctx.table.set([83,65,84,80]);
const before=img.slice(),at=Buffer.from(img).indexOf('SATP');assert(at>=0);
const result=vm.runInContext('patchLinkSatImage(img,table)',ctx);
assert.deepEqual(img,before);assert.deepEqual(result.slice(0,at),before.slice(0,at));assert.deepEqual(result.slice(at+4432),before.slice(at+4432));assert.deepEqual(result.slice(at,at+4432),ctx.table);
ctx.img=new Uint8Array(5000);assert.throws(()=>vm.runInContext('patchLinkSatImage(img,table)',ctx));
ctx.img=before.slice();ctx.img.set([83,65,84,80],4);assert.throws(()=>vm.runInContext('patchLinkSatImage(img,table)',ctx));
ctx.img=before;ctx.table=new Uint8Array(8);assert.throws(()=>vm.runInContext('patchLinkSatImage(img,table)',ctx));
// A synthetic ISS-like orbit exercises prediction and exact radio table bounds.
ctx.tle=['1 25544U 98067A   26339.50000000  .00010000  00000-0  18000-3 0  9999','2 25544  51.6400  90.0000 0005000 100.0000 260.0000 15.50000000123456'];
const predicted=vm.runInContext('buildSatTable([{name:"ISS",down:437.8,tle}],-32.590,149.588,Date.UTC(2026,11,5)/1000,7,10)',ctx);
assert.equal(predicted.bytes.length,4432);assert(predicted.passes.length>0&&predicted.passes.length<=120);
console.log('Link satellites: existing orbit model, valid predictions, exact table replacement, preserved firmware/channel bytes and malformed image rejection pass.');

const tzStart=s.indexOf('function ianaRadioOffset('),tzEnd=s.indexOf('let lastIanaOffset',tzStart);
vm.runInContext(s.slice(tzStart,tzEnd),ctx);
assert.equal(vm.runInContext("ianaRadioOffset('Australia/Sydney',new Date('2026-12-05T00:00:00Z'))",ctx),23);
assert.equal(vm.runInContext("ianaRadioOffset('Australia/Sydney',new Date('2026-06-05T00:00:00Z'))",ctx),22);
assert.equal(vm.runInContext("ianaRadioOffset('Australia/Brisbane',new Date('2026-12-05T00:00:00Z'))",ctx),22);
assert.equal(vm.runInContext("ianaRadioOffset('Australia/Perth',new Date('2026-12-05T00:00:00Z'))",ctx),20);
assert.equal(vm.runInContext("ianaRadioOffset('Etc/UTC',new Date('2026-12-05T00:00:00Z'))",ctx),12);
assert.equal(vm.runInContext("ianaRadioOffset('Australia/Adelaide',new Date('2026-12-05T00:00:00Z'))",ctx),22.5);
console.log('IANA timezone offsets: Sydney winter/summer, Brisbane, Perth, UTC and fractional-offset detection pass.');
