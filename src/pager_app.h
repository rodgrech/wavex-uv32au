/* Dedicated POCSAG receiver. Shares neither voice receive nor the packet modem.
 * 0x20003800..0x20003FFF lies above the OTA and memory-chip transfer buffers.
 * Settings and aliases are session data. No external flash layout is changed. */
struct PocRx;
static void pager_received(struct PocRx *rx);
#define POC_PAGE_HOOK(rx) pager_received(rx)
#include "pocsag_rx.h"
#undef POC_PAGE_HOOK
#include "pocsag_history.h"

enum { PAGE_VIEW, PAGE_SETUP, PAGE_FREQ, PAGE_ALIASES, PAGE_RIC, PAGE_NAME };
typedef struct { uint32_t ric; char name[13]; } PagerAlias;
typedef struct {
    PocRx rx;
    PocHistory history;
    PagerAlias aliases[8], edit;
    uint16_t saved[10];
    uint32_t hz, input, home_freq, home_rxm, alias_slot, cursor, alert_left;
    uint8_t page, row, rate, format, reverse, polarity, dirty, last_key, debounce;
} PagerState;
_Static_assert(sizeof(PagerState) <= 2048, "pager exceeds reserved RAM");
#define pager (*(PagerState *)0x20003800u)
static uint8_t pager_initialized;
static const uint8_t pager_regs[] = {0x58,0x59,0x5A,0x5B,0x5C,0x5D,0x5E,0x70,0x72,0x3F};
static const char *const pager_rates[] = {"512", "1200", "2400"};
static const char *const pager_formats[] = {"Alphanumeric", "Numeric", "Tone only"};
static const char pager_chars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";

static void pager_received(PocRx *rx)
{
    poc_history_add(&pager.history, rx->capcode, rx->text);
    rx->ready = 0;
    pager.dirty = 1;
    if (!pager.alert_left) pager.alert_left = 76u;
}

static void pager_alert_stop(void)
{
    R32(GPIOC+BRR)=SPK;
    R32(TIM1_BASE+0x00)=0;
    R32(TIM1_BASE+0x44)=0;
    R32(GPIOA+MODER)&=~(3u<<22);
    pager.alert_left=0;
}

static void pager_alert_poll(void)
{
    if (!pager.alert_left) return;
    if (pager.alert_left == 76u)
        spk_setup(1515, 758, 47);
    if (--pager.alert_left == 0u) pager_alert_stop();
}

static void pager_arm(void)
{
    static const uint16_t clocks[] = {5286,12389,24779};
    PocRx *rx = &pager.rx;
    for (uint32_t i=0; i<sizeof *rx; i++) ((uint8_t *)rx)[i]=0;
    rx->force_alpha = (uint8_t)(pager.format + 1u);
    rf_write(0x59,0xC008);
    rf_write(0x58,0x0301u | (pager.rate==0u ? 4u : pager.rate==2u ? 8u : 0u));
    rf_write(0x70,0);
    rf_write(0x72,clocks[pager.rate]);
    rf_write(0x5A,0x7CD2);
    rf_write(0x5B,0x15D8);
    rf_write(0x5C,pager.saved[4]&~0x40u);
    rf_write(0x5D,0xFFE0);
    rf_write(0x5E,(64u<<3)|4u);
    rf_write(0x3F,0x3002);
    rf_write(0x02,0);
    rf_write(0x59,0x1008u | (pager.polarity ? 0x400u : 0u));
}

static void pager_tune(void)
{
    uint32_t remainder;
    rf_write(0x59,0xC008);
    freq = udiv(pager.hz,10,&remainder);
    rf_tune();
    rf_write(0x43,0x3028);
    pager_arm();
}

/* Shared text path keeps the pager UI small enough for the 120 KiB image. */
static void __attribute__((noinline)) pager_line(uint32_t y, const char *value)
{
    text(&F_S8, 12, y, value, C_TEXT, C_BG);
}

static void __attribute__((noinline)) pager_number(uint32_t y, uint32_t value, uint32_t digits)
{
    ln[digits] = 0;
    ln_num(0, value, digits, '0');
    pager_line(y, ln);
}

