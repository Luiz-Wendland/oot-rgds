#include "rgds_settings_panel.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#define RGDS_MENU_FONT_BITMAP
#include "rgds_menu_font.h"
static void fill(void *ctx,int x,int y,int w,int h,unsigned rgb){
    struct RgdsSettingsPanel *p=ctx;
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        int xx=x+i,yy=y+j;if(xx<0||xx>=320||yy<0||yy>=240)continue;
        uint8_t *q=p->rgba+((unsigned)yy*320u+(unsigned)xx)*4u;
        q[0]=(uint8_t)(rgb>>16);q[1]=(uint8_t)(rgb>>8);q[2]=(uint8_t)rgb;q[3]=255;
    }
}
static void draw_text(void *ctx,int x,int y,const char *s,unsigned rgb,int scale){
    struct RgdsSettingsPanel *p=ctx;
    for(;*s;s++){
        unsigned g=rgds_menu_char((unsigned char)*s),w=rgds_menu_width[g],off=rgds_menu_offset[g];
        for(unsigned j=0;j<RGDS_MENU_FONT_HGT;j++)for(unsigned i=0;i<w;i++){
            unsigned a=rgds_menu_alpha[off+j*w+i];if(!a)continue;
            for(int dy=0;dy<scale;dy++)for(int dx=0;dx<scale;dx++){
                int xx=x+(int)i*scale+dx,yy=y+(int)j*scale+dy;
                if(xx<0||xx>=320||yy<0||yy>=240)continue;
                uint8_t *q=p->rgba+((unsigned)yy*320u+(unsigned)xx)*4u;
                q[0]=(uint8_t)((((rgb>>16)&255u)*a+q[0]*(255-a)+127)/255);
                q[1]=(uint8_t)((((rgb>>8)&255u)*a+q[1]*(255-a)+127)/255);
                q[2]=(uint8_t)(((rgb&255u)*a+q[2]*(255-a)+127)/255);q[3]=255;
            }
        }
        x+=(int)w*scale;
    }
}
/* Flat, opaque pixel UI: readable over any underlying game frame. */
static const struct RgdsSettingsPainter painter={fill,draw_text};
void rgds_settings_panel_reset(struct RgdsSettingsPanel *p){memset(p,0,sizeof *p);memset(p->last,0xff,sizeof p->last);}
void rgds_settings_panel_cancel_touch(struct RgdsSettingsPanel *p){
    p->gesture_active=p->gesture_kind=p->swallow_contact=0;
}
int rgds_settings_panel_input(struct RgdsSettingsPanel *p,struct RgdsTouch *t,const char *path){
    if(!p->menu.open){
        if(p->gesture_active||p->swallow_contact){
            p->gesture_active=0;p->swallow_contact=t->held;t->queued=0;return 1;
        }
        return 0;
    }
    if(p->swallow_contact){
        t->queued=0;if(!t->held)p->swallow_contact=0;return 1;
    }
    if(t->queued){
        p->gesture_active=1;p->gesture_x=t->tap_x;p->gesture_y=t->tap_y;
        p->gesture_scroll=p->menu.scroll;p->gesture_kind=0;
        if(p->menu.mapping_active||p->menu.restore_pending)p->gesture_kind=0;
        else if(t->tap_x>=286&&t->tap_y>=78&&t->tap_y<150)p->gesture_kind=2;
        else if(t->tap_x>=RGDS_MENU_LIST_X&&t->tap_x<RGDS_MENU_LIST_X+RGDS_MENU_LIST_W&&
                t->tap_y>=RGDS_MENU_LIST_Y&&t->tap_y<RGDS_MENU_LIST_Y+RGDS_MENU_VISIBLE_ROWS*RGDS_MENU_ROW_H)
            p->gesture_kind=rgds_settings_menu_slider_at(&p->menu,t->tap_x,t->tap_y)?3:1;
        t->queued=0;
    }
    if(!p->gesture_active)return 1;
    int x=t->x,y=t->y;
    if(x>=0&&y>=0&&t->moved){
        int dx=x-p->gesture_x,dy=y-p->gesture_y;
        if(p->gesture_kind==2){
            int yy=y<78?78:y>149?149:y;
            rgds_settings_menu_tap(&p->menu,300,yy,path,rgds_settings_validate_candidate,NULL);
        }else if(p->gesture_kind==4||((p->gesture_kind==1||p->gesture_kind==3)&&abs(dy)>=abs(dx)&&abs(dy)>=6)){
            /* Lock the vertical axis for this contact, including reversals. */
            p->gesture_kind=4;
            rgds_settings_menu_scroll_to(&p->menu,p->gesture_scroll-dy/RGDS_MENU_ROW_H);
        }else if(!t->held&&p->gesture_kind==3&&abs(dx)>abs(dy)&&
                 rgds_settings_menu_slider_at(&p->menu,p->gesture_x,p->gesture_y)){
            int xx=x<168?168:x>239?239:x;
            rgds_settings_menu_tap(&p->menu,xx,p->gesture_y,path,rgds_settings_validate_candidate,NULL);
        }
    }
    if(!t->held){
        /* Click on release, never on initial contact. A swipe cannot change a toggle. */
        if(!t->moved&&x>=0&&y>=0)
            rgds_settings_menu_tap(&p->menu,p->gesture_x,p->gesture_y,path,rgds_settings_validate_candidate,NULL);
        p->gesture_active=0;
    }
    return 1;
}
int rgds_settings_panel_draw(struct RgdsSettingsPanel *p,const uint8_t *game,int game_changed){
    struct RgdsCapabilities caps=rgds_settings_get_capabilities();
    if(p->visible&&p->menu.open==p->drawn_menu.open){
        if(!p->menu.open&&!game_changed)return 0;
        if(p->menu.open&&!memcmp(caps.enabled,p->drawn_caps.enabled,sizeof caps.enabled)&&
           !memcmp(&p->menu,&p->drawn_menu,sizeof p->menu))return 0;
    }
    if(p->menu.open){memcpy(p->rgba,game,sizeof p->rgba);rgds_settings_menu_draw(&p->menu,&painter,p);}
    else memcpy(p->rgba,game,sizeof p->rgba);
    int changed=!p->visible||memcmp(p->rgba,p->last,sizeof p->rgba)!=0;
    if(changed)memcpy(p->last,p->rgba,sizeof p->rgba);
    p->visible=1;p->drawn_menu=p->menu;p->drawn_caps=caps;return changed;
}
