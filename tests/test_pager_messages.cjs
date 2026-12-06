const fs = require('fs'), vm = require('vm'), assert = require('assert');
const html = fs.readFileSync(require('path').join(__dirname, '../link.html'), 'utf8');
assert(!/[\u00c2\u00e2\ufffd]/.test(html), 'Link page contains corrupted UTF-8 text');
for (const m of html.matchAll(/<script(?:\s[^>]*)?>([\s\S]*?)<\/script>/g)) new vm.Script(m[1]);
function element() { return { children: [], textContent: '', _html: '', className: '', classList: { add() {} }, appendChild(e) { this.children.push(e); }, set innerHTML(v) { this._html=v; this.children=[]; }, get innerHTML() { return this._html; } }; }
const nodes = Object.fromEntries(['chat','pagerstatus','msgsub','tabbar','chname'].map(id => [id,element()]));
const saved = new Map(); let chimes = 0;
const ctx = { Date, pagerHistoryAvailable:false,pagerHistoryCount:0,pagerHistoryOverwritten:0,pagerLatestPage:null, JSON, pagerSnapshot: null, pagerUpdatedAt:Date.now(), st: {name:'AIR EX1'}, msgs: [], pagerActive: false, pagerHz: 0, pagerLastSnapshot: '', notifyOn: false,
  pagerAliases: {1000001:'Example Pager',1000002:'Example Two'},
  $: id => nodes[id], store: {set:(k,v)=>saved.set(k,JSON.parse(JSON.stringify(v)))},
  mhz: hz=>(hz/1e6).toFixed(4), drawStatus(){}, refresh(){}, fmtWhen:()=> 'Today', chime(){chimes++;},
  document: { createElement:element, body:{dataset:{pane:'msgs'}},hidden:false },
  getComputedStyle:()=>({display:'none'}) };
vm.createContext(ctx);
const section=(a,b)=>html.slice(html.indexOf(a),html.indexOf(b,html.indexOf(a)));
vm.runInContext(section('function saveMsgs(', 'function fmtWhen(')+section('function drawMsgs(', 'function sendMsg(')+section('function msgIn(', 'function msgDone(')+section('function drawPagerHeader(', 'function handle('),ctx);
const page=(ready=1, ric=1000002, text='TEST <tag>; local')=>`P;1;148587500;512;1;100;30;0;1;1;8;${ric};${ready};${text}`;
ctx.pagerStatus(page());ctx.pagerStatus(page());
assert.equal(ctx.msgs.length,1);assert.equal(chimes,1);assert.equal(ctx.msgs[0].pager.capcode,1000002);
assert(ctx.msgs[0].pager.alias.includes('Example Two'));
assert.equal(nodes.chat.children.at(-1).children.at(-1).textContent,'TEST <tag>; local');
assert(nodes.chat.children.at(-1).children[0].textContent.includes('RIC 1000002'));
assert(nodes.msgsub.textContent.includes('POCSAG pages'));
assert.equal(nodes.chname.textContent,'Pager Decoder');
ctx.st.name='Another channel';ctx.drawPagerHeader();
assert.equal(nodes.chname.textContent,'Pager Decoder');
assert.equal(saved.get('msgs')[0].pager.hz,148587500);
ctx.pagerStatus(page(0));ctx.pagerStatus(page());assert.equal(ctx.msgs.length,2);
ctx.pagerStatus(page(1,42,'Unknown recipient'));assert.equal(ctx.msgs.at(-1).pager.alias,'Unknown capcode');
const n=ctx.msgs.length;ctx.pagerStatus(page(1,42,'   '));ctx.pagerStatus('P;invalid');assert.equal(ctx.msgs.length,n);
ctx.pagerStatus('P;0;148587500;512;1;100;30;0;1;1;8;42;1;Closed');assert.equal(ctx.msgs.length,n);
assert.equal(ctx.pagerActive,false);
assert.equal(nodes.chname.textContent,'Another channel');
console.log('Pager Messages: alias/capcode display, metadata storage, repeated-poll suppression, rearm, unknown addresses, safe text and malformed records pass.');
