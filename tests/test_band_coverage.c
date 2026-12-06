#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include "../src/au_policy.h"
int main(void){
 const uint32_t f[]={20000000,22000000,22200000,22500000,26000000,46255000,46256250,46272500,46755000,46756250,46772500};
 for(unsigned i=0;i<sizeof f/sizeof *f;i++){
  unsigned enabled=AU_EXTENDED_TX&&f[i]>=22000000&&f[i]<=26000000;
  assert(au_tx_allowed(f[i],f[i],0,0,0)==enabled);
  assert(au_tx_allowed(f[i],f[i],1,0,0)==enabled);
  assert(!au_tx_allowed(f[i],f[i],1,2,0));
 }
 assert(!au_tx_allowed(46255000,46755000,1,0,0));
 puts("Band audit: optional 220-260 policy, excluded 200 MHz/GMRS and RX-only guards pass.");
}
