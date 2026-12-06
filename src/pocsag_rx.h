/* Receive-only, table-free POCSAG framing. No error correction: damaged
 * codewords terminate the current message rather than inventing text. */
#ifndef WAVEX_POCSAG_RX_H
#define WAVEX_POCSAG_RX_H
#include <stdint.h>
#define POC_SYNC 0x7CD215D8u
#define POC_IDLE 0x7A89C197u
#ifndef POC_PAGE_HOOK
#define POC_PAGE_HOOK(p) ((void)0)
#endif
typedef struct PocRx {
    uint32_t word, capcode, acc, syncs, good, bad;
    uint8_t bits, slot, synced, invert, have, function, nbits, len, ready, force_alpha;
    char text[81];
} PocRx;
static uint32_t poc_valid(uint32_t word)
{
    uint32_t parity = word;
    parity ^= parity >> 16; parity ^= parity >> 8;
    parity ^= parity >> 4; parity ^= parity >> 2; parity ^= parity >> 1;
    if (parity & 1u) return 0;
    uint32_t remainder = word >> 1;
    for (int i = 30; i >= 10; i--)
        if (remainder & (1u << i)) remainder ^= 0x769u << (i - 10);
    return !(remainder & 0x3FFu);
}
static void poc_finish(PocRx *p)
{
    if (p->have && (p->len || p->force_alpha == 3u)) { if(p->force_alpha==3u){const char *label="Tone alert";p->len=0;while(*label)p->text[p->len++]=*label++;} p->text[p->len] = 0; p->ready = 1; POC_PAGE_HOOK(p); }
    p->have = 0;
}
static void poc_word(PocRx *p, uint32_t w)
{
    if (!poc_valid(w)) { p->bad++; p->have = 0; return; }
    p->good++;
    if (w == POC_IDLE) { poc_finish(p); return; }
    if (!(w & 0x80000000u)) {
        poc_finish(p);
        /* Do not overwrite an unread message with a new address. */
        if (p->ready) return;
        p->capcode = ((w >> 13) << 3) | (p->slot >> 1);
        p->function = (w >> 11) & 3u;
        p->len = p->nbits = 0; p->acc = 0;
        p->have = 1;
    } else if (p->have && !p->ready) {
        if(p->force_alpha==3u)return;
        uint32_t width = (p->force_alpha==1u || (!p->force_alpha && p->function)) ? 7u : 4u;
        for (int bit = 30; bit >= 11; bit--) {
            p->acc |= ((w >> bit) & 1u) << p->nbits++;
            if (p->nbits == width) {
                uint32_t c = p->acc;
                p->acc = p->nbits = 0;
                if (width == 4u) c = (uint8_t)"0123456789 U -]["[c];
                else {
                    if (c == 3u || c == 4u) { poc_finish(p); return; }
                    if (c < 32u || c > 126u) continue;
                }
                if (p->len < 80u) p->text[p->len++] = (char)c;
            }
        }
    }
}
static void poc_bit(PocRx *p, uint32_t bit)
{
    p->word = (p->word << 1) | (bit & 1u);
    if (!p->synced) {
        if (p->word == POC_SYNC || p->word == ~POC_SYNC) {
            p->invert = p->word != POC_SYNC;
            p->synced = 1; p->bits = p->slot = 0; p->syncs++;
        }
        return;
    }
    if (++p->bits != 32u) return;
    p->bits = 0;
    uint32_t w = p->word ^ (p->invert ? 0xFFFFFFFFu : 0u);
    if (p->slot == 16u) {
        if (w == POC_SYNC) { p->slot = 0; p->syncs++; }
        else { p->synced = 0; poc_finish(p); }
        return;
    }
    poc_word(p, w);
    p->slot++;
}
#endif
