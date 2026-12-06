const fs=require('fs'),vm=require('vm'),assert=require('assert');
const html=fs.readFileSync(require('path').join(__dirname,'../link.html'),'utf8');
const code=html.slice(html.indexOf('function pagerHistoryLine('),html.indexOf('function drawVirtualDisplay('));
let received=[],sent=[],saved=new Map();
const ctx={pagerHistorySession:100,pagerHistoryCursor:0,pagerHistoryAvailable:false,pagerHistoryCount:0,pagerHistoryOldest:0,pagerHistoryOverwritten:0,pagerLatestPage:null,linked:true,pagerAliases:{1000001:'Example Pager'},pagerAfter:(a,b)=>((a-b)|0)>0,
store:{set:(k,v)=>saved.set(k,v)},send:s=>sent.push(s),drawVirtualDisplay(){},msgIn:(text,pager)=>received.push({text,pager}),log(){}};
vm.createContext(ctx);vm.runInContext(code,ctx);
ctx.pagerHistoryLine('H;100;1;3;3;0');
ctx.pagerHistoryLine('M;100;1;148587500;1000001;SAME; TEST');
ctx.pagerHistoryLine('M;100;1;148587500;1000001;SAME; TEST');
ctx.pagerHistoryLine('M;100;2;148587500;1000001;SAME; TEST');
assert.equal(received.length,2);assert.equal(received[0].text,'SAME; TEST');assert.equal(received[0].pager.alias,'Example Pager');assert.equal(ctx.pagerHistoryCursor,2);
ctx.pagerHistoryLine('M;100;4;148587500;42;OUT OF ORDER');assert.equal(received.length,2);assert.equal(sent.at(-1),'J2');
ctx.pagerHistoryLine('H;100;5;10;6;4');ctx.pagerHistoryLine('M;100;5;148987500;42;AFTER OVERFLOW');assert.equal(received.length,3);assert.equal(ctx.pagerHistoryCursor,5);
ctx.pagerHistoryLine('H;200;1;2;2;0');assert.equal(ctx.pagerHistoryCursor,0);assert.equal(ctx.pagerLatestPage,null);assert.equal(sent.at(-1),'J0');
ctx.pagerHistoryLine('M;100;6;148587500;42;WRONG SESSION');assert.equal(received.length,3);
ctx.pagerHistoryLine('M;200;1;148587500;42;<script>literal</script>');assert.equal(received.length,4);assert.equal(ctx.pagerHistoryCursor,1);
ctx.pagerHistoryLine('H;bad');ctx.pagerHistoryLine('M;bad');assert.equal(received.length,4);
// Reconnect/reload retaining its saved cursor must not replay the last page.
ctx.pagerHistoryCursor=saved.get('pagerHistoryCursor').cursor;ctx.pagerHistoryLine('H;200;1;2;2;0');ctx.pagerHistoryLine('M;200;1;148587500;42;<script>literal</script>');assert.equal(received.length,4);
console.log('Bluetooth history: separate identical pages, polling duplicates, cursor persistence, gaps/overflow, restart, malformed records and literal text pass.');
