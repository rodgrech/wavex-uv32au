#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include "../src/au_policy.h"
int main(void){
 const uint32_t murs[]={15182000,15188000,15194000,15457000,15460000};
 for(unsigned i=0;i<5;i++){
  for(unsigned ch=0;ch<2;ch++)assert(au_tx_allowed(murs[i],murs[i],ch,0,0)==AU_EXTENDED_TX);
  assert(!au_tx_allowed(murs[i],murs[i],1,2,0));assert(!au_tx_allowed(murs[i],murs[i],1,0,1));
  assert(!au_tx_allowed(murs[i],murs[i]+1,1,0,0));
 }
 assert(au_tx_allowed(22000000,22000000,0,0,0)==AU_EXTENDED_TX);
 assert(au_tx_allowed(26000000,26000000,1,0,0)==AU_EXTENDED_TX);
 assert(au_tx_allowed(22200000,22300000,1,0,0)==AU_EXTENDED_TX);
 assert(!au_tx_allowed(21999999,22000000,1,0,0));assert(!au_tx_allowed(26000001,26000000,1,0,0));
 assert(!au_tx_allowed(22200000,14652000,1,0,0));assert(!au_tx_allowed(14652000,22200000,1,0,0));
 assert(!au_tx_allowed(22200000,22200000,1,2,0));assert(!au_tx_allowed(22200000,22200000,1,0,1));
 assert(!au_tx_allowed(20000000,20000000,1,0,0));assert(!au_tx_allowed(15100000,15100000,1,0,0));
 assert(!au_tx_allowed(46256250,46256250,1,0,0));assert(!au_tx_allowed(12150000,12150000,1,0,0));
 printf("Extended TX option %u: exact MURS channels, 220-260 edges/offsets, RX-only and excluded-band guards pass\n",AU_EXTENDED_TX);
}
