/* Settings > Bluetooth > Name: explicit multi-tap editing and verified apply. */
static char bt_edit_name[16];
static uint32_t bt_edit_key;
static const char *bt_edit_note;
static void bt_name_editor_draw(void)
{
    lcd_clear();text_c(&F_MED,24,"Bluetooth name",C_TEXT,C_BG);
    text_c(&F_MED,80,bt_edit_name[0]?bt_edit_name:"(empty)",C_CYAN,C_BG);
    text_c(&F_S8,128,"2-9: letters  0: space/0",C_DIM,C_BG);
    text_c(&F_S8,150,"1: - _ 1   #: next letter",C_DIM,C_BG);
    text_c(&F_S8,172,"*: delete   BACK: cancel",C_DIM,C_BG);
    text_c(&F_S8,194,"OK: apply (15 chars max)",C_DIM,C_BG);
    text_c(&F_S8,232,"Disconnect Bluetooth first",C_DIM,C_BG);
    if(bt_edit_note) text_c(&F_S8,270,bt_edit_note,C_ORNG,C_BG);
}
static void bt_name_editor_open(void)
{
    for(uint32_t i=0;i<16u;i++) bt_edit_name[i]=bt_name[i];
    bt_edit_key=99;bt_edit_note=0;bt_editing=1;bt_name_editor_draw();
}
static void bt_name_editor_key(uint32_t k)
{
    uint32_t d=k<20u?digit_of[k]:0xFFu,n=0;
    while(n<15u && bt_edit_name[n]) n++;
    bt_edit_note=0;
    if(k==K_BACK) {bt_editing=0;bt_page_draw();return;}
    if(k==K_OK) {
        bt_edit_note="Applying...";bt_name_editor_draw();
        uint32_t result=bt_module_rename(bt_edit_name);
        static const char *const note[]={"Name verified after restart","Use 1-15 letters/digits",
            "Turn Bluetooth on first","Disconnect PC/phone first","Module did not answer",
            "Rename not verified"};
        bt_edit_note=note[result];
    } else if(k==K_STAR) {if(n)bt_edit_name[n-1u]=0;bt_edit_key=99;}
    else if(k==K_HASH || k==K_P1) bt_edit_key=99;
    else if(d<10u) {
        const char *chars=d==0u?" 0":d==1u?"-_1":t_taps[d];
        if(bt_edit_key==d && n) {
            uint32_t i=0;while(chars[i] && chars[i]!=bt_edit_name[n-1u]) i++;
            bt_edit_name[n-1u]=chars[i]&&chars[i+1u]?chars[i+1u]:chars[0];
        } else if(n<15u) {bt_edit_name[n]=chars[0];bt_edit_name[n+1u]=0;}
        bt_edit_key=d;
    } else return;
    bt_name_editor_draw();
}
