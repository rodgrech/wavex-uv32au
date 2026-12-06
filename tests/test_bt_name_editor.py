"""Exercise the actual radio name editor with mocked screen and module."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/main.c').read_text(encoding='utf-8')
keys=s[s.index('#define K_BACK'):s.index('/* ---- repeater offset screen')]
preamble=r'''#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "bt_name.h"
static unsigned bt_editing,applies;
static char bt_name[16]="OLD";
static int F_MED,F_S8;
#define C_TEXT 1
#define C_BG 2
#define C_CYAN 3
#define C_DIM 4
#define C_ORNG 5
static void lcd_clear(void){}
static void text_c(const void *f,...){(void)f;}
static void bt_page_draw(void){}
static uint32_t bt_module_rename(const char *s){applies++;if(!bt_name_valid(s))return 1;strcpy(bt_name,s);return 0;}
static const char t_taps[10][8]={" 0","-_1","ABC2","DEF3","GHI4","JKL5","MNO6","PQRS7","TUV8","WXYZ9"};
#include "bt_name_setup.h"
'''
checks=r'''
int main(void){
 bt_name_editor_open();assert(bt_editing&&!strcmp(bt_edit_name,"OLD"));
 for(unsigned i=0;i<3;i++){bt_name_editor_key(K_STAR);}
 bt_name_editor_key(8);bt_name_editor_key(8);bt_name_editor_key(8);assert(!strcmp(bt_edit_name,"C"));
 bt_name_editor_key(K_HASH);bt_name_editor_key(8);assert(!strcmp(bt_edit_name,"CA"));
 bt_name_editor_key(K_OK);assert(applies==1&&!strcmp(bt_name,"CA")&&strstr(bt_edit_note,"verified"));
 for(unsigned i=0;i<20;i++){bt_name_editor_key(K_HASH);bt_name_editor_key(8);}
 assert(strlen(bt_edit_name)==15);
 bt_name_editor_key(K_BACK);assert(!bt_editing&&!strcmp(bt_name,"CA"));
 bt_name_editor_open();for(unsigned i=0;i<15;i++){bt_name_editor_key(K_STAR);}
 bt_name_editor_key(K_OK);assert(!strcmp(bt_name,"CA")&&strstr(bt_edit_note,"1-15"));
 puts("Bluetooth name editor: multitap, next-character, deletion, bounds, cancel and apply pass");
}
'''
# Insert the radio key constants before the editor include.
preamble=preamble.replace('#include "bt_name_setup.h"',keys+'\n#include "bt_name_setup.h"')
with tempfile.TemporaryDirectory() as td:
 c=Path(td)/'editor.c';out=Path(td)/'editor';c.write_text(preamble+checks)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-fsanitize=address,undefined','-I',str(root/'src'),str(c),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
