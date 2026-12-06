#include <stdint.h>
#include <assert.h>
#include <stdio.h>
static uint16_t regs[128];static unsigned writes,mask;
static uint32_t rf_read(uint32_t r){assert(r<128);return regs[r];}
static void rf_write(uint32_t r,uint32_t v){assert(r==0x31||r==0x50||r==0x40||r==0x7D);regs[r]=(uint16_t)v;writes++;mask|=r==0x31?1:r==0x50?2:r==0x40?4:8;}
#include "../src/tx_audio.h"
int main(void){
 assert(mic_gain==0);mic_gain=18;
 for(unsigned initial=0;initial<65536;initial+=17){
  for(unsigned gain=0;gain<32;gain++){
   mic_gain=gain;regs[0x31]=regs[0x50]=regs[0x40]=regs[0x7D]=(uint16_t)initial;writes=mask=0;
   tx_audio_prepare();assert(writes==4&&mask==15);
   assert(regs[0x31]==(initial&0xFFF4));assert(regs[0x50]==(initial&0x7FFF));
   assert(regs[0x40]==(initial|0x1000));assert((regs[0x40]&0xFFF)==(initial&0xFFF));
   assert(regs[0x7D]==((initial&0xFFE0)|gain));
  }
 }
 assert(mic_gain_set("0",1)&&mic_gain==0);assert(mic_gain_set("31",2)&&mic_gain==31);
 const char *bad[]={"32","99","-1","1x","123",""};
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){unsigned n=0;while(bad[i][n])n++;assert(!mic_gain_set(bad[i],n));assert(mic_gain==31);}
 puts("Voice TX audio: unmute, scrambler/compander clear, deviation enable, preserved tuning/unrelated bits, 32 gain levels and invalid command rejection pass");
}
