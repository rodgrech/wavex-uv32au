"""Replay back-to-back pages through the actual receive poll and callback."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/pocsag_app.h').read_text(encoding='utf-8')
received=s[s.index('static void poc_received(PocRx *p)'):s.index('#define POC_FIFO_WORDS')]
poll=s[s.index('static void poc_poll(void)'):s.index('/* Read-only diagnostic snapshot')]
preamble=r'''#include <stdint.h>
#include <assert.h>
#include <stdio.h>
struct PocRx;static void poc_received(struct PocRx *p);
#define POC_PAGE_HOOK(p) poc_received(p)
#include "pocsag_rx.h"
#include "pocsag_history.h"
#define POC_FIFO_WORDS 4u
static PocRx poc;static PocHistory poc_history;
static uint32_t poc_entry,poc_hw_sync,poc_words,poc_reverse,poc_ticks,poc_show_setup,poc_redraw,poc_alert_pending,freq=14858750;
static unsigned index_,total,paused,rearmed,draws,ticks;static uint16_t fifo[32];
static void rf_write(unsigned r,unsigned v){if(r==0x59&&!(v&0x1000))paused++;}
static uint32_t rf_read(unsigned r){if(r==0x0C)return index_<total;if(r==0x02)return index_?0x1000:0x1002;if(r==0x5F){assert(index_<total);return fifo[index_++];}return 0;}
static void poc_arm(void){rearmed++;rf_write(0x59,0x1008);}
static void poc_stats(void){}
static void bl_wake(void){}
static void poc_draw(void){draws++;}
static void poc_alert_tick(void){ticks++;}
'''
checks=r'''
static uint32_t encode(uint32_t data){uint32_t v=data<<10,r=v;for(int i=30;i>=10;i--)if(r&(1u<<i))r^=0x769u<<(i-10);v=(v|(r&1023u))<<1;uint32_t p=v;p^=p>>16;p^=p>>8;p^=p>>4;p^=p>>2;p^=p>>1;return v|(p&1);}
static uint32_t rev(unsigned c){uint32_t v=0;for(unsigned i=0;i<7;i++)v=(v<<1)|((c>>i)&1);return v;}
static void pack(uint32_t w){fifo[total++]=(uint16_t)((w>>24)|((w>>8)&0xFF00));fifo[total++]=(uint16_t)(((w>>8)&255)|((w&255)<<8));}
int main(void){
 poc.force_alpha=1;
 for(unsigned n=0;n<7;n++){pack(encode((9u<<2)|3));pack(encode(0x100000u|(rev('A'+n)<<13)|(rev(4)<<6)));}
 for(unsigned n=0;n<7;n++){poc_poll();assert(poc_history.sequence==n+1&&!poc.ready);}
 assert(poc_words==28&&poc.good==14&&!poc.bad&&poc_hw_sync==1);
 assert(!paused&&!rearmed&&ticks==7&&draws==7);

 assert(poc_history.count==6&&poc_history.overwritten==1&&poc_history_after(&poc_history,0)->text[0]=='B');
 assert(poc_history_at(&poc_history,0)->text[0]=='G');
 puts("Receive stream: seven consecutive pages without clear, RX pause or per-page rearm; bounded history and overflow pass");
}
'''
with tempfile.TemporaryDirectory() as td:
 c=Path(td)/'stream.c';out=Path(td)/'stream';c.write_text(preamble+received+poll+checks)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-fsanitize=address,undefined','-I',str(root/'src'),str(c),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
