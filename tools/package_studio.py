"""Package Link and the matching cable flasher as one self-contained page.

Usage: python tools/package_studio.py dist/<firmware>.bin
Run package_au.py first to prepare its matching cable flasher.
"""
import base64
import json
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
binary = Path(sys.argv[1]).resolve()
flasher = binary.with_suffix('.html').read_text(encoding='utf-8')
program = json.loads(re.search(r'const PROGRAM = (\{.*?\});', flasher, re.S)[1])
assert base64.b64decode(program['b64']) == binary.read_bytes()
version = re.search(rb'UV32 fw ([0-9.]+)', binary.read_bytes())[1].decode()
link = (root / 'link.html').read_text(encoding='utf-8')
css = re.search(r'<style>(.*?)</style>', flasher, re.S)[1]
css = css.replace(':root', ':host').replace('  body {', '  :host {')
markup = flasher.split('<body>', 1)[1].split('<script>', 1)[0]
script = flasher.split('<script>', 1)[1].split('</script>', 1)[0]
for button in ('btnStart', 'btnBackup'):
    marker = '$("' + button + '").addEventListener("click", async () => {'
    a = script.index(marker) + len(marker)
    b = script.index('\n  });', a)
    script = (script[:a] + '\n    if(!beforeCableStart())return;\n    try {'
              + script[a:b] + '\n    } finally {afterCableFinish();}' + script[b:])
script = script[:script.index('// Exposed for offline testing')]
nav = '''<nav class="studio-nav" aria-label="Connection method"><b>UV-32 Studio</b>
<button id="studioBt" aria-pressed="true">Bluetooth Link</button>
<button id="studioWire" aria-pressed="false">Cable flasher</button>
<span>Bundled firmware VERSION</span></nav>'''.replace('VERSION', version + (' EXT TX TEST' if 'extended-tx' in binary.stem else ''))
style = '''<style>
.studio-nav{flex:none;display:flex;align-items:center;gap:10px;padding:8px 20px;background:#17171b;border-bottom:1px solid #38383a;flex-wrap:wrap}
.studio-nav button{padding:7px 12px;border-radius:8px;background:#2c2c2e;color:#ddd;font:inherit}
.studio-nav button[aria-pressed=true]{background:#0a84ff;color:white}
.studio-nav span{color:#aaa;font-size:12px}
#studioCable{flex:1;min-height:0;overflow:auto;display:block;background:#15140f}
body[data-studio=bluetooth] #studioCable{display:none}
body[data-studio=cable]>main,body[data-studio=cable]>#tabbar{display:none}
@media(max-width:620px){.studio-nav{padding:7px 10px;gap:6px}.studio-nav>b,.studio-nav>span{display:none}}
</style>'''
link = link.replace('<title>UV-32 AU Link</title>', '<title>UV-32 Studio</title>', 1)
link = link.replace('</head>', style + '\n</head>', 1)
link = link.replace('<body>', '<body data-studio="bluetooth">', 1)
link = link.replace('</header>', '</header>\n' + nav, 1)
link = link.replace('</main>', '</main>\n<div id="studioCable" aria-label="Cable firmware flasher"></div>', 1)
link = link.replace('<label class="pick" id="updpick">',
                    '<button id="studioBundled" class="btn">Use bundled / cable-prepared firmware '
                    + version + '</button>\n<label class="pick" id="updpick">', 1)
link = link.replace('async function connect(all) {', '''async function connect(all) {
  if(studioCableBusy){toast('Finish the cable operation before connecting Bluetooth.','bad');return;}''', 1)
link = link.replace('  const t = e.target;\n  if (t && (t.tagName',
                    '  const t = e.composedPath ? e.composedPath()[0] : e.target;\n  if (t && (t.tagName', 1)

def js_literal(value):
    return json.dumps(value, ensure_ascii=True).replace('<', '\\u003c')

mount = '''
// ---- Same-page cable flasher with private DOM and JavaScript scope ----
let studioCableBusy=false;
function studioShow(view){
 if(view==='cable'&&(ota.state==='running'||ota.state==='starting')){toast('Finish the Bluetooth update before using the cable flasher.','bad');return;}
 document.body.dataset.studio=view;
 $('studioBt').setAttribute('aria-pressed',String(view==='bluetooth'));
 $('studioWire').setAttribute('aria-pressed',String(view==='cable'));
 if(view==='bluetooth')resize();
}
$('studioBt').onclick=()=>studioShow('bluetooth');
$('studioWire').onclick=()=>studioShow('cable');
const studioRoot=$('studioCable').attachShadow({mode:'open'});
studioRoot.innerHTML=MARKUP;
function beforeCableStart(){
 if(ota.state==='running'||ota.state==='starting'||studioCableBusy){toast('Another radio operation is active.','bad');return false;}
 studioCableBusy=true;disconnect();return true;
}
function afterCableFinish(){studioCableBusy=false;}
const studioCableApi=(function(document,beforeCableStart,afterCableFinish){
SCRIPT
 return {image:programImage,version:VERSION};
})({getElementById:id=>studioRoot.getElementById(id),createElement:tag=>document.createElement(tag),body:studioRoot},beforeCableStart,afterCableFinish);
$('studioBundled').onclick=async()=>{
 if(ota.state==='running'||ota.state==='starting'||studioCableBusy){toast('Finish the current radio operation first.','bad');return;}
 try{
 const image=studioCableApi.image();
 await updPick({name:'uv32-studio.bin',arrayBuffer:async()=>image.buffer.slice(image.byteOffset,image.byteOffset+image.byteLength)});
 }catch(e){updUI(e.message,true);}
};
'''.replace('MARKUP', js_literal('<style>' + css + '</style>' + markup))
mount = mount.replace('SCRIPT', script).replace('VERSION', json.dumps(version))
link = link.replace('</script>', mount + '\n</script>', 1)
out = root / 'dist' / ('uv32-studio-extended-tx.html' if 'extended-tx' in binary.stem else 'uv32-studio.html')
out.write_text(link, encoding='utf-8')
print(f'Packaged {out.name}: Link + cable flasher, firmware {version}, {out.stat().st_size} bytes')
