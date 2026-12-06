/* Adapted from WaveX 8.4c release source; GPL-3.0. Fixed factory-derived
 * thresholds, not a claim of per-unit calibration. */
static uint32_t sq_classic,sq_op;
static uint32_t sq_fth(uint32_t f, uint32_t *r4f, uint32_t *cl)    /* factory "open" reading for f at the level set */
{
    static const struct { uint16_t below; uint8_t corr, nz; } t[] = {      /* MHz, correction (255: fixed), noise set */
        { 130, 255, 0 }, { 150, 10, 1 }, { 155, 8, 1 }, { 165, 6, 1 }, { 170, 4, 1 }, { 180, 2, 1 }, { 200, 255, 0 },
        { 225, 8, 1 }, { 230, 10, 1 }, { 245, 12, 1 }, { 250, 16, 1 }, { 255, 18, 1 }, { 265, 20, 1 }, { 300, 0, 1 },
        { 350, 0, 0 }, { 355, 37, 0 }, { 360, 36, 0 }, { 365, 35, 0 }, { 400, 34, 0 }, { 450, 30, 2 }, { 460, 28, 2 },
        { 470, 26, 2 }, { 0xFFFF, 25, 2 }
    };
    uint32_t r, mhz = udiv(f, 100000, &r), i = 0;
    while (mhz >= t[i].below)
        i++;
    if (cl)
        *cl = t[i].corr == 255u ? 3u : 1u;         /* how far below "open" the chip's "close" sits */
    if (r4f)
        *r4f = t[i].nz == 0 ? 0x2F2Eu : t[i].nz == 1u ? 0x2827u : 0x2928u;
    return t[i].corr == 255u ? 0x72u : 0x73u + (sql ? sql : 1u) - t[i].corr;
}
static void sq_set(uint32_t f)                     /* the chip's squelch registers for f */
{
    uint32_t r4f = 0x2F2Eu, d = 0;
    if (sq_classic) {                                 /* Classic: the chip's own squelch is not used; as up to 7.2 */
        rf_write(0x78, 0x5046);
        rf_write(0x4F, 0x2F2E);
        return;
    }
    sq_op = sq_fth(f, &r4f, &d);
    rf_write(0x78, (sq_op << 8) | (sq_op - d));
    rf_write(0x4F, cp4819 ? 0x302Fu : r4f);          /* 8.4c: the 4819 keeps the noise word of its own start-up list */
}
static uint32_t sq_seen(uint32_t r)                /* one look: a signal? r = the reading just taken */
{
    return !sq_classic ? (rf_read(0x0C) >> 1) & 1u : r >= (78u+sql*12u);
}
