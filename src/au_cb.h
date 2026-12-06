/* Australian UHF CB voice channels. Frequencies use WaveX 10 Hz units. */
#ifndef WX_AU_CB_H
#define WX_AU_CB_H
#include <stdint.h>

static inline uint32_t au_cb_band(uint32_t f)
{
    return f >= 47642500u && f <= 47741250u;
}

static inline uint32_t au_cb_emergency(uint32_t f)
{
    return f == 47652500u || f == 47727500u;
}

static inline uint32_t au_cb_voice_channel(uint32_t f)
{
    if (!au_cb_band(f))
        return 0;
    /* 1250 = 2 * 625. Subtract the powers of two of the grid step
       to avoid linking integer division on Cortex-M0. */
    uint32_t offset = f - 47642500u;
    for (uint32_t step = 1250u << 6; step >= 1250u; step >>= 1)
        if (offset >= step)
            offset -= step;
    if (offset)
        return 0;
    /* Telemetry and unassigned channels are outside this option. */
    return f != 47695000u && f != 47697500u &&
           f != 47693750u && f != 47696250u && f != 47698750u;
}

static inline uint32_t au_cb_voice_pair(uint32_t rx, uint32_t tx)
{
    return au_cb_voice_channel(rx) && au_cb_voice_channel(tx) &&
           (rx == tx || (rx <= 47661250u && tx == rx + 75000u));
}
#endif
