/* Adapted from verified WaveX 8.4c release source (GPL-3.0).
 * raw 4819 identifies the FD6818-family setup; 4829 uses legacy startup. */
static uint32_t rf_chip,rf_repairs;
static uint8_t cp4819,rf_band,am_on,aud_lv;
static uint32_t rf_read_up(uint32_t reg)
{
    uint32_t old=R32(GPIOC+PUPDR),v;
    R32(GPIOC+PUPDR)=(old&~(3u<<28))|(1u<<28);
    v=rf_read(reg);R32(GPIOC+PUPDR)=old;return v;
}
static const struct { uint16_t mhz, r1a, r40; } bandw[11] = {
    { 740, 0x1F80, 0x3AF0 }, { 370, 0x2F50, 0x39F0 }, { 260, 0x9F30, 0x385C }, { 185, 0x3F48, 0x38F0 },
    { 124, 0xAF28, 0x375C }, { 93, 0x4F44, 0x37F0 }, { 62, 0xBF24, 0x365C }, { 47, 0x5F42, 0x36F0 },
    { 31, 0xCF22, 0x355C }, { 24, 0x6F41, 0x35F0 }, { 16, 0xDF21, 0x345C } };

static void rf_freq(uint32_t f)
{
    if(cp4819) {
        uint32_t b=0;
        while(b<11u&&f<bandw[b].mhz*100000u)b++;
        if(b<11u&&b!=rf_band){rf_band=(uint8_t)b;rf_write(0x1A,bandw[b].r1a);rf_write(0x40,bandw[b].r40);}
    }
    rf_write(0x38,f&0xFFFFu);rf_write(0x39,f>>16);
}
static void rf_seq(const uint8_t *t,uint32_t n,uint32_t tones)
{
    for(uint32_t i=0;i<n;i+=3u){
        if(tones&&t[i]!=0x09u)continue;
        if(t[i]==0xFFu)rf_write(0x40,(rf_read(0x40)&0xF000u)|0x050Au);
        else rf_write(t[i],((uint32_t)t[i+1u]<<8)|t[i+2u]);
    }
}
static void rf_chip_start(void)
{
    static const uint8_t fd18[] = {
            0x00,0x80,0x00, 0x00,0x00,0x00, 0x37,0x1D,0x0F,
            0x13,0x03,0xBE, 0x12,0x03,0x7B, 0x11,0x02,0x7B, 0x10,0x00,0x7A, 0x14,0x00,0x19, 0x49,0x2A,0x38, 0x7B,0x84,0x20,
            0x1F,0x54,0x54, 0x25,0xC1,0xBA, 0x77,0x88,0xEF, 0x3E,0xA0,0x37, 0x19,0x10,0x41, 0x7D,0xE9,0x40,
            0x4D,0xA0,0x15, 0x4E,0x5C,0x10 };
    rf_seq(rf_init_seq,sizeof rf_init_seq,0);
    rf_chip=rf_read_up(0);cp4819=rf_chip==0x4819u;rf_band=0xFFu;
    if(cp4819){rf_seq(fd18,sizeof fd18,0);rf_seq(rf_init_seq,sizeof rf_init_seq,1);}
    am_on=2;
}
