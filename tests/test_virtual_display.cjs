const fs=require('fs'),vm=require('vm'),assert=require('assert');
const html=fs.readFileSync(require('path').join(__dirname,'../link.html'),'utf8');
const ids=['vlink','vbattery','vtitle','vmain','vsignal','vdetail','vfooter'];
const nodes=Object.fromEntries(ids.map(id=>[id,{textContent:''}]));
const ctx={Date,pagerHistoryAvailable:false,pagerHistoryCount:0,pagerHistoryOverwritten:0,pagerLatestPage:null,st:null,linked:false,pagerSnapshot:null,pagerUpdatedAt:Date.now(),pagerActive:false,lastStatus:Date.now(),
 $:id=>nodes[id],mhz:hz=>(hz/1e6).toFixed(4),sText:v=>v===134?'S9':'S0',dBm:v=>Math.round(v/2-140),
 SCREENS:JSON.parse(html.match(/const SCREENS = (\[[^\n]+\]);/)[1].replace(/'/g,'"')),
 pagerAliases:{1000001:'Example Pager',1000002:'Example Two'}};
vm.createContext(ctx);vm.runInContext(html.slice(html.indexOf('function drawVirtualDisplay('),html.indexOf('function drawPagerHeader(')),ctx);
ctx.drawVirtualDisplay();assert.equal(nodes.vmain.textContent,'Disconnected');
ctx.linked=true;ctx.st={name:'ZONE2 EX1',mode:'C',zone:2,zoneChan:1,chan:6,hz:146520000,bars:9,lvl:134,bat:90,screen:0};
ctx.drawVirtualDisplay();assert.equal(nodes.vtitle.textContent,'RFS');assert.equal(nodes.vmain.textContent,'ZONE2 EX1');assert.equal(nodes.vdetail.textContent,'Channel 1');assert.equal(nodes.vsignal.textContent,'S9  -73 dBm');
ctx.pagerActive=true;ctx.pagerSnapshot='P;1;148587500;512;1;100;20;16;0;0;0;1000001;1;TEST <tag>; text'.split(';');
ctx.drawVirtualDisplay();assert.equal(nodes.vmain.textContent,'148.5875 MHz');assert(nodes.vdetail.textContent.includes('Example Pager\nRIC 1000001'));assert(nodes.vdetail.textContent.includes('TEST <tag>; text'));
ctx.pagerSnapshot[12]='0';ctx.drawVirtualDisplay();assert(nodes.vdetail.textContent.includes('Good 20  Bad 16')&&!nodes.vdetail.textContent.includes('TEST'));
ctx.lastStatus=Date.now()-6000;ctx.drawVirtualDisplay();assert.equal(nodes.vlink.textContent,'STALE');assert(nodes.vfooter.textContent.includes('last known'));
ctx.pagerActive=false;ctx.lastStatus=Date.now();ctx.st.screen=15;ctx.drawVirtualDisplay();assert.equal(nodes.vmain.textContent,'Zones');assert(nodes.vdetail.textContent.includes('not sent'));
ctx.linked=false;ctx.drawVirtualDisplay();assert.equal(nodes.vmain.textContent,'Disconnected');assert(!nodes.vdetail.textContent.includes('TEST'));
console.log('Virtual display: channel/zone numbering, live signal, paging text/counters, menu limits, stale and disconnected states pass.');
