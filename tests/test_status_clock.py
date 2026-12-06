"""Exercise the actual shared clock renderer with valid and missing GPS time."""
from pathlib import Path
import subprocess,tempfile
s=(Path(__file__).resolve().parents[1]/'src/main.c').read_text(encoding='utf-8')
a=s.index('static void status_clock(void)\n{');b=s.index('static void status_top(',a)
code=r'''#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
#define C_BAR 1
#define C_ONBAR 2
static int F_S8,valid;
static char rendered[10];
static void local_time(char *b){strcpy(b,valid?"19:08:11":"-");}
static void lcd_rect(unsigned x,unsigned y,unsigned w,unsigned h,unsigned c){assert(x==180&&y==0&&w==60&&h==22&&c==C_BAR);}
static void text(const int *f,unsigned x,unsigned y,const char *b,unsigned fg,unsigned bg){assert(f==&F_S8&&x==192&&y==2&&fg==C_ONBAR&&bg==C_BAR);strcpy(rendered,b);}
'''+s[a:b]+r'''
int main(void){status_clock();assert(!strcmp(rendered,"--:--"));valid=1;status_clock();assert(!strcmp(rendered,"19:08"));puts("Shared RHS clock: GPS time and no-time placeholder pass");}
'''
assert 'rf_write(0x36, pa_set[txp]);' in s
assert '!au_amateur(freq) || txp' not in s
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'clock.c').write_text(code)
 subprocess.run(['gcc','-Wall','-Wextra','-Werror',str(p/'clock.c'),'-o',str(p/'clock')],check=True)
 subprocess.run([str(p/'clock')],check=True)
