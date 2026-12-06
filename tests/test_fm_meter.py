from pathlib import Path
import subprocess,tempfile
s=(Path(__file__).resolve().parents[1]/'src/main.c').read_text(encoding='utf-8')
read=s[s.index('static uint32_t fm_read('):s.index('/* What the factory start-up routine',s.index('static uint32_t fm_read('))]
level=s[s.index('static uint32_t fm_level('):s.index('static void draw_meter(',s.index('static uint32_t fm_level('))]
pre=r"""#include <stdint.h>
#include <assert.h>
#include <stdio.h>
static unsigned up_s,fm_meter_valid,fm_meter_second,fm_meter_value,fm_dev,raw,reads,starts,stops,fail,bytes[4],nb;
#define FM_DEV (fm_dev?0x22u:0x60u)
static void fm_start(void){starts++;}
static void fm_stop(void){stops++;}
static unsigned fm_byte(unsigned b){bytes[nb++]=b;return fail&&nb==fail;}
static unsigned fm_rbyte(unsigned last){reads++;return last?raw&255:raw>>8;}
static unsigned udiv(unsigned a,unsigned b,unsigned *r){*r=a%b;return a/b;}
"""
checks=r"""
int main(void){
for(unsigned dev=0;dev<2;dev++){
 fm_dev=dev;nb=starts=stops=reads=0;raw=0x5678;
 assert(fm_read(11)==raw);assert(starts==2&&stops==1&&reads==2);
 assert(bytes[0]==FM_DEV&&bytes[1]==11&&bytes[2]==(FM_DEV|1));
}
for(unsigned v=0;v<128;v++){
 nb=0;up_s++;raw=v<<9;unsigned got=fm_level();
 assert(got==(v<12?0:v>=60?12:(v-12)/4));unsigned n=reads;
 assert(fm_level()==got&&reads==n);
}
nb=0;raw=20<<9;fm_meter_valid=0;assert(fm_level()==2);
for(unsigned f=1;f<=3;f+=2){nb=0;fail=f;assert(fm_read(11)==0);}fail=0;
puts("FM meter: both bus addresses, byte order, ACK failures, all RSSI levels, caching and tune invalidation pass");
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'fm.c').write_text(pre+read+level+checks,encoding='utf-8')
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror',str(p/'fm.c'),'-o',str(p/'fm')],check=True)
 subprocess.run([str(p/'fm')],check=True)
assert 'fm_meter_valid=0;' in s[s.index('static void fm_tune('):s.index('static void fm_on(')]
assert 'bt_dec(mode == M_FM ? fm_level() : s_level());' in s
