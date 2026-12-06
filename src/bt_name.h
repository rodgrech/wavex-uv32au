/* Bluetooth name validation and bounded AT command construction. */
#ifndef WAVEX_BT_NAME_H
#define WAVEX_BT_NAME_H
#include <stdint.h>
static uint32_t bt_name_valid(const char *s)
{
    uint32_t n=0,nonspace=0;
    for(;s[n];n++) {
        uint32_t c=(uint8_t)s[n];
        if(n>=15u || !((c>='A'&&c<='Z') || (c>='a'&&c<='z') ||
           (c>='0'&&c<='9') || c==' ' || c=='-' || c=='_' || c=='.')) return 0;
        nonspace|=c!=' ';
    }
    return nonspace;
}
static void bt_name_command(char *out,const char *name,uint32_t style)
{
    const char *prefix=style ? "AT+NAME" : "AT+NAME=";
    while(*prefix) *out++=*prefix++;
    while(*name) *out++=*name++;
    if(style<2u) {*out++='\r';*out++='\n';}
    *out=0;
}
static uint32_t bt_name_parse(const char *reply,char *out)
{
    uint32_t n=0;
    for(uint32_t i=0;reply[i];i++) {
        const char *p=reply+i;
        if(p[0]=='N'&&p[1]=='A'&&p[2]=='M'&&p[3]=='E'&&(p[4]=='='||p[4]==':')) p+=5;
        else if(p[0]=='G'&&p[1]=='e'&&p[2]=='t'&&p[3]==':') p+=4;
        else continue;
        while(*p && *p!='|') {if(n>=15u){out[0]=0;return 0;}out[n++]=*p++;}
        out[n]=0;return n;
    }
    out[0]=0;return 0;
}
#endif
