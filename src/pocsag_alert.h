/* Nonblocking local PWM alert. Never disables or retunes the RF receiver. */
static uint32_t poc_alert_left,poc_alert_step,poc_alert_pending;
static void poc_alert_stop(void)
{
    R32(GPIOC+BRR)=SPK;
    R32(TIM1_BASE+0x00)=0;R32(TIM1_BASE+0x44)=0;
    R32(GPIOA+0x00)&=~(3u<<22);
    poc_alert_left=poc_alert_step=0;
}
static void poc_alert_tick(void)
{
    static const uint16_t period[]={1515,0,1135,0,1515,1135};
    static const uint8_t duration[]={45,15,70,60,45,70}; /* 2 ms ticks */
    if(poc_alert_left && --poc_alert_left) return;
    if(!poc_alert_step) {
        if(!poc_alert_pending)return;
        poc_alert_pending--;spk_start(1515,758);
        R32(TIM1_BASE+0x28)=47; /* 96 MHz / 48 = 2 MHz PWM timebase */
        R32(TIM1_BASE+0x14)=1;poc_alert_step=1;
    } else if(poc_alert_step==6u) {poc_alert_stop();return;}
    else poc_alert_step++;
    uint32_t p=period[poc_alert_step-1u];
    if(p) {R32(TIM1_BASE+0x2C)=p;R32(TIM1_BASE+0x40)=(p+1u)>>1;}
    else R32(TIM1_BASE+0x40)=0;
    poc_alert_left=duration[poc_alert_step-1u];
}
