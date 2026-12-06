/* Bounded RAM history; no flash writes and no receive backpressure. */
#ifndef WAVEX_POCSAG_HISTORY_H
#define WAVEX_POCSAG_HISTORY_H
#include <stdint.h>
#define POC_HISTORY 6u
typedef struct {uint32_t seq,ric,hz;uint8_t len;char text[81];} PocPage;
typedef struct {PocPage page[POC_HISTORY];uint32_t sequence,overwritten;uint8_t head,count,view;} PocHistory;
static const PocPage *poc_history_at(const PocHistory *h,uint32_t offset)
{
    if(offset>=h->count) return 0;
    uint32_t i=h->head+POC_HISTORY-1u-offset;
    if(i>=POC_HISTORY)i-=POC_HISTORY;
    return &h->page[i];
}
static void poc_history_add(PocHistory *h,uint32_t ric,uint32_t hz,const char *text,uint32_t len)
{
    PocPage *p=&h->page[h->head];
    if(!++h->sequence)h->sequence=1;
    p->seq=h->sequence;p->ric=ric;p->hz=hz;p->len=(uint8_t)(len>80u?80u:len);
    for(uint32_t i=0;i<p->len;i++)p->text[i]=text[i];
    p->text[p->len]=0;
    if(++h->head==POC_HISTORY)h->head=0;
    if(h->count<POC_HISTORY)h->count++;else h->overwritten++;
    if(h->view && h->view+1u<h->count)h->view++;
}
static const PocPage *poc_history_after(const PocHistory *h,uint32_t cursor)
{
    for(uint32_t n=h->count;n;n--) {
        const PocPage *p=poc_history_at(h,n-1u);
        if(!cursor || (int32_t)(p->seq-cursor)>0)return p;
    }
    return 0;
}
#endif
