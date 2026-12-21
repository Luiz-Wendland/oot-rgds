#include "platform_ui.h"
#include "dobra_frame.h"
#include <stdio.h>

extern int gPortInCutscene,gPortMenuInput;

static void settings_button_pixels(uint8_t *rgba){
    static const unsigned char font[6][7]={
        {14,17,16,14,1,17,14},{31,16,16,30,16,16,31},{31,4,4,4,4,4,4},
        {14,4,4,4,4,4,14},{17,25,21,19,17,17,17},{14,17,16,23,17,17,14}
    };
    for(int y=0;y<20;y++)for(int x=0;x<82;x++){
        uint8_t *p=rgba+((size_t)y*320+x)*4;p[0]=32;p[1]=50;p[2]=61;p[3]=255;
    }
    const char *label="SETTINGS";
    for(int c=0;label[c];c++){
        int glyph=label[c]=='S'?0:label[c]=='E'?1:label[c]=='T'?2:
            label[c]=='I'?3:label[c]=='N'?4:5;
        for(int y=0;y<7;y++)for(int x=0;x<5;x++)if(font[glyph][y]&(1u<<(4-x))){
            uint8_t *p=rgba+((size_t)(6+y)*320+7+c*8+x)*4;p[0]=242;p[1]=237;p[2]=216;p[3]=255;
        }
    }
}
static int settings_button_hit(int x,int y){return x>=0&&x<82&&y>=0&&y<20;}

