/* Deterministic voice input path. Register fields: Beken BK4819 V3 register
 * list 2020-12-18, REG31[3,1], REG40[12], REG50[15], REG7D[4:0].
 * Do not change deviation tuning, AGC tuning, PA bias or channel permissions. */
static uint32_t mic_gain; /* boot sets previous fixed 0x12; volatile test adjustment */
static void tx_audio_prepare(void)
{
    rf_write(0x31,rf_read(0x31)&0xFFF4u); /* existing bit0 clear; scrambler/compander off */
    rf_write(0x50,rf_read(0x50)&0x7FFFu); /* microphone audio unmuted */
    rf_write(0x40,rf_read(0x40)|0x1000u); /* deviation enabled, original tuning preserved */
    rf_write(0x7D,(rf_read(0x7D)&0xFFE0u)|mic_gain); /* only documented gain bits */
}
static uint32_t mic_gain_set(const char *s,uint32_t len)
{
    uint32_t v=0;
    if(!len||len>2u)return 0;
    for(uint32_t i=0;i<len;i++) {
        if(s[i]<'0'||s[i]>'9')return 0;
        v=v*10u+(uint32_t)(s[i]-'0');
    }
    if(v>31u)return 0;
    mic_gain=v;return 1;
}
