/* Bounded RAM history; no flash writes and no receive backpressure. */
#ifndef WAVEX_POCSAG_HISTORY_H
#define WAVEX_POCSAG_HISTORY_H
#include <stdint.h>
#define POC_HISTORY 6u
typedef struct {uint32_t ric;char text[81];} PocPage;
typedef struct {PocPage page[POC_HISTORY];uint8_t head,count,view;} PocHistory;
static const PocPage *poc_history_at(const PocHistory *h,uint32_t offset)
{
    if(offset>=h->count) return 0;
    uint32_t i=h->head+POC_HISTORY-1u-offset;
    if(i>=POC_HISTORY)i-=POC_HISTORY;
    return &h->page[i];
}
static void poc_history_add(PocHistory *h,uint32_t ric,const char *text)
{
    PocPage *p=&h->page[h->head];
    p->ric = ric;
    uint32_t i = 0;
    while (i < 80u && text[i]) {
        p->text[i] = text[i];
        i++;
    }
    p->text[i] = 0;
    if(++h->head==POC_HISTORY)h->head=0;
    if(h->count<POC_HISTORY)h->count++;
    if(h->view && h->view+1u<h->count)h->view++;
}
#endif
