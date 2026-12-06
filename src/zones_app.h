/* Quick access to existing saved AU channel groups. No new channel format. */
static uint32_t zone_pick;
static uint32_t zone_count(uint32_t z)
{
    uint32_t n=0;
    for(uint32_t i=0;i<NCHAN;i++) if(chans[i].f && (!z || channel_zone(i)==z)) n++;
    return n;
}
static uint32_t zone_select(uint32_t z)
{
    if(z>=ZONE_COUNT) return 0;
    uint32_t first=NCHAN;
    for(uint32_t i=0;i<NCHAN;i++)
        if(chans[i].f && (!z || channel_zone(i)==z)) {first=i;break;}
    if(first==NCHAN) return 0;
    zone=z;
    if(ch>=NCHAN || !chans[ch].f || !zone_has(ch)) ch=first;
    scanning=scan_back=dual=0;
    return 1;
}
/* Advance one populated zone; a rotary burst is retuned once by the caller. */
static void zone_rotate(uint32_t forward)
{
    uint32_t next=zone;
    for(uint32_t tries=0;tries<ZONE_COUNT;tries++) {
        next=forward?(next+1u<ZONE_COUNT?next+1u:0):(next?next-1u:ZONE_COUNT-1u);
        if(zone_select(next)) return;
    }
}
static void zones_draw(void)
{
    tool_bar("ZONES");
    for(uint32_t z=0;z<ZONE_COUNT;z++) {
        uint32_t y=52u+z*32u,bg=z==zone_pick?C_SELR:C_TILE;
        lcd_rect(12,y-3u,216,29,bg);
        ln_clear(19);ln[0]=(char)('1'+z);ln[1]=z==zone?'*':' ';
        ln_str(3,zone_names[z]);text(&F_MED,18,y,ln,C_TEXT,bg);
        ln_clear(4);ln_num(0,zone_count(z),3,' ');
        text(&F_S8,194,y+3u,ln,C_DIM,bg);
    }
    text_c(&F_S8,266,"UP/DOWN: pick   OK: use",C_DIM,C_BG);
    text_c(&F_S8,286,"1-6: select zone",C_DIM,C_BG);
    text_c(&F_S8,306,"BACK: cancel",C_DIM,C_BG);
}
static void zones_open(void)
{
    zone_pick=zone;in_menu=SCR_ZONES;zones_draw();
}
static void zones_key(uint32_t k)
{
    uint32_t d=k<20u?digit_of[k]:0xFFu;
    if(k==K_BACK) {home_draw();return;}
    if(k==K_UP) zone_pick=zone_pick?zone_pick-1u:ZONE_COUNT-1u;
    else if(k==K_DOWN) zone_pick=zone_pick+1u<ZONE_COUNT?zone_pick+1u:0;
    else if(k==K_OK || (d>=1u&&d<=ZONE_COUNT)) {
        if(d>=1u&&d<=ZONE_COUNT) zone_pick=d-1u;
        if(zone_select(zone_pick)) {set_mode(M_CH);before_fm=M_CH;home_draw();return;}
    } else return;
    zones_draw();
}
