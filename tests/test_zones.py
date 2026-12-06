"""Exercise real channel-zone selection, numbering and stepping logic."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/main.c').read_text(encoding='utf-8')
helpers=s[s.index('static uint32_t channel_zone('):s.index('static uint32_t receive_mode(')]
keys=s[s.index('#define K_BACK'):s.index('/* ---- repeater offset screen')]
drawfreq=s[s.index('static void draw_freq('):s.index('static void of_short(')]
bump=s[s.index('static void bump('):s.index('static void move(',s.index('static void bump('))]
dispatch=s[s.index('            } else if(mode!=M_FM) {',s.index('if (knob_turned && !txing')):s.index('\n        if ((tick & 7u)',s.index('if (knob_turned && !txing'))]
dispatch=dispatch[dispatch.index('else if')+5:].strip()
# Strip the outer rotary block's closing brace; keep the complete if/else.
dispatch=dispatch[:dispatch.rfind('}')].rstrip()
dispatch='static void dispatch_home_knob(int32_t n){'+dispatch+'}\n'
preamble=r'''#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "chans.h"
static Chan memories[CH_MAX];
#define chans memories
#define NCHAN (chtab_.n)
static uint32_t zone,ch,scanning,scan_back,dual,mode,before_fm,in_menu,entry,nentry,step_i,freq,fm;
static const uint32_t steps[]={1250};
enum {M_CH,M_VFO,M_FM,SCR_ZONES};
static int F_MED,F_S8;
#define C_TEXT 1
#define C_BG 2
#define C_DIM 3
#define C_SELR 4
#define C_TILE 5
#define C_ACCENT 6
#define Y_FREQ 38
static unsigned mhz_calls;static char last_text[64];
static uint32_t udiv(uint32_t n,uint32_t d,uint32_t *r){*r=n%d;return n/d;}
static char ln[64];
static void lcd_clear(void){}
static void tool_bar(const char *s){lcd_clear();(void)s;}
static void text_c(const void *f,...){(void)f;}
static void text(const void *f,uint32_t x,uint32_t y,const char *s,uint32_t fg,uint32_t bg){(void)f;(void)x;(void)y;(void)fg;(void)bg;if(!strcmp(s,"MHz"))mhz_calls++;else{strncpy(last_text,s,sizeof last_text-1);}}
static void lcd_rect(unsigned a,...){(void)a;}
static void ln_clear(unsigned a){(void)a;}
static void ln_str(unsigned a,...){(void)a;}
static void ln_num(unsigned a,...){(void)a;}
static void home_draw(void){in_menu=0;}
static void set_mode(unsigned m){mode=m;freq=chans[ch].f;}
static void retune(void){freq=chans[ch].f;}
static void draw_status(void){}
static void move(uint32_t up);
'''
checks=r'''
int main(void){
 memcpy(memories,chtab_.c,sizeof memories);
 for(unsigned z=0;z<ZONE_COUNT;z++){
  unsigned count=zone_count(z);assert(count);ch=NCHAN;scanning=scan_back=dual=1;
  assert(zone_select(z)&&zone==z&&zone_has(ch)&&zone_position(ch)==1);
  assert(!scanning&&!scan_back&&!dual);
  for(unsigned n=1;n<=count;n++){unsigned i=zone_index(n);assert(i<NCHAN&&zone_has(i)&&zone_position(i)==n);}
  assert(zone_index(0)==NCHAN&&zone_index(count+1)==NCHAN);
  mode=M_CH;ch=zone_index(1);bump(0);assert(zone_position(ch)==count);bump(1);assert(zone_position(ch)==1);
  scanning=1;for(unsigned n=0;n<count;n++){bump(1);assert(zone_has(ch)&&!(chans[ch].flags&CH_SKIP));}
  printf("Zone %s: %u channels, numbering and scan/step wrap pass\n",zone_names[z],count);
 }
 in_menu=0;mode=M_CH;nentry=0;zone=2;draw_freq();assert(!strcmp(last_text,"RFS")&&!mhz_calls);
 nentry=1;entry=0;draw_freq();assert(!mhz_calls);
 nentry=0;mode=M_VFO;draw_freq();assert(mhz_calls==1);
 assert(zone_select(1));ch=zone_index(5);mode=M_CH;dispatch_home_knob(1);
 assert(zone==2&&zone_position(ch)==1&&freq==chans[ch].f);
 dispatch_home_knob(-1);assert(zone==1&&zone_position(ch)==1);
 mode=M_VFO;dispatch_home_knob(1);assert(mode==M_CH&&zone==2&&before_fm==M_CH);
 assert(zone_count(2)==5);assert(zone_select(2));ch=zone_index(5);assert(zone_select(2)&&zone_position(ch)==5);
 zones_open();assert(in_menu==SCR_ZONES);zones_key(K_DOWN);assert(zone_pick==3&&zone==2);
 zones_key(K_BACK);assert(!in_menu&&zone==2);zones_open();zones_key(12);assert(zone==0&&mode==M_CH&&!in_menu);
 zone=0;zone_rotate(1);assert(zone==1);zone_rotate(0);assert(zone==0);zone_rotate(0);assert(zone==5);
 for(unsigned i=0;i<ZONE_COUNT;i++){zone_rotate(1);}
 assert(zone==5);
 unsigned oldzone=zone,oldch=ch;assert(!zone_select(ZONE_COUNT)&&zone==oldzone&&ch==oldch);
 for(unsigned i=0;i<NCHAN;i++)if(channel_zone(i)==2)memories[i].f=0;
 assert(!zone_select(2)&&zone==oldzone&&ch==oldch);
 zone=1;zone_rotate(1);assert(zone==3);zone_rotate(0);assert(zone==1);
 puts("Zone selector: preserve channel, cancel, numeric selection, invalid/empty zones pass");
}
'''
with tempfile.TemporaryDirectory() as td:
 c=Path(td)/'zones.c';out=Path(td)/'zones'
 c.write_text(preamble+helpers+keys+bump+drawfreq+'\n#include "zones_app.h"\nstatic void move(uint32_t up){bump(up);retune();}\n'+dispatch+checks)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-const-variable','-fsanitize=address,undefined','-I',str(root/'src'),str(c),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