static void pager_draw(void)
{
    unsigned screen = pager.page;
    tool_bar(screen == PAGE_VIEW ? "POCSAG RX" : "PAGER SETUP");
    if (screen == PAGE_VIEW) {
        freq_line(freq, 38, C_ACCENT);
        const PocPage *page = poc_history_at(&pager.history, pager.history.view);
        if (page) {
            pager_line(72, "RIC");
            pager_number(91, page->ric, 7);
            for (uint32_t i = 0; i < 8u; i++)
                if (pager.aliases[i].name[0] && pager.aliases[i].ric == page->ric) {
                    pager_line(111, pager.aliases[i].name);
                    break;
                }
            uint32_t y = 135;
            const char *message = page->text;
            while (*message) {
                uint32_t n = 0;
                while (n < 24u && *message) ln[n++] = *message++;
                ln[n] = 0;
                pager_line(y, ln);
                y += 20u;
            }
        } else
            pager_line(85, "Waiting for page");
        pager_line(265, "P1/P2 History");
        pager_line(289, "OK Setup   Back");
    } else if (screen == PAGE_SETUP) {
        static const char *const labels[] = {"Frequency", "Baud", "Format", "Polarity", "Bit order", "Aliases"};
        const char *value = "";
        pager_line(46, labels[pager.row]);
        switch (pager.row) {
        case 0: pager_number(72, pager.hz, 9); break;
        case 1: value = pager_rates[pager.rate]; break;
        case 2: value = pager_formats[pager.format]; break;
        case 3: value = pager.polarity ? "Inverted" : "Normal"; break;
        case 4: value = pager.reverse ? "LSB first" : "MSB first"; break;
        default: value = "Open"; break;
        }
        if (pager.row) pager_line(72, value);
        pager_line(289, "Up/Down  OK");
    } else if (screen == PAGE_ALIASES) {
        const PagerAlias *alias = &pager.aliases[pager.alias_slot];
        pager_line(46, "Slot");
        pager_number(66, pager.alias_slot + 1u, 1);
        if (alias->name[0]) {
            pager_number(95, alias->ric, 7);
            pager_line(115, alias->name);
        } else
            pager_line(95, "Empty");
        pager_line(265, "Up/Down  OK");
        pager_line(289, "# Delete   Back");
    } else if (screen == PAGE_NAME) {
        pager_line(46, "Alias name");
        pager_line(85, pager.edit.name);
        lcd_rect(12 + pager.cursor * 8u, 105, 8, 2, C_ACCENT);
        pager_line(265, "Up/Down Letter");
        pager_line(289, "P1/P2 Move  OK");
    } else {
        pager_line(46, screen == PAGE_FREQ ? "Enter Hz" : "Enter RIC");
        pager_number(85, pager.input, screen == PAGE_FREQ ? 9u : 7u);
        pager_line(265, "Digits + OK");
        pager_line(289, "# Clear   Back");
    }
}

static void pager_open(void)
{
    if (txing || ptt) return;
    t_bg_stop();
    ps_kick();
    if(mode==M_FM) set_mode(before_fm);
    if(!pager_initialized){
        for(uint32_t i=0;i<sizeof pager;i++)((uint8_t *)&pager)[i]=0;
        pager.hz=144000000u;
        pager_initialized=1;
    }
    pager.home_freq=freq;
    pager.home_rxm=rxm;
    scanning=rev=0;
    ch_mp=0;
    rxm=1;
    for(uint32_t i=0;i<sizeof pager_regs;i++)pager.saved[i]=(uint16_t)rf_read(pager_regs[i]);
    pager_active=1;
    in_menu=SCR_PAGER;
    squelch(0);
    pager.page=PAGE_VIEW;
    pager.last_key=K_NONE;
    pager.debounce=0;
    pager_tune();
    pager_draw();
}

