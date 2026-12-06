const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const html=fs.readFileSync(process.argv[3]||'dist/uv32-studio.html','utf8');
new vm.Script(html.slice(html.indexOf('<script>')+8,html.lastIndexOf('</script>')));
const nodes=new Map(),cableNodes=new Map();
function element(){return {dataset:{},style:{},disabled:false,hidden:true,value:'',textContent:'',files:[],handlers:{},setAttribute(k,v){this[k]=v;},removeAttribute(k){delete this[k];},hasAttribute(k){return k in this;},addEventListener(k,fn){this.handlers[k]=fn;}};}
function get(map,id){if(!map.has(id))map.set(id,element());return map.get(id);}
const shadow={getElementById:id=>get(cableNodes,id),appendChild(){}};
get(nodes,'studioCable').attachShadow=()=>shadow;
const state={ota:{state:'idle'},disconnects:0,resizes:0,uploaded:null,toasts:[]};
const doc={body:{dataset:{}},createElement:()=>element()};
const ctx=vm.createContext({Uint8Array,DataView,TextDecoder,TextEncoder,Date,Math,Number,Error,URL,Blob,atob,btoa,console,setTimeout,clearTimeout,document:doc,navigator:{serial:{requestPort:async()=>{throw Object.assign(new Error('cancelled'),{name:'NotFoundError'});}}},$:id=>get(nodes,id),ota:state.ota,toast:(...x)=>state.toasts.push(x),disconnect:()=>state.disconnects++,resize:()=>state.resizes++,updUI:msg=>{state.error=msg;},updPick:async f=>{state.uploaded=new Uint8Array(await f.arrayBuffer());}});
const mount=html.slice(html.indexOf('// ---- Same-page cable flasher'),html.lastIndexOf('</script>'));
vm.runInContext(mount,ctx);
(async()=>{
 assert(shadow.innerHTML.includes('Optional: your own channels'));
 assert(cableNodes.has('btnStart'));assert(!nodes.has('btnStart'));
 get(nodes,'studioWire').onclick();assert.equal(doc.body.dataset.studio,'cable');
 get(nodes,'studioBt').onclick();assert.equal(doc.body.dataset.studio,'bluetooth');
 await get(nodes,'studioBundled').onclick();
 const expected=fs.readFileSync(process.argv[2]||'dist/wavex-au-mic-audio-v1-bench-pocsag.bin');
 assert.deepEqual(Buffer.from(state.uploaded),expected);
 state.ota.state='running';get(nodes,'studioWire').onclick();assert.equal(doc.body.dataset.studio,'bluetooth');
 assert.equal(vm.runInContext('beforeCableStart()',ctx),false);
 state.ota.state='idle';
 // A cancelled chooser releases the lock for both flash and backup paths.
 for(const id of ['btnStart','btnBackup']){
  await get(cableNodes,id).handlers.click();assert.equal(vm.runInContext('studioCableBusy',ctx),false);
 }
 assert.equal(state.disconnects,2);
 // User CSV selections in the cable view also feed the Bluetooth image button.
 const csv=fs.readFileSync('src/channels.csv','utf8').replace(',CB EX1,',',TEST01,');
 get(cableNodes,'csvFile').files=[{name:'channels.csv',text:async()=>csv}];
 await get(cableNodes,'csvFile').handlers.change();
 get(nodes,'studioBt').onclick();await get(nodes,'studioBundled').onclick();
 const at=expected.indexOf('CHA2'),after=at+8+200*28;
 assert.equal(Buffer.from(state.uploaded).indexOf('TEST01')>=at,true);
 assert.deepEqual(Buffer.from(state.uploaded.slice(0,at)),expected.subarray(0,at));
 assert.deepEqual(Buffer.from(state.uploaded.slice(after)),expected.subarray(after));
 console.log('Studio: isolated controls, view switching, bundled binary, CSV transfer to Bluetooth, transport locks and cancelled chooser recovery pass.');
})().catch(e=>{console.error(e);process.exitCode=1;});
