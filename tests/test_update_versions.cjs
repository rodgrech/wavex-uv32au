const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const s=fs.readFileSync('link.html','utf8');
const body=s.slice(s.indexOf('function updStart('),s.indexOf('const sleep =',s.indexOf('function updStart(')));
const sent=[],states=[];
const ctx=vm.createContext({Date,Math,Uint8Array,cmd:(...x)=>sent.push(x),updUI:(...x)=>states.push(x),clearTimeout:()=>{},setTimeout:()=>{},log:()=>{},refresh:()=>{}});
vm.runInContext('const ota={img:new Uint8Array(4096),crc:123,armed:Date.now()};const linked=true,heardHello=true,st={bat:90},probeT=null;',ctx);
vm.runInContext(body,ctx);
for(const version of ['6.3','6.9.5','6.10.0']){
 ctx.version=version;vm.runInContext('ota.radioVer=version;ota.armed=Date.now();updStart()',ctx);assert.equal(sent.at(-1)[0],'U4096,0000007B');
}
const count=sent.length;vm.runInContext("ota.radioVer='6.2';updStart()",ctx);assert.equal(sent.length,count);assert.match(states.at(-1)[0],/put 6.3/);
console.log('Bluetooth version gate: 6.3, 6.9.5 and 6.10.0 accepted; pre-updater firmware rejected.');
