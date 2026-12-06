#include <assert.h>
#include "../src/au_policy.h"
int main(void)
{
    assert(au_tx_allowed(14670000,14610000,1,0,0));
    assert(!au_tx_allowed(42999999,42999999,1,0,0));
    assert(!au_tx_allowed(45000000,45000000,1,0,0));
    assert(!au_tx_allowed(14670000,43300000,1,0,0));
    assert(!au_tx_allowed(14670000,14610000,1,2,0));
    assert(!au_tx_allowed(12150000,14610000,1,0,0));
    assert(!au_tx_allowed(14670000,14610000,1,0,1));
    assert(!au_tx_allowed(46256250,46256250,1,0,0)); /* GMRS removed */
    assert(!au_tx_allowed(47642500,47642500,0,0,0)); /* no service VFO TX */
    assert(!au_tx_allowed(47695000,47695000,1,0,0)); /* data */
    assert(!au_tx_allowed(47693750,47693750,1,0,0)); /* reserved */
    assert(!au_tx_allowed(47642501,47642501,1,0,0)); /* off grid */
    assert(!au_tx_allowed(47642500,14652000,1,0,0)); /* offset escape */
    assert(!au_tx_allowed(15652500,15652500,1,0,0)); /* DSC */
    assert(!au_tx_allowed(16165000,16165000,1,0,0)); /* coast frequency */
    assert(au_tx_allowed(47642500,47717500,1,0,0) == AU_SERVICE_TX);
    assert(!au_tx_allowed(16115000,16115000,1,0,0));
    assert(!au_tx_allowed(16165000,15705000,1,0,0));
    /* Every 12.5 kHz slot: no data/reserved or incorrect offset is accepted. */
    for (uint32_t f=47642500;f<=47741250;f+=1250) {
        assert(au_tx_allowed(f,f,1,0,0) == (AU_SERVICE_TX && au_cb_voice(f)));
        assert(!au_tx_allowed(f,f+1,1,0,0));
    }
    for (unsigned i=0;i<sizeof au_service_pairs/sizeof au_service_pairs[0];i++) {
        uint32_t rx=au_service_pairs[i][0], tx=au_service_pairs[i][1];
        if(!rx || !tx)continue;
        assert(au_tx_allowed(rx,tx,1,0,0) == AU_SERVICE_TX);
        assert(!au_tx_allowed(rx,tx,0,0,0));
        assert(!au_tx_allowed(rx,tx,1,2,0));
        assert(!au_tx_allowed(rx,tx+1,1,0,0));
    }
    return 0;
}
