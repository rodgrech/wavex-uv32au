from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/pocsag_app.h').read_text(encoding='utf-8')
body=s[s.index('static void poc_frequency_tune('):s.index('static void poc_bt_config(')]
pre=r"""#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
static uint32_t udiv(uint32_t n,uint32_t d,uint32_t *r){*r=n%d;return n/d;}
static struct {uint32_t good,bad,syncs,have;} poc;
static uint32_t poc_active,poc_frequency=14858750,poc_words,poc_hw_sync,poc_entry,poc_redraw,freq=14652000;
static unsigned tunes,stops;
static void rf_write(unsigned r,unsigned v){assert((r==0x59&&v==0xC008)||(r==0x43&&v==0x3028));if(r==0x59)stops++;}
static void rf_tune(void){tunes++;}
static void poc_reset(void){memset(&poc,0,sizeof poc);poc_words=poc_hw_sync=0;}
"""
checks=r"""
int main(void){
 const char *cfg="149000000";
 assert(poc_configure(cfg,strlen(cfg)));assert(!tunes&&!stops&&freq==14652000&&poc_frequency==14900000);
 poc_active=1;poc.good=26;poc.bad=38;poc.syncs=4;poc_words=512;poc_hw_sync=1;poc.have=1;
 assert(!poc_configure(cfg,strlen(cfg))&&!tunes);
 poc.have=0;assert(poc_configure(cfg,strlen(cfg)));assert(tunes==1&&stops==1&&freq==14900000);
 assert(poc.good==26&&poc.bad==38&&poc.syncs==4&&poc_words==512&&poc_hw_sync==1);
 poc_frequency=14898750;poc_frequency_tune();assert(freq==14898750&&poc.good==26&&poc_words==512);
 assert(!poc_configure("bad",3)&&freq==14898750);
 puts("Pager reconfiguration: no home retune when closed, busy-message rejection, active retune, counter preservation and invalid input pass");
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'test.c').write_text(pre+body+checks)
 subprocess.run(['gcc','-Wall','-Wextra','-Werror','-Wno-unused-function','-I',str(root/'src'),str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
