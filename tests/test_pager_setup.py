"""Exercise the actual pager key handler with mocked radio/UI calls."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/pocsag_app.h').read_text()
handler=s[s.index('static void poc_key('):s.index('static void poc_poll(')]
main=(root/'src/main.c').read_text()
keys=main[main.index('#define K_BACK'):main.index('/* ---- repeater offset screen')]
preamble=r'''#include <stdint.h>
#include <assert.h>
#include <stdio.h>
static uint32_t poc_entry,poc_frequency,freq=14858750u,poc_rate,poc_invert,poc_reverse;
static unsigned resets,tunes,closes;
static unsigned poc_show_setup=1,poc_redraw;
static struct {unsigned view,count;} poc_history;
static uint32_t udiv(uint32_t n,uint32_t d,uint32_t *r){*r=n%d;return n/d;}
static void rf_write(unsigned a,unsigned b){(void)a;(void)b;}
static void rf_tune(void){tunes++;}
static void poc_draw(void){}
static void poc_reset(void){resets++;}
static void poc_close(void){closes++;}
static void home_draw(void){}
'''
checks=r'''
static void digits(const char *s){for(;*s;s++){for(unsigned k=0;k<20;k++)if(digit_of[k]==(unsigned)(*s-'0')){poc_key(k);break;}}}
int main(void){
 digits("0");assert(!poc_entry&&!resets);
 digits("148987500");assert(poc_entry==148987500u&&freq==14858750u&&!tunes);
 poc_key(K_OK);assert(freq==14898750u&&poc_frequency==freq&&!poc_entry&&tunes==1);
 digits("9999999999");assert(poc_entry==999999999u);poc_key(K_OK);assert(poc_entry&&tunes==1);
 for(unsigned i=0;i<9;i++){poc_key(K_BACK);}
 assert(!poc_entry&&!closes);
 digits("136000000");poc_key(K_OK);assert(freq==13600000u);
 digits("480000000");poc_key(K_OK);assert(freq==48000000u);
 poc_key(K_UP);assert(poc_rate==1);poc_key(K_UP);assert(poc_rate==2);poc_key(K_UP);assert(!poc_rate);
 poc_key(K_DOWN);assert(poc_rate==2);poc_key(K_STAR);assert(poc_invert==1);poc_key(K_HASH);assert(poc_reverse==1);
 unsigned kept=resets;poc_history.count=3;poc_history.view=0;
 poc_key(K_P1);assert(poc_history.view==1&&!poc_show_setup&&resets==kept);
 poc_key(K_P2);assert(!poc_history.view&&resets==kept);
 poc_key(K_OK);assert(poc_show_setup&&resets==kept);
 poc_key(K_BACK);assert(closes==1);puts("Pager setup: frequency entry, bounds, deletion, apply and baud controls pass");
}
'''
with tempfile.TemporaryDirectory() as td:
 c=Path(td)/'setup.c';out=Path(td)/'setup'
 c.write_text(preamble+keys+handler+checks)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(c),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
