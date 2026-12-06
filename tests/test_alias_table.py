from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s='#include <stdint.h>\n#include <assert.h>\n#include <string.h>\n#include "pocsag_aliases.h"\nint main(void){assert(!strcmp(poc_alias(1000001),"Unknown capcode"));assert(!strcmp(poc_agency(1000001),""));return 0;}\n'
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'t.c').write_text(s)
 subprocess.run(['gcc','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(p/'t.c'),'-o',str(p/'t')],check=True)
 subprocess.run([str(p/'t')],check=True)
print('Public alias table: empty, unknown aliases retained')
