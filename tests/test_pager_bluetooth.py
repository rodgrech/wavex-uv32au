"""Compile and exercise the real read-only Bluetooth pager snapshot."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/pocsag_app.h').read_text()
handler=s[s.index('static void poc_bt_status(void)'):]
preamble=r'''#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "pocsag_rx.h"
#include "pocsag_history.h"
static PocHistory poc_history;
static uint32_t poc_session=99;
static PocRx poc;
static uint32_t bt_link=1,u1q_on=1,u1q_w,u1q_r,poc_active=1,freq=14858750,poc_rate,poc_hw_sync=1,poc_words=50796;
static char output[300];static unsigned len;
static void put(uint32_t c){assert(len<sizeof output-1);output[len++]=(char)c;output[len]=0;}
static void bt_dec(uint32_t v){char b[12];snprintf(b,sizeof b,"%u",v);for(char *p=b;*p;p++)put(*p);}
static void eol(void){put(13);put(10);}
static void puts_(const char *s){while(*s)put((uint8_t)*s++);}
'''
checks=r'''
int main(void){
 poc.good=16;poc.bad=16;poc.capcode=1000007;
 PocRx before=poc;poc_bt_status();
 assert(!strcmp(output,"P;1;148587500;512;1;50796;16;16;0;0;0;1000007;0;\r\n"));
 assert(!memcmp(&poc,&before,sizeof poc));
 len=0;output[0]=0;u1q_w=32;poc_bt_status();assert(!len);
 u1q_w=0;bt_link=0;poc_bt_status();assert(!len);
 bt_link=1;poc.ready=1;poc.len=80;memset(poc.text,'A',80);poc_bt_status();assert(len<224);
 len=0;output[0]=0;poc_rate=1;poc.len=3;memcpy(poc.text,"A;B",3);poc_bt_status();assert(strstr(output,";1200;")&&strstr(output,";1;A;B\r\n"));
 len=0;output[0]=0;
 poc_history_add(&poc_history,1000001,148587500,"FIRST; PAGE",11);
 poc_history_add(&poc_history,42,148987500,"SECOND",6);
 PocHistory held=poc_history;poc_bt_history(0);
 assert(!strcmp(output,"H;99;1;2;2;0\r\nM;99;1;148587500;1000001;FIRST; PAGE\r\n"));
 assert(!memcmp(&held,&poc_history,sizeof held));
 len=0;output[0]=0;poc_bt_history(1);assert(strstr(output,"M;99;2;148987500;42;SECOND"));
 len=0;output[0]=0;poc_bt_history(2);assert(!strstr(output,"M;"));
 len=0;output[0]=0;u1q_w=32;poc_bt_history(0);assert(!len);
 puts("Bluetooth pager: read-only snapshot, queue guard, bounded message and baud pass");
}
'''
# C strings use actual C escapes, not doubled escapes from the Python raw literal.
checks=checks.replace('\\\\r','\\r').replace('\\\\n','\\n')
with tempfile.TemporaryDirectory() as td:
 c=Path(td)/'bt.c';out=Path(td)/'bt'
 c.write_text(preamble+handler+checks)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-fsanitize=address,undefined','-I',str(root/'src'),str(c),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
