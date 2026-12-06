/* Experimental BK4819 FIFO receive path. Included after the normal tools. */
struct PocRx;
static void poc_received(struct PocRx *p);
#define POC_PAGE_HOOK(p) poc_received(p)
#include "pocsag_rx.h"
#undef POC_PAGE_HOOK
#include "pocsag_history.h"
#include "pocsag_alert.h"
#include "pocsag_aliases.h"

static PocRx poc;
static PocHistory poc_history;
static uint32_t poc_session,poc_show_setup,poc_redraw;
static const uint8_t poc_regs[] = {0x58,0x59,0x5A,0x5B,0x5C,0x5D,0x5E,0x70,0x72,0x3F};
static uint16_t poc_saved[10];
static uint32_t poc_rate, poc_reverse, poc_invert, poc_words, poc_hw_sync, poc_ticks, poc_homefreq;
static uint32_t poc_frequency, poc_entry;
static void poc_received(PocRx *p)
{
    poc_history_add(&poc_history,p->capcode,freq*10u,p->text,p->len);
    p->ready=0;poc_show_setup=0;poc_redraw=1;
    if(poc_alert_pending<POC_HISTORY)poc_alert_pending++;
}
#define POC_FIFO_WORDS 4u
static void poc_arm(void)
{
    /* No TX enable, scrambling or packet CRC. POCSAG has its own BCH/parity. */
    rf_write(0x59,0xC008);
    /* 512 is experimental: try the narrow SAME receive bandwidth with a
     * 512-symbol clock. The guide documents SAME, not guaranteed POCSAG512. */
    rf_write(0x58,0x0301u | (poc_rate == 0u ? 4u : poc_rate == 2u ? 8u : 0u));
    rf_write(0x70,0);
    rf_write(0x72,poc_rate == 0u ? 5286u : poc_rate == 2u ? 24779u : 12389u);
    rf_write(0x5A,0x7CD2);
    rf_write(0x5B,0x15D8);
    rf_write(0x5C,poc_saved[4] & ~0x40u);
    rf_write(0x5D,0xFFE0); /* 2048-byte capture, including subsequent batch syncs */
    rf_write(0x5E,(64u<<3)|POC_FIFO_WORDS); /* threshold is a word count */
    rf_write(0x3F,0x3002);
    rf_write(0x02,0);
    rf_write(0x59,0x1008u | (poc_invert ? 0x400u : 0u));
}
static void poc_reset(void)
{
    uint8_t *p=(uint8_t *)&poc;
    for(uint32_t i=0;i<sizeof poc;i++) p[i]=0;
    poc.force_alpha=1; /* Match the working CWA multimon-ng -f alpha setup. */
    poc_words=poc_hw_sync=0;
    poc_arm();
}
static void poc_stats(void)
{
    lcd_rect(16,164,208,40,C_TILE);
    ln_clear(24);ln_str(0,"Sync ");ln_num(5,poc_hw_sync,4,'0');
    ln_str(10,"Words ");ln_num(16,poc_words,5,'0');
    text(&F_S8,16,164,ln,C_DIM,C_TILE);
    ln_clear(24);ln_str(0,"Good ");ln_num(5,poc.good,4,'0');
    ln_str(10,"Bad ");ln_num(14,poc.bad,4,'0');
    text(&F_S8,16,184,ln,C_DIM,C_TILE);
}
static void poc_draw(void)
{
    lcd_clear();status_top(s_level());
    lcd_rect(8,30,224,64,C_TILE);lcd_rect(8,30,4,64,C_BLUE);
    text(&F_S8,18,36,poc_entry?"RX PAUSED - SETUP":"POCSAG - RX LIVE",C_DIM,C_TILE);
    freq_line_bg(freq,58,C_TEXT,C_TILE);
    lcd_rect(8,102,224,176,C_TILE);lcd_rect(8,102,4,176,C_BLUE);
    if(poc_entry) {
        text(&F_MED,18,112,"Frequency in Hz",C_TEXT,C_TILE);
        ln_clear(20);ln_num(0,poc_entry,9,'0');text(&F_MED,18,150,ln,C_BLUE,C_TILE);
        text(&F_S8,18,194,"136-174 / 400-480 MHz",C_DIM,C_TILE);
        text(&F_S8,18,230,"OK apply  BACK delete",C_DIM,C_TILE);
        return;
    }
    const PocPage *page=poc_show_setup?0:poc_history_at(&poc_history,poc_history.view);
    if(page) {
        text(&F_MED,18,108,poc_alias(page->ric),C_TEXT,C_TILE);
        ln_clear(24);ln_str(0,"RIC ");ln_num(4,page->ric,7,'0');ln_str(12,poc_agency(page->ric));
        text(&F_S8,18,134,ln,C_DIM,C_TILE);
        for(uint32_t line=0;line<5u;line++) {
            char part[19];uint32_t i=0;
            for(;i<18u && line*18u+i<page->len;i++)part[i]=page->text[line*18u+i];
            part[i]=0;text(&F_MED,18,158u+line*23u,part,C_TEXT,C_TILE);
        }
    } else {
        text(&F_MED,18,108,"Pager setup",C_TEXT,C_TILE);
        text(&F_S8,18,140,poc_rate==0u?"512 baud EXP / ALPHA":poc_rate==2u?"2400 baud / ALPHA":"1200 baud / ALPHA",C_BLUE,C_TILE);
        poc_stats();
        text(&F_S8,18,212,poc_invert?"*: polarity inverted":"*: polarity normal",C_DIM,C_TILE);
        text(&F_S8,18,232,poc_reverse?"#: bits LSB first":"#: bits MSB first",C_DIM,C_TILE);
        text(&F_S8,18,254,"UP/DN baud; digits Hz",C_DIM,C_TILE);
    }
    ln_clear(27);ln_str(0,"BACK exit ");ln_num(10,poc_history.count?poc_history.view+1u:0,1,'0');
    ln_str(11,"/");ln_num(12,poc_history.count,1,'0');
    if(poc_history.overwritten) {ln_str(14,"OVR ");ln_num(18,poc_history.overwritten,5,'0');}
    else ln_str(14,"RX live");
    text_c(&F_S8,280,ln,C_DIM,C_BG);
    lcd_rect(0,298,240,22,C_BLUE);
    text(&F_S8,5,300,"P1 Older",C_ONBAR,C_BLUE);
    text(&F_S8,87,300,"P2 Newer",C_ONBAR,C_BLUE);
    text(&F_S8,170,300,poc_show_setup?"OK Reset":"OK Setup",C_ONBAR,C_BLUE);
}
static void poc_open(void)
{
    t_bg_stop();
    if(mode==M_FM) set_mode(M_VFO);
    poc_homefreq=freq;
    freq=poc_frequency ? poc_frequency : 14858750u; /* Receive only; session preference. */
    scanning=0;
    for(uint32_t i=0;i<10u;i++) poc_saved[i]=(uint16_t)rf_read(poc_regs[i]);
    poc_active=1;in_menu=SCR_POC;
    if(is_open) squelch(0);
    rf_tune();
    /* Wide receive filtering for the paging signal; restore via rf_tune on exit. */
    rf_write(0x43,0x3028);
    if(!poc_session) {poc_session=tick_seed^R32(0xE000E018u);if(!poc_session)poc_session=1;}
    poc_show_setup=!poc_history.count;poc_redraw=0;
    poc_reset();poc_draw();
}
static void poc_close(void)
{
    poc_alert_pending=0;poc_alert_stop();
    rf_write(0x59,0xC008);
    for(uint32_t i=0;i<10u;i++)
        rf_write(poc_regs[i],poc_regs[i]==0x59 ? poc_saved[i]&0x7FFu : poc_saved[i]);
    poc_active=0;
    freq=poc_homefreq;
    rf_tune();
}
static void poc_frequency_tune(void)
{
    uint32_t g=poc.good,b=poc.bad,s=poc.syncs,w=poc_words,h=poc_hw_sync;
    rf_write(0x59,0xC008);
    freq=poc_frequency;
    rf_tune();rf_write(0x43,0x3028);poc_reset();
    poc.good=g;poc.bad=b;poc.syncs=s;poc_words=w;poc_hw_sync=h;
    poc_redraw=1;
}
static uint32_t poc_configure(const char *s,uint32_t len)
{
    uint32_t hz=0,r;
    if((poc_active&&poc.have)||len!=9u)return 0;
    for(uint32_t i=0;i<len;i++){if(s[i]<'0'||s[i]>'9')return 0;hz=hz*10u+(uint32_t)(s[i]-'0');}
    if(!((hz>=136000000u&&hz<=174000000u)||(hz>=400000000u&&hz<=480000000u)))return 0;
    uint32_t f=udiv(hz,10u,&r);if(r)return 0;
    poc_frequency=f;poc_entry=0;
    if(poc_active)poc_frequency_tune();
    return 1;
}
static void poc_bt_config(void)
{
    puts_("q;");bt_dec(poc_frequency*10u);eol();
}
static void poc_key(uint32_t k)
{
    uint32_t rem;
    if(k<20u && digit_of[k]<10u) {
        if(!poc_entry && !digit_of[k]) return;
        if(poc_entry<100000000u) poc_entry=poc_entry*10u+digit_of[k];
        rf_write(0x59,0x0008);poc_draw();return;
    }
    if(poc_entry) {
        if(k==K_BACK) poc_entry=udiv(poc_entry,10u,&rem);
        else if(k==K_OK) {
            if(!((poc_entry>=136000000u && poc_entry<=174000000u) ||
                 (poc_entry>=400000000u && poc_entry<=480000000u))) return;
            poc_frequency=freq=udiv(poc_entry,10u,&rem);poc_entry=0;
                    rf_tune();rf_write(0x43,0x3028);
        } else return;
        if(!poc_entry) poc_reset();
        poc_draw();return;
    }
    if(k==K_BACK) {poc_close();home_draw();return;}
    if(k==K_P1 || k==K_P2) {
        if(!poc_history.count)return;
        if(k==K_P1 && poc_history.view+1u<poc_history.count)poc_history.view++;
        if(k==K_P2 && poc_history.view)poc_history.view--;
        poc_show_setup=0;poc_redraw=1;return;
    }
    if(k==K_OK && !poc_show_setup) {poc_show_setup=1;poc_redraw=1;return;}
    if(k==K_UP) poc_rate=poc_rate<2u ? poc_rate+1u : 0;
    else if(k==K_DOWN) poc_rate=poc_rate ? poc_rate-1u : 2u;
    else if(k==K_STAR) poc_invert^=1u;
    else if(k==K_HASH) poc_reverse^=1u;
    else if(k!=K_OK) return;
    poc_reset();poc_draw();
}
static void poc_poll(void)
{
    poc_alert_tick();
    if(poc_entry) return;
    if(rf_read(0x0C)&1u) {
        rf_write(0x02,0);uint32_t flags=rf_read(0x02);
        if(flags&2u) {
            poc_hw_sync++;
            /* Chip consumes the sync word; seed the software frame parser. */
            poc.synced=1;poc.bits=poc.slot=poc.invert=0;
        }
        if(flags&0x1000u) {
            for(uint32_t i=0;i<POC_FIFO_WORDS;i++) {
                uint32_t word=rf_read(0x5F);poc_words++;
                for(uint32_t b=0;b<2u;b++) {
                    uint32_t byte=(word>>(b*8u))&255u;
                    for(uint32_t bit=0;bit<8u;bit++)
                        poc_bit(&poc,byte>>(poc_reverse ? bit : 7u-bit));
                }
            }
        }
        if(flags&0x2000u) {poc_finish(&poc);if(!poc.ready)poc_arm();}
    }
    /* Full redraws wait until no message/batch is in progress. */
    if(poc_redraw && !poc.have && !poc.bits) {poc_redraw=0;bl_wake();poc_draw();}
    else if(!(++poc_ticks&511u) && !poc.synced && (poc_show_setup || !poc_history.count)) poc_stats();
}