static int button_visible(const struct RgdsPlatformUi *u,int fallback){return !u->settings.menu.open&&fallback;}
void rgds_ui_clear_navigation(struct RgdsUiNavigation *n){n->armed=0;n->previous=0;n->repeat_at=0;}
void rgds_ui_begin(struct RgdsPlatformUi *u){
    u->button_drawn=0;u->settings_contact=-1;u->needs_present=0;
    rgds_ui_clear_navigation(&u->menu_input);u->menu_input.release_pending=0;
}
void rgds_ui_init_panels(struct RgdsPlatformUi *u){
    rgds_panel_init(&u->panel);rgds_touch_reset(&u->touch);rgds_settings_panel_reset(&u->settings);
    u->panel.show_enemy_hp=rgds_settings_get(RGDS_ENEMY_HP);
    u->panel.map_zoom=rgds_settings_get(RGDS_MAP_ZOOM);
}
void rgds_ui_cancel_touch(struct RgdsPlatformUi *u){rgds_touch_reset(&u->touch);rgds_settings_panel_cancel_touch(&u->settings);}
void rgds_ui_reset_input(struct RgdsPlatformUi *u){rgds_ui_cancel_touch(u);u->settings_contact=-1;rgds_ui_clear_navigation(&u->menu_input);}
int rgds_ui_is_open(const struct RgdsPlatformUi *u){return u->settings.menu.open;}
int rgds_ui_open(struct RgdsPlatformUi *u){
    if(u->settings.menu.open)return 0;
    rgds_settings_menu_open(&u->settings.menu);
    rgds_ui_clear_navigation(&u->menu_input);u->menu_input.release_pending=1;
    u->settings.swallow_contact=u->touch.held;u->touch.queued=0;u->needs_present=1;
    fprintf(stderr,"[settings-menu] opened\n");return 1;
}
unsigned rgds_ui_menu_edges(struct RgdsUiNavigation *n,unsigned buttons,unsigned raw,int hotkey_held,uint64_t now){
    unsigned edge=0;
    /* The opening chord must become neutral before navigation. */
    if(!n->armed){
        if(!raw&&!hotkey_held){n->armed=1;n->previous=0;}
    }else{
        edge=buttons&~n->previous;
        unsigned repeat=buttons&63u;
        if(edge&63u)n->repeat_at=now+UINT64_C(350000000);
        else if(repeat&&n->repeat_at&&now>=n->repeat_at){
            edge|=repeat;n->repeat_at=now+UINT64_C(90000000);
        }
        if(!repeat)n->repeat_at=0;
        n->previous=buttons;
    }
    return edge;
}
void rgds_ui_menu_navigate(struct RgdsPlatformUi *u,unsigned edge){
    if(!edge)return;
    /* Physical input wins arbitration; discard stale touch before editing. */
    if(u->touch.held||u->touch.queued||u->settings.gesture_active){
        rgds_settings_panel_cancel_touch(&u->settings);
        u->settings.swallow_contact=u->touch.held;u->touch.queued=0;
    }
    int cat_d=(edge&32u)?1:(edge&16u)?-1:0;
    int row_d=(edge&2u)?1:(edge&1u)?-1:0;
    int val_d=(edge&8u)?1:(edge&4u)?-1:0;
    int act=(edge&256u)?1:(edge&128u)?2:(edge&64u)?5:0;
    rgds_settings_menu_nav(&u->settings.menu,cat_d,row_d,val_d,act,
                           rgds_settings_default_path(),rgds_settings_validate_candidate,NULL);
}
void rgds_ui_release_gate(struct RgdsUiNavigation *n,unsigned raw,int hotkey_held){if(!raw&&!hotkey_held)n->release_pending=0;}
int rgds_ui_mouse(struct RgdsPlatformUi *u,int x,int y,int ww,int wh,int w,int h,int fallback){
    int lx,ly;
    DobraLayout layout;const DobraLayer layer={1,320,240,0};
    if(ww>0&&wh>0&&x>=0&&x<ww&&y>=0&&y<wh&&
       dobra_layout(w,h,w,h/2,&layer,&layer,&layout)&&
       dobra_touch_map(layout.lower,x*w/ww,y*h/wh,320,240,0,&lx,&ly)){
        if(button_visible(u,fallback)&&settings_button_hit(lx,ly))return rgds_ui_open(u);
        if(u->settings.menu.open){
            rgds_touch_bottom(&u->touch,RGDS_TOUCH_DOWN,-2,lx,ly);
            rgds_touch_bottom(&u->touch,RGDS_TOUCH_UP,-2,lx,ly);
        }
    }
    return 0;
}
struct RgdsUiTouchResult rgds_ui_finger(struct RgdsPlatformUi *u,int event,int64_t contact,
                                       double nx,double ny,int w,int h,int fallback){
    struct RgdsUiTouchResult r={0};int x,y;
    if(u->settings_contact==contact){
        if(event==RGDS_TOUCH_UP)u->settings_contact=-1;
        r.swallowed=1;return r;
    }
    if(dobra_touch_pixel((DobraRect){0,0,w,h},nx,ny,&x,&y)){
        r.accepted=rgds_touch_stacked(&u->touch,event,contact,x,y,w,h);
        if(r.accepted&&event==RGDS_TOUCH_DOWN&&button_visible(u,fallback)&&settings_button_hit(u->touch.tap_x,u->touch.tap_y)){
            r.opened=rgds_ui_open(u);u->settings_contact=contact;
            rgds_ui_cancel_touch(u);r.swallowed=1;
        }
    }else if(event==RGDS_TOUCH_UP||event==RGDS_TOUCH_MOVE)
        r.accepted=rgds_touch_bottom(&u->touch,event,contact,-1,-1);
    return r;
}
void rgds_ui_script_tap(struct RgdsPlatformUi *u,int x,int y){
    rgds_touch_reset(&u->touch);
    if(x>=0){
        rgds_touch_bottom(&u->touch,RGDS_TOUCH_DOWN,1,x,y);
        rgds_touch_bottom(&u->touch,RGDS_TOUCH_UP,1,x,y);
    }
}
int rgds_ui_owns_tick(struct RgdsPlatformUi *u,int hotkey_owned){
    if(hotkey_owned){rgds_touch_reset(&u->touch);return 1;}
    return rgds_settings_panel_input(&u->settings,&u->touch,rgds_settings_default_path());
}
void rgds_ui_clear_game_requests(void){
    gPortTouchOcarina=gPortTouchBoots=0;gPortTouchPage=-1;gPortFloorReq=-1;
    gPortTouchAssignC=-1;gPortTouchAssignSlot=-1;gPortTouchEquip=-1;
}
uint16_t rgds_ui_poll_game(struct RgdsPlatformUi *u,uint16_t buttons,int owned){
    if(owned){
        struct RgdsTouch neutral;rgds_touch_reset(&neutral);
        (void)rgds_panel_poll(&u->panel,&neutral,0);rgds_ui_clear_game_requests();return 0;
    }
    return rgds_panel_poll(&u->panel,&u->touch,buttons);
}
void rgds_ui_persist_map_zoom(struct RgdsPlatformUi *u){
    if(u->panel.map_zoom_dirty){
        u->panel.map_zoom_dirty=0;rgds_settings_set(RGDS_MAP_ZOOM,u->panel.map_zoom);
        (void)rgds_settings_save(rgds_settings_default_path());
    }
}
int rgds_ui_draw(struct RgdsPlatformUi *u,int fallback){
    int game_changed=rgds_panel_draw(&u->panel);
    int changed=rgds_settings_panel_draw(&u->settings,u->panel.rgba,game_changed);
    if(button_visible(u,fallback)!=u->button_drawn){changed=1;u->button_drawn=button_visible(u,fallback);}
    if(u->button_drawn)settings_button_pixels(u->settings.rgba);
    return changed;
}
void rgds_ui_draw_restore(struct RgdsPlatformUi *u,int fallback){
    (void)rgds_panel_draw(&u->panel);(void)rgds_settings_panel_draw(&u->settings,u->panel.rgba,1);
    u->button_drawn=button_visible(u,fallback);
    if(u->button_drawn)settings_button_pixels(u->settings.rgba);
}
int rgds_ui_reset_scene(struct RgdsPlatformUi *u,int fallback){
    gPortMinimap.tex=NULL;gPortHudIconSeg=NULL;gPortInCutscene=0;gPortMenuInput=0;
    rgds_ui_clear_game_requests();gPortFloorMap.numFloors=0;gPortFloorMap.mapSlot=-1;gPortFloorMap.tex=NULL;
    rgds_ui_reset_input(u);u->menu_input.release_pending=0;
    rgds_panel_init(&u->panel);rgds_settings_panel_reset(&u->settings);
    int game_changed=rgds_panel_draw(&u->panel);
    if(!rgds_settings_panel_draw(&u->settings,u->panel.rgba,game_changed))return 0;
    u->button_drawn=button_visible(u,fallback);
    if(u->button_drawn)settings_button_pixels(u->settings.rgba);
    return 1;
}
void rgds_ui_probe(struct RgdsPlatformUi *u){rgds_panel_probe(&u->panel,&u->touch);u->touch.queued=0;}
const uint8_t *rgds_ui_pixels(const struct RgdsPlatformUi *u){return u->settings.rgba;}
