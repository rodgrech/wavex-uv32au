#include <stdint.h>
#include <assert.h>
#include <stdio.h>
static uint32_t ap_call,ap_ssid;
static uint32_t ap_pack(const char *c){uint32_t v=0;for(unsigned i=0;i<6;i++)v=v*37+(c[i]>='A'&&c[i]<='Z'?c[i]-'A'+11:c[i]>='0'&&c[i]<='9'?c[i]-'0'+1:0);return v;}
#include "../src/bt_identity.h"
int main(void){assert(bt_identity("VK2ABC,7",8));assert(ap_call==ap_pack("VK2ABC")&&ap_ssid==7);uint32_t saved=ap_call;
const char *bad[]={"VK2ABCDE,7","VK2ABC,16","VK2ABC,-1","VK2ABC,","VK2ABC,007","VK2ABC,7x",",7","vk2abc,7"};
for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){unsigned n=0;while(bad[i][n])n++;assert(!bt_identity(bad[i],n));assert(ap_call==saved&&ap_ssid==7);}
assert(bt_identity("VK2ABC,15",9)&&ap_ssid==15);puts("Bluetooth identity: callsign/SSID round trip and invalid input leaves settings unchanged");}
