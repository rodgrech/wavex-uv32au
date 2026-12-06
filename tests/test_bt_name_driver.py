"""Exercise the actual module rename driver with mocked UART/registers."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/main.c').read_text(encoding='utf-8')
handler=s[s.index('static uint32_t bt_module_rename('):s.index('/* Bluetooth check:',s.index('static uint32_t bt_module_rename('))]
preamble=r'''#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "bt_name.h"
#define GPIOA 0x48000000u
#define GPIOC 0x48000800u
#define IDR 0x10u
#define BSRR 0x18u
#define BRR 0x28u
#define BT_PWR 32u
static uint32_t reg_cr=0xA1,reg_brr=833,port,pa,nvic=1u<<27,nvic_clear,nvic_pending;
#define R32(a) (*((a)==0x40013800u?&reg_cr:(a)==0x4001380Cu?&reg_brr:&port))
#define R16(a) (pa)
#define NVIC_ISER nvic
#define NVIC_ICER nvic_clear
#define NVIC_ICPR nvic_pending
static uint32_t bt_on=1,bt_link,bt_ok=2,bt_bi,u1q_on,pins,calls,kind;
static char bt_name[16]="Cached",module[16]="walkie-talkie",bt_rx[40];
static void bt_pins(uint32_t x){pins=x;}
static uint32_t bt_brr(void){return 9600u+bt_bi;}
static void u1_speed(uint32_t x){reg_brr=x;}
static void delay_ms(uint32_t x){if(kind==2 && x==900)strcpy(module,"old-name");}
static uint32_t streq(const char *a,const char *b){return !strcmp(a,b);}
static uint32_t at_name(char *out){return bt_name_parse(bt_rx,out);}
static void at_cmd(const char *s,uint32_t ms){
 (void)ms;calls++;bt_rx[0]=0;if(kind==1)return;
 if(!strcmp(s,"AT+NAME?\r\n")||!strcmp(s,"AT+NAME\r\n")){snprintf(bt_rx,sizeof bt_rx,"NAME=%s|",module);return;}
 if(!strncmp(s,"AT+NAME=",8)){unsigned n=0;for(const char *p=s+8;*p&&*p!='\r'&&n<15;p++)module[n++]=*p;module[n]=0;}
}
'''
checks=r'''
static void restored(void){assert(reg_cr==0xA1&&reg_brr==833&&pins==0&&nvic==(1u<<27)&&u1q_on==0);}
int main(void){
 bt_on=0;assert(bt_module_rename("TEST")==2&&!calls);bt_on=1;
 bt_link=1;assert(bt_module_rename("TEST")==3&&!calls);bt_link=0;
 pa=1u<<14;assert(bt_module_rename("TEST")==3&&!calls);pa=0;
 assert(bt_module_rename("BAD\nNAME")==1&&!calls);
 assert(bt_module_rename("RFS-MUDGEE")==0);assert(!strcmp(bt_name,"RFS-MUDGEE"));restored();
 kind=1;bt_ok=0;bt_bi=7;unsigned prior=calls;
 assert(bt_module_rename("OTHER")==4&&calls-prior==20&&bt_bi==7);restored();
 kind=2;bt_ok=2;assert(bt_module_rename("NEW-NAME")==5);assert(!strcmp(bt_name,"RFS-MUDGEE"));restored();
 puts("Bluetooth name driver: disconnected guard, readback, persistence failure and UART restoration pass");
}
'''
with tempfile.TemporaryDirectory() as td:
 c=Path(td)/'driver.c';out=Path(td)/'driver';c.write_text(preamble+handler+checks)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'src'),str(c),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
