"""Build supported flag combinations in temporary directories, preserving artifacts."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
for service,pager in [(0,0),(0,1),(1,0),(1,1)]:
 with tempfile.TemporaryDirectory(prefix='uv32-build-') as td:
  p=Path(td)
  for f in (root/'src').iterdir():
   if f.is_file() and f.suffix in ['.h','.c','.S','.ld','.sh']:shutil.copy2(f,p/f.name)
  env=os.environ.copy();env.update(AU_SERVICE_TX=str(service),AU_POCSAG_RX=str(pager));env.pop('AU_EXTENDED_TX',None)
  subprocess.run(['sh','build.sh'],cwd=p,env=env,check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  print(f'Build matrix service={service},pager={pager}: {(p/"wavex-uv32.bin").stat().st_size} bytes',flush=True)
