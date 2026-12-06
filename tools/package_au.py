"""Package a locally built AU binary into a separate offline flasher."""
import base64
import binascii
import json
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
binary = Path(sys.argv[1])
data = binary.read_bytes()
assert 4096 <= len(data) <= 122880
assert data.count(b'CHA2') == 1, 'Not an AU channel-table image'
program = dict(b64=base64.b64encode(data).decode(), len=len(data), crc=binascii.crc_hqx(data, 0))
page = (root / 'index.html').read_text(encoding='utf-8')
page, n = re.subn(r'const PROGRAM = \{.*?\};', 'const PROGRAM = '+json.dumps(program)+';', page, count=1, flags=re.S)
assert n == 1
out = binary.with_suffix('.html')
variant = 'BENCH SERVICE TX - uncalibrated' if 'bench' in binary.stem else 'SERVICE RX ONLY'
if 'extended-tx' in binary.stem:
    variant += ' / MURS + 220-260 MHz TX TEST'
if 'pocsag' in binary.stem:
    variant += ' / POCSAG RX EXPERIMENT'
match = re.search(rb'UV32 fw ([0-9.]+)', data)
version = match.group(1).decode() if match else 'development'
if 'r7-pager-history' in binary.stem:
    variant += ' / R7 STYLE / 6-PAGE HISTORY'
page = page.replace('WaveX AU 6.8 development build for the UV-32', f'WaveX AU {version}: '+variant)
page = re.sub(r'<title>.*?</title>', f'<title>WaveX AU {version} - {variant}</title>', page, count=1)
out.write_text(page, encoding='utf-8')
print(f'Packaged {out.name}: {len(data)} bytes; CRC16 {program["crc"]:04X}')
if '--studio' in sys.argv[2:]:
    import subprocess
    subprocess.run([sys.executable, str(root / 'tools/package_studio.py'), str(binary.resolve())], check=True)