static void pager_key(uint32_t key)
{
    PagerAlias *alias=&pager.aliases[pager.alias_slot];
    if(pager.page==PAGE_VIEW){
        if(key==K_BACK){
            if(pager.alert_left)pager_alert_stop();
            rf_write(0x59,0xC008);
            for(uint32_t i=0;i<sizeof pager_regs;i++)rf_write(pager_regs[i],pager.saved[i]);
            freq=pager.home_freq;
            rxm=pager.home_rxm;
            /* Do not key up if PTT was already held while leaving the pager. */
            ptt=!(R16(GPIOA+IDR)&(1u<<10));
            ptt_low=ptt?3u:0u;
            pager_active=0;
            home_draw();
            retune();
            return;
        }
        if(key==K_OK)pager.page=PAGE_SETUP;
        else if(key==K_P1 && pager.history.view+1u<pager.history.count)pager.history.view++;
        else if(key==K_P2 && pager.history.view)pager.history.view--;
    } else if(pager.page==PAGE_SETUP){
        if(key==K_BACK)pager.page=PAGE_VIEW;
        else if(key==K_UP)pager.row=pager.row?pager.row-1u:5u;
        else if(key==K_DOWN)pager.row=pager.row<5u?pager.row+1u:0u;
        else if(key==K_OK){
            if(!pager.row){pager.page=PAGE_FREQ;pager.input=0;}
            else if(pager.row==5u)pager.page=PAGE_ALIASES;
            else if(!pager.rx.have){
                if(pager.row==1u)pager.rate=pager.rate<2u?pager.rate+1u:0u;
                else if(pager.row==2u)pager.format=pager.format<2u?pager.format+1u:0u;
                else if(pager.row==3u)pager.polarity^=1u;
                else pager.reverse^=1u;
                pager_arm();
            }
        }
    } else if(pager.page==PAGE_ALIASES){
        if(key==K_BACK)pager.page=PAGE_SETUP;
        else if(key==K_UP)pager.alias_slot=(pager.alias_slot+7u)&7u;
        else if(key==K_DOWN)pager.alias_slot=(pager.alias_slot+1u)&7u;
        else if(key==K_HASH)alias->name[0]=0;
        else if(key==K_OK){pager.page=PAGE_RIC;pager.input=0;}
    } else if(pager.page==PAGE_NAME){
        if(key==K_BACK || key==K_OK){
            if(key==K_OK){
                uint32_t n=12;
                while(n && pager.edit.name[n-1u]==' ')n--;
                pager.edit.name[n]=0;
                for(uint32_t i=0;i<8u;i++)
                    if(i!=pager.alias_slot && pager.aliases[i].ric==pager.edit.ric)
                        pager.aliases[i].name[0]=0;
                alias->ric=pager.edit.ric;
                for(uint32_t i=0;i<sizeof alias->name;i++)alias->name[i]=pager.edit.name[i];
            }
            pager.page=PAGE_ALIASES;
        } else if(key==K_P1 && pager.cursor)pager.cursor--;
        else if(key==K_P2 && pager.cursor<11u)pager.cursor++;
        else if(key==K_UP || key==K_DOWN){
            uint32_t i=0,last=sizeof pager_chars-2u;
            while(i<last && pager_chars[i]!=pager.edit.name[pager.cursor])i++;
            pager.edit.name[pager.cursor]=pager_chars[key==K_UP?(i<last?i+1u:0u):(i?i-1u:last)];
        }
    } else {
        uint32_t digit=key<20u?digit_of[key]:255u;
        if(digit<10u && pager.input<100000000u)pager.input=pager.input*10u+digit;
        else if(key==K_HASH)pager.input=0;
        else if(key==K_BACK)pager.page=pager.page==PAGE_FREQ?PAGE_SETUP:PAGE_ALIASES;
        else if(key==K_OK && pager.page==PAGE_FREQ){
            uint32_t hz=pager.input,r;
            udiv(hz,10,&r);
            if(!r && !pager.rx.have && ((hz>=136000000u && hz<=174000000u)||(hz>=400000000u && hz<=480000000u))){
                pager.hz=hz;
                pager_tune();
                pager.page=PAGE_SETUP;
            }
        } else if(key==K_OK && pager.input<=2097151u){
            pager.edit.ric=pager.input;
            uint32_t n=alias->ric==pager.input?slen(alias->name):0;
            for(uint32_t i=0;i<12u;i++)pager.edit.name[i]=i<n?alias->name[i]:' ';
            pager.edit.name[12]=0;
            pager.cursor=0;
            pager.page=PAGE_NAME;
        }
    }
    pager_draw();
}

static void pager_poll(uint32_t tick)
{
    pager_alert_poll();
    if(rf_read(0x0C)&1u){
        rf_write(0x02,0);
        uint32_t flags=rf_read(0x02);
        if(flags&2u){
            pager.rx.synced=1;
            pager.rx.bits=pager.rx.slot=pager.rx.invert=0;
        }
        if(flags&0x1000u)
            for(uint32_t i=0;i<4u;i++){
                uint32_t word=rf_read(0x5F);
                for(uint32_t b=0;b<2u;b++)
                    for(uint32_t bit=0;bit<8u;bit++)
                        poc_bit(&pager.rx,word>>(b*8u+(pager.reverse?bit:7u-bit)));
            }
        if(flags&0x2000u){
            poc_finish(&pager.rx);
            pager_arm();
        }
    }
    if(pager.dirty && pager.page==PAGE_VIEW && !pager.rx.have && !pager.rx.bits){
        pager.dirty=0;
        pager_draw();
    }
    if(!(tick&7u)){
        uint32_t key=scan();
        if(key!=pager.last_key){pager.last_key=(uint8_t)key;pager.debounce=0;}
        else if(pager.debounce<2u && ++pager.debounce==2u && key<20u){
            bl_wake();
            pager_key(key);
        }
    }
}
