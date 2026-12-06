/* 2 ms polling: 2.5 s idle dwell, hold until 3 s after last valid activity. */
typedef struct { uint16_t dwell,hold;uint8_t enabled,index; } PocScan;
static uint32_t poc_scan_step(PocScan *s,uint32_t activity)
{
    if(!s->enabled)return 0;
    if(activity){s->hold=1500u;s->dwell=1250u;return 0;}
    if(s->hold){s->hold--;return 0;}
    if(++s->dwell<1250u)return 0;
    s->dwell=0;s->index^=1u;return 1;
}
static uint32_t poc_scan_parse(const char *s,uint32_t len,uint32_t *a,uint32_t *b,uint32_t *on)
{
    uint32_t f[2],i=0;
    for(uint32_t j=0;j<2u;j++) {
        uint32_t v=0,n=0,r;
        for(;i<len&&s[i]!=',';i++,n++) {
            if(s[i]<'0'||s[i]>'9'||n>=9u)return 0;
            v=v*10u+(uint32_t)(s[i]-'0');
        }
        if(!n||i>=len||s[i++]!=','||!((v>=136000000u&&v<=174000000u)||(v>=400000000u&&v<=480000000u)))return 0;
        f[j]=udiv(v,10u,&r);if(r)return 0;
    }
    if(i+1u!=len||(s[i]!='0'&&s[i]!='1')||(s[i]=='1'&&f[0]==f[1]))return 0;
    *a=f[0];*b=f[1];*on=(uint32_t)(s[i]-'0');return 1;
}
