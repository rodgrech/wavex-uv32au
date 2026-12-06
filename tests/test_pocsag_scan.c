#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
static uint32_t udiv(uint32_t n,uint32_t d,uint32_t *r){*r=n%d;return n/d;}
#include "../src/pocsag_scan.h"
int main(void){
 PocScan s={0};for(unsigned i=0;i<5000;i++)assert(!poc_scan_step(&s,0));
 s.enabled=1;for(unsigned i=0;i<1249;i++)assert(!poc_scan_step(&s,0));assert(poc_scan_step(&s,0)&&s.index==1);
 assert(!poc_scan_step(&s,1));for(unsigned i=0;i<1499;i++)assert(!poc_scan_step(&s,0));
 assert(!poc_scan_step(&s,1));for(unsigned i=0;i<1500;i++)assert(!poc_scan_step(&s,0));assert(poc_scan_step(&s,0)&&!s.index);
 for(unsigned i=0;i<10000;i++)assert(!poc_scan_step(&s,1));
 uint32_t a=0,b=0,on=0;const char *ok="148587500,148987500,1";
 assert(poc_scan_parse(ok,(uint32_t)strlen(ok),&a,&b,&on)&&a==14858750&&b==14898750&&on==1);
 const char *bad[]={"148587500,148587500,1","148587501,148987500,1","120000000,148987500,1","9999999999,148987500,1","148587500,148987500,2","148587500,148987500,1x","148587500,,1","-148587500,148987500,1"};
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){a=7;b=8;on=9;assert(!poc_scan_parse(bad[i],strlen(bad[i]),&a,&b,&on));assert(a==7&&b==8&&on==9);}
 puts("POCSAG scan: single-mode no hops, alternating dwell, activity hold/retrigger, recovery after silence and strict two-frequency validation pass");
}