/* Read-only diagnostic snapshot. Never wait for a slow Bluetooth consumer:
 * the worst-case record is below 224 bytes, including the bounded text. */
static void poc_bt_status(void)
{
    if(!bt_link || !u1q_on || u1q_w-u1q_r>31u) return;
    uint32_t fields[]={poc_active,freq*10u,poc_rate==0u ? 512u : poc_rate==2u ? 2400u : 1200u,
        poc_hw_sync,poc_words,poc.good,poc.bad,poc.syncs,poc.synced,poc.slot,poc.capcode,poc.ready};
    put('P');
    for(uint32_t i=0;i<sizeof fields/sizeof fields[0];i++) {put(';');bt_dec(fields[i]);}
    put(';');
    if(poc.ready) for(uint32_t i=0;i<poc.len;i++) put((uint8_t)poc.text[i]);
    eol();
}

/* Nondestructive history fetch. Cursor is the last received sequence number. */
static void poc_bt_history(uint32_t cursor)
{
    if(!bt_link || !u1q_on || u1q_w-u1q_r>31u)return;
    const PocPage *oldest=poc_history_at(&poc_history,poc_history.count?poc_history.count-1u:0);
    const PocPage *p=poc_history_after(&poc_history,cursor);
    uint32_t fields[]={poc_session,oldest?oldest->seq:0,poc_history.sequence,poc_history.count,poc_history.overwritten};
    put('H');for(uint32_t i=0;i<5u;i++){put(';');bt_dec(fields[i]);}eol();
    if(!p)return;
    puts_("M;");bt_dec(poc_session);put(';');bt_dec(p->seq);put(';');bt_dec(p->hz);
    put(';');bt_dec(p->ric);put(';');
    for(uint32_t i=0;i<p->len;i++)put((uint8_t)p->text[i]);
    eol();
}
