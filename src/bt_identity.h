/* Strict callsign/SSID parser; no transmission or beacon enable. */
static uint32_t bt_identity(const char *s,uint32_t len)
{
    char call[7]={0};uint32_t n=0,ssid=0,digits=0;
    while(n<len && s[n]!=',') {
        char c=s[n];
        if(n>=6u||!((c>='A'&&c<='Z')||(c>='0'&&c<='9')))return 0;
        call[n++]=c;
    }
    if(!n||n>=len||s[n++]!=',')return 0;
    for(;n<len;n++) {
        if(s[n]<'0'||s[n]>'9'||++digits>2u)return 0;
        ssid=ssid*10u+(uint32_t)(s[n]-'0');
    }
    if(!digits||ssid>15u)return 0;
    ap_call=ap_pack(call);ap_ssid=ssid;return 1;
}
