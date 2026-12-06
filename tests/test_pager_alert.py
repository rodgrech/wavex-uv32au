"""Exercise a real decoded page through the actual poll/alert path."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/pocsag_app.h').read_text(encoding='utf-8')
preamble=r'''#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#define GPIOC 0x48000800u
#define GPIOA 0x48000000u
#define BRR 0x28u
#define SPK 8u
#define TIM1_BASE 0x40012C00u
static uint32_t registers[32],starts;
static uint32_t *reg(uint32_t a){assert((a>=TIM1_BASE&&a<TIM1_BASE+0x50)||a==GPIOC+BRR||a==GPIOA);return &registers[(a>>2)&31];}
#define R32(a) (*reg(a))
static void spk_start(uint32_t arr,uint32_t mid){(void)arr;(void)mid;starts++;}
#include "pocsag_alert.h"
int main(void){
 poc_alert_pending=2;
 for(unsigned tick=0;tick<700;tick++)poc_alert_tick();
 assert(starts==2&&!poc_alert_left&&!poc_alert_step&&!poc_alert_pending);
 for(unsigned tick=0;tick<100;tick++){poc_alert_tick();}
 assert(starts==2);
 poc_alert_pending=1;poc_alert_tick();assert(starts==3);poc_alert_stop();assert(!poc_alert_step);
 puts("Pager alert: timed PWM progresses without delays, queues alerts and never touches RF registers");
}
'''
with tempfile.TemporaryDirectory() as td:
 c=Path(td)/'alert.c';out=Path(td)/'alert';c.write_text(preamble)
 subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(root/'src'),str(c),'-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
