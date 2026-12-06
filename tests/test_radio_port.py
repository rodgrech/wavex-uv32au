"""Compile actual radio setup/TX routines with register-trace hardware mocks."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/main.c').read_text(encoding='utf-8')
seq=s[s.index('static const uint8_t rf_init_seq'):s.index('/* ---- small helpers')]
rx=s[s.index('static void rf_audio('):s.index('/* Transmit on:')]
tx=s[s.index('static uint32_t tx_start('):s.index('static uint32_t fmw_off')]
modes=s[s.index('static uint32_t receive_mode('):s.index('static uint32_t tx_band_ok(')]
pre=r'''#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#define GPIOC 0x48000800u
#define GPIOA 0x48000000u
#define PUPDR 0x0Cu
#define MODER 0u
#define BRR 0x28u
#define BSRR 0x18u
#define RX_A 1u
#define RX_B 8u
#define TX_A 2u
#define TX_B 4u
#define SPK 16u
#define LAMP 128u
#define TXLED 64u
#define RF_SCK (1u<<13)
#define RF_SDA (1u<<14)
#define RF_SCN (1u<<15)
static uint32_t gpio[32];
#define R32(a) gpio[((a)&0x7Fu)>>2]
static uint16_t regs[128],chip;
static unsigned writes,allowed=1;
static uint32_t rf_read(uint32_t r){uint32_t v=r?regs[r]:chip;return (R32(GPIOC+PUPDR)&(1u<<28))?v:v&0x7FFFu;}
static void rf_write(uint32_t r,uint32_t v){assert(r<128);regs[r]=(uint16_t)v;writes++;}
static void make_output(uint32_t a,uint32_t b){(void)a;(void)b;}
static void delay_ms(uint32_t n){(void)n;}
static uint32_t udiv(uint32_t n,uint32_t d,uint32_t *r){*r=n%d;return n/d;}
static uint32_t freq=14858750u,sql=2,mode,ch,rxm,poc_active,tsq,tone_lost,is_open,hi,lo,dw_phase,scanning,tx_plain_,txing,tx_scans,txp;
static const uint16_t pa_set[]={0x28D7,0x50FF,0x80FF};
enum {M_CH,M_VFO};
#include "chans.h"
#define chans chtab_.c
/* MODE_HELPERS */
static uint32_t cur_tone(void){return 0;}
static uint32_t tx_tone(void){return 0;}
static uint32_t tx_freq(void){return freq;}
static uint32_t tx_ok(void){return allowed;}
static uint32_t signalling_ok(void){return 0;}
static void t_bg_stop(void){}
#include "tx_audio.h"
'''
checks=r'''
static void check(uint16_t id){
 memset(regs,0,sizeof regs);chip=id;freq=14858750;mode=M_VFO;rxm=1;sql=2;sq_classic=0;aud_lv=0;mic_gain=18;
 rf_start();assert(rf_chip==id&&cp4819==(id==0x4819));
 assert(regs[0x10]==(cp4819?0x007A:0x0318));assert(regs[0x7D]==(cp4819?0xE940:0xE912));
 rf_tune();assert(regs[0x37]==(cp4819?0x1F0F:0x9F1F));assert(regs[0x30]==0xBFF1);
 assert(regs[0x4F]==(cp4819?0x302F:0x2827));assert(regs[0x78]==0x6B6A);assert(regs[0x48]==0xB289);
 if(cp4819){assert(regs[0x1A]==0xAF28&&regs[0x40]==0x375C);}
 R32(GPIOC+PUPDR)=0xA0000000u;assert(rf_read_up(0x30)==0xBFF1);assert(R32(GPIOC+PUPDR)==0xA0000000u);R32(GPIOC+PUPDR)=0;
 regs[0x0C]=2;assert(sq_seen(0));regs[0x0C]=0;assert(!sq_seen(511));sq_classic=1;assert(sq_seen(102));assert(!sq_seen(101));sq_classic=0;
 allowed=0;unsigned old=writes;assert(!tx_start()&&writes==old);allowed=1;
 assert(tx_start());assert(regs[0x30]==0xC1FE&&regs[0x36]==pa_set[0]);
 if(cp4819){assert(regs[0x37]==0x1D0F&&regs[0x40]==0x34EA&&regs[0x50]==0x3B18&&rf_band==255);}
 tx_stop();assert(!txing&&regs[0x30]==0xBFF1);if(cp4819)assert(regs[0x40]==0x375C);
 rxm=2;rf_tune();assert(regs[0x43]==0x4048);rxm=3;rf_tune();rf_audio(1);assert(regs[0x47]==(cp4819?0x6740:0x6142));
 if(!cp4819)assert(regs[0x42]==0x6F5C&&regs[0x2B]==0x0500);
 rxm=1;rf_tune();if(!cp4819)assert(regs[0x42]==0x6B5A&&!regs[0x2B]);
 aud_lv=2;rf_tune();assert(regs[0x48]==0xB28F);
}
int main(void){
 assert(!rf_repairs);check(0x4819);check(0x4829);check(0x1234);assert(!cp4819);
 mode=M_CH;for(ch=0;ch<chtab_.n&&((chans[ch].flags>>4)&3u)!=3u;ch++);assert(ch<chtab_.n);assert(is_am());poc_active=1;assert(receive_mode()==1&&!is_am());poc_active=0;assert(is_am());
 cp4819=1;rf_band=255;rf_freq(22200000);assert(regs[0x1A]==0x3F48&&regs[0x40]==0x38F0);
 rf_freq(26000000);assert(regs[0x1A]==0x9F30&&regs[0x40]==0x385C);
 rf_freq(47642500);assert(regs[0x1A]==0x2F50&&regs[0x40]==0x39F0);
 printf("Radio port: both chip IDs, unknown-ID fallback, full-bit diagnostics, band words, squelch, audio, TX gate and return-to-RX pass\n");
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'radio.c').write_text(pre.replace('/* MODE_HELPERS */',modes)+seq+'\n#include "radio_chip.h"\n#include "radio_squelch.h"\n'+rx+tx+checks)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-I',str(root/'src'),str(p/'radio.c'),'-o',str(p/'radio')],check=True)
 subprocess.run([str(p/'radio')],check=True)
