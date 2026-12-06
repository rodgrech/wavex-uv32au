#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../src/pocsag_rx.h"
#include "../src/pocsag_history.h"
static uint32_t encode(uint32_t data)
{
    uint32_t v=data<<10, r=v;
    for(int i=30;i>=10;i--) if(r&(1u<<i)) r^=0x769u<<(i-10);
    v=(v|(r&1023u))<<1;
    uint32_t p=v;
    p^=p>>16;p^=p>>8;p^=p>>4;p^=p>>2;p^=p>>1;
    return v|(p&1u);
}
static void feed(PocRx *p,uint32_t w,uint32_t invert)
{
    for(int i=31;i>=0;i--) poc_bit(p,((w>>i)&1u)^invert);
}
static void message(PocRx *p,const char *s,uint32_t width,uint32_t invert)
{
    uint32_t field=0,n=0;
    for(unsigned i=0;i<=strlen(s);i++) {
        unsigned c=i==strlen(s)?4u:(unsigned char)s[i];
        if(width==4u) { if(i==strlen(s))break; c-='0'; }
        for(unsigned j=0;j<width;j++) {
            field=(field<<1)|((c>>j)&1u);
            if(++n==20u) {feed(p,encode(0x100000u|field),invert);field=n=0;}
        }
    }
    if(n) feed(p,encode(0x100000u|(field<<(20-n))),invert);
    feed(p,POC_IDLE,invert);
}
int main(void)
{
    assert(poc_valid(POC_IDLE));
    assert(!poc_valid(POC_IDLE^2u));
    for(unsigned invert=0;invert<2;invert++) {
        PocRx p={0};
        feed(&p,POC_SYNC,invert);feed(&p,encode((12345u<<2)|3u),invert);
        message(&p,"HELLO WORLD",7,invert);
        assert(p.ready&&p.capcode==(12345u<<3)&&!strcmp(p.text,"HELLO WORLD"));
        PocRx numeric={0};numeric.force_alpha=2;feed(&numeric,POC_SYNC,invert);feed(&numeric,encode((9u<<2)|3u),invert);
        message(&numeric,"12345",4,invert);assert(numeric.ready&&!strcmp(numeric.text,"12345"));
    }
    PocRx tone={0};tone.force_alpha=3;
    feed(&tone,POC_SYNC,0);feed(&tone,encode(9u<<2),0);feed(&tone,POC_IDLE,0);
    assert(tone.ready&&!strcmp(tone.text,"Tone alert"));
    PocRx bad={0};feed(&bad,POC_SYNC,0);feed(&bad,encode(7),0);
    /* Function zero does not require numeric payloads: local CWA forces alpha. */
    PocRx local={0};local.force_alpha=1;
    feed(&local,POC_SYNC,0);feed(&local,encode(9u<<2),0);
    message(&local,"LOCAL TEXT",7,0);
    assert(local.ready&&!strcmp(local.text,"LOCAL TEXT"));
    feed(&bad,encode(0x100000u)^0x80u,0);assert(bad.bad==1&&!bad.have&&!bad.ready);
    PocRx batches={0};feed(&batches,POC_SYNC,0);
    for(unsigned i=0;i<16;i++) feed(&batches,POC_IDLE,0);
    feed(&batches,POC_SYNC,0);assert(batches.syncs==2&&batches.slot==0);
    PocRx frame={0};feed(&frame,POC_SYNC,0);
    for(unsigned i=0;i<6;i++)feed(&frame,POC_IDLE,0);
    feed(&frame,encode((4u<<2)|3u),0);message(&frame,"FRAME THREE",7,0);
    assert(frame.ready&&frame.capcode==35u&&!strcmp(frame.text,"FRAME THREE"));
    PocRx bounded={0};feed(&bounded,POC_SYNC,0);feed(&bounded,encode(3),0);
    /* Repeated valid message words exercise the output bound without needing
     * framing beyond a batch: feed the already-framed codeword handler. */
    for(unsigned i=0;i<100;i++)poc_word(&bounded,encode(0x100000u|0x55555u));
    poc_finish(&bounded);assert(bounded.len==80u&&bounded.text[80]==0);
    PocHistory history={0};
    assert(!poc_history_at(&history,0));
    for(uint32_t i=0;i<7u;i++)poc_history_add(&history,i,"TEST");
    assert(history.count==6&&poc_history_at(&history,0)->ric==6);
    assert(poc_history_at(&history,5)->ric==1&&!poc_history_at(&history,6));
    assert(!strcmp(poc_history_at(&history,5)->text,"TEST"));
    printf("POCSAG: alpha/numeric, inverted polarity, bad-word rejection and batch sync pass; state %zu bytes\n",sizeof(PocRx));
    return 0;
}
