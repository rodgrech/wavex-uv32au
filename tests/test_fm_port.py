from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/main.c').read_text(encoding='utf-8')
on=s[s.index('static void fm_on(void)'):s.index('static void fm_off(void)')]
commit=s[s.index('static void set_commit(void)'):s.index('/* Called once a second: save')]
pre=r'''#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#define GPIOA 0u
#define BRR 0u
#define FM_SEL 1u
#define FM_REG2 0xC061u
#define SET_WORDS 16u
static uint32_t gpio;
#define R32(x) gpio
static uint8_t fm_dev,fm_nak;
static const uint16_t fm_init_seq[]={0x05,0x00EF,0x07,0x0202};
static unsigned legacy,writes,tunes,arms,saves;
static uint32_t txing,ptt,poc_active;
static uint16_t set_saved[SET_WORDS],current[SET_WORDS];
static void squelch(unsigned n){(void)n;}
static void rf_write(unsigned r,unsigned v){assert(r==0x30&&!v);}
static void delay_ms(unsigned n){(void)n;}
static void fm_write(unsigned r,unsigned v){(void)r;(void)v;if(!writes)assert(!fm_dev);else assert(fm_dev==legacy);fm_nak=legacy&&!fm_dev;writes++;}
static void fm_tune(void){tunes++;}
static void fm_watch_arm(void){arms++;}
static void set_pack(uint16_t *w){memcpy(w,current,sizeof current);}
static void set_save(void){saves++;memcpy(set_saved,current,sizeof current);}
'''
checks=r'''
int main(void){
 for(unsigned i=0;i<2;i++){legacy=i;writes=0;fm_dev=1;fm_on();assert(fm_dev==legacy&&!fm_nak);assert(writes==4u+legacy);}
 assert(tunes==2&&arms==2);
 set_commit();assert(!saves);current[3]=7;set_commit();assert(saves==1);set_commit();assert(saves==1);
 current[3]=8;txing=1;set_commit();assert(saves==1);txing=0;poc_active=1;set_commit();assert(saves==1);poc_active=0;ptt=1;set_commit();assert(saves==1);ptt=0;set_commit();assert(saves==2);
 puts("FM and settings: modern/legacy address fallback, tune/watch setup, changed-only menu saves and TX/pager flash-write guards pass");
}
'''
assert 'else if (k == K_BACK) {set_commit();home_draw();}' in s
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'fm.c').write_text(pre+on+commit+checks)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror',str(p/'fm.c'),'-o',str(p/'fm')],check=True)
 subprocess.run([str(p/'fm')],check=True)
