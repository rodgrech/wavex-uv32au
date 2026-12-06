const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const stem=process.argv[2]||'dist/wavex-au-r7-bt-settings-v1-bench-pocsag';
const expected=fs.readFileSync(stem+'.bin');const expectedVersion=expected.toString('latin1').match(/UV32 fw (\d+\.\d+\.\d+)/)[1];
const s=fs.readFileSync('link.html','utf8'),ctx=vm.createContext({TextDecoder,Uint8Array,Math,Date,atob});
vm.runInContext(s.slice(s.indexOf('function crc32('),s.indexOf('function updUI(')),ctx);
vm.runInContext(`const ota={state:'idle',waiting:null,radioVer:'6.9.1'};let result='';const linked=false;function $(id){return {style:{}};}function updUI(msg,bad){result={msg,bad};}`,ctx);
vm.runInContext(s.slice(s.indexOf('async function updPick('),s.indexOf('function updStart(')),ctx);
(async()=>{
for(const ext of ['bin','html']){
 const bytes=fs.readFileSync(stem+'.'+ext);
 ctx.file={name:'firmware.'+ext,arrayBuffer:async()=>bytes.buffer.slice(bytes.byteOffset,bytes.byteOffset+bytes.byteLength)};
 await vm.runInContext('updPick(file)',ctx);
 assert.equal(vm.runInContext('ota.ver',ctx),expectedVersion);assert.equal(vm.runInContext('ota.img.length',ctx),expected.length);assert(!vm.runInContext('result.bad',ctx));
}
for(const [text,expected] of [['UV-32 fw 6.3','6.3'],['UV32 fw 6.9.2 Bluetooth','6.9.2'],['random file','']]){ctx.img=Uint8Array.from(Buffer.from(text));assert.equal(vm.runInContext('verIn(img)',ctx),expected);}
const invalid=Buffer.alloc(5000);ctx.file={name:'bad.bin',arrayBuffer:async()=>invalid.buffer.slice(invalid.byteOffset,invalid.byteOffset+invalid.byteLength)};
await vm.runInContext('updPick(file)',ctx);assert.equal(vm.runInContext('ota.img',ctx),null);assert(vm.runInContext('result.bad',ctx));
console.log('Bluetooth update file: actual firmware BIN and HTML accepted; upstream version supported, full patch version retained, invalid firmware rejected.');
})().catch(e=>{console.error(e);process.exitCode=1;});
