/* AU policy uses the firmware's 10 Hz units. Service TX is a bench-test build
 * option: channel permissions do not establish calibrated RF performance. */
#ifndef AU_POLICY_H
#define AU_POLICY_H
#include <stdint.h>
#ifndef AU_SERVICE_TX
#define AU_SERVICE_TX 0
#endif
#ifndef AU_EXTENDED_TX
#define AU_EXTENDED_TX AU_SERVICE_TX
#endif
#include "au_services.h"

static uint32_t au_amateur(uint32_t f)
{
    return (f >= 14400000u && f < 14800000u) || (f >= 43000000u && f < 45000000u);
}
/* Cortex-M0 has no divide instruction or linked C runtime. Inputs here are
 * at most 98750 (the width of the CB band, in 10 Hz units). */
static uint32_t au_cb_grid(uint32_t offset)
{
    for (uint32_t divisor = 1250u << 6; divisor >= 1250u; divisor >>= 1)
        if (offset >= divisor)
            offset -= divisor;
    return offset == 0;
}
static uint32_t au_cb_voice(uint32_t f)
{
    if (f < 47642500u || f > 47741250u || !au_cb_grid(f - 47642500u))
        return 0;
    return f != 47695000u && f != 47697500u &&
           f != 47693750u && f != 47696250u && f != 47698750u;
}
static uint32_t au_cb_output(uint32_t f)
{
    return f >= 47642500u && f <= 47661250u && au_cb_grid(f - 47642500u);
}
static uint32_t au_pair(uint32_t rx, uint32_t tx)
{
    if (au_cb_voice(rx))
        return au_cb_voice(tx) && (rx == tx || (au_cb_output(rx) && tx == rx + 75000u));
    if(!rx || !tx)return 0;
    for (uint32_t i = 0; i < sizeof au_service_pairs / sizeof au_service_pairs[0]; i++)
        if (rx == au_service_pairs[i][0] && tx == au_service_pairs[i][1])
            return 1;
    return 0;
}
static uint32_t au_tx_allowed(uint32_t rx, uint32_t tx, uint32_t channel,
                              uint32_t flags, uint32_t am)
{
    if ((flags & 2u) || am || (rx >= 10800000u && rx < 13700000u))
        return 0;
#if AU_EXTENDED_TX
    if(rx>=22000000u&&rx<=26000000u&&tx>=22000000u&&tx<=26000000u)return 1;
    if(rx==tx) {
        static const uint32_t murs[]={15182000u,15188000u,15194000u,15457000u,15460000u};
        for(uint32_t i=0;i<5u;i++)if(tx==murs[i])return 1;
    }
#endif
    if (au_amateur(rx) && au_amateur(tx))
        return (rx < 30000000u) == (tx < 30000000u);
    return AU_SERVICE_TX && channel && au_pair(rx, tx);
}
#endif
