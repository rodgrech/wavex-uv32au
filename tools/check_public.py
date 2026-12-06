"""Run public-source regressions; no personal profiles are required."""
from pathlib import Path
import subprocess,tempfile,sys
root=Path(__file__).resolve().parents[1]
def run(args):subprocess.run(args,cwd=root,check=True)
for p in sorted((root/'tests').glob('test_*.py')):run([sys.executable,str(p)])
with tempfile.TemporaryDirectory() as td:
 for p in sorted((root/'tests').glob('test_*.c')):
  for service in ([0,1] if p.stem=='test_au_policy' else [0]):
   out=str(Path(td)/p.stem)
   run(['gcc','-Wall','-Wextra','-Werror','-DAU_SERVICE_TX='+str(service),str(p),'-o',out]);run([out])
 for ext in [0,1]:
  out=str(Path(td)/'extended')
  run(['gcc','-Wall','-Wextra','-Werror','-DAU_SERVICE_TX=1','-DAU_EXTENDED_TX='+str(ext),'tests/test_extended_tx.c','-o',out]);run([out])
binary='dist/wavex-au-6.10.1-public-example-pocsag.bin'
for p in sorted((root/'tests').glob('test_*.cjs')):
 args=['node',str(p)]
 if p.stem in ['test_studio','test_importer','test_link_satellite']:args.append(binary)
 if p.stem=='test_bt_update_file':args.append(binary[:-4])
 run(args)
print('Public validation suite passed')
