#include <assert.h>
#include <stdio.h>
#include <string.h>
struct PocRx;static void received(struct PocRx *p);
#define POC_PAGE_HOOK(p) received(p)
#include "../src/pocsag_rx.h"
#include "../src/pocsag_history.h"
static PocHistory history;
static void received(PocRx *p){poc_history_add(&history,p->capcode,148587500,p->text,p->len);p->ready=0;}
static uint32_t encode(uint32_t data){uint32_t v=data<<10,r=v;for(int i=30;i>=10;i--)if(r&(1u<<i))r^=0x769u<<(i-10);v=(v|(r&1023u))<<1;uint32_t p=v;p^=p>>16;p^=p>>8;p^=p>>4;p^=p>>2;p^=p>>1;return v|(p&1);}
static void feed(PocRx *p,uint32_t w){for(int i=31;i>=0;i--)poc_bit(p,(w>>i)&1);}
static uint32_t reverse7(unsigned c){uint32_t v=0;for(unsigned i=0;i<7;i++)v=(v<<1)|((c>>i)&1);return v;}
static void letter(PocRx *p,unsigned c){feed(p,encode(0x100000u|(reverse7(c)<<13)|(reverse7(4)<<6)));}
int main(void){
 PocRx p={0};p.force_alpha=1;feed(&p,POC_SYNC);
 for(unsigned i=0;i<3;i++){feed(&p,encode(((9u+i)<<2)|3));letter(&p,'A'+i);}
 assert(history.count==3&&!p.ready&&p.synced);
 for(unsigned i=0;i<3;i++){const PocPage *m=poc_history_after(&history,i);assert(m&&m->seq==i+1&&m->text[0]==(char)('A'+i)&&m->hz==148587500);}
 /* An address terminating previous text must also start the next message. */
 feed(&p,encode((20u<<2)|3));feed(&p,encode(0x100000u|(reverse7('K')<<13)));
 feed(&p,encode((21u<<2)|3));letter(&p,'L');
 assert(history.count==5&&!strcmp(poc_history_at(&history,1)->text,"K")&&!strcmp(poc_history_at(&history,0)->text,"L"));
 poc_history_add(&history,1,148987500,"SAME",4);poc_history_add(&history,1,148987500,"SAME",4);
 assert(history.count==6&&history.overwritten==1&&poc_history_after(&history,0)->seq==2);
 const PocPage *newest=poc_history_at(&history,0),*prior=poc_history_at(&history,1);
 assert(newest->seq!=prior->seq&&!strcmp(newest->text,prior->text));
 assert(!poc_history_after(&history,history.sequence)&&!poc_history_at(&history,6));
 char longtext[120];memset(longtext,'X',sizeof longtext);poc_history_add(&history,2,148587500,longtext,120);
 assert(poc_history_at(&history,0)->len==80&&poc_history_at(&history,0)->text[80]==0);
 memset(&history,0,sizeof history);history.sequence=0xFFFFFFFDu;
 poc_history_add(&history,1,148587500,"A",1);poc_history_add(&history,2,148587500,"B",1);
 poc_history_add(&history,3,148587500,"WRAP",4);
 assert(poc_history_at(&history,0)->seq==1&&poc_history_after(&history,0xFFFFFFFFu)->seq==1);
 printf("Pager history: consecutive same-batch pages, address handoff, overflow, duplicate text, bounds and sequence wrap pass; %zu RAM bytes\n",sizeof history);
}
