#include "rgds_panel.h"
#include "dobra_frame.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
/* Defined by the Linux platform in place of 3ds_main.c. The donor game
 * exports these serials/requests under its native platform guard. */
extern unsigned gPortPlaySerial;
extern int gPortInCutscene,gPortMenuInput;
extern const unsigned char *Port_GetItemIcon(int itemId);

enum {
    PAD_VIEW, PAD_OCARINA, PAD_LEFT, PAD_DOWN, PAD_RIGHT, PAD_BOOTS,
    PAD_TAB_MAP, PAD_TAB_ITEMS, PAD_TAB_GEAR, PAD_TAB_QUEST, PAD_COUNT
};
struct Pad { int x,y,w,h;const char *label;uint16_t button;int page; };
static const struct Pad pads[PAD_COUNT]={
    {4,4,56,52,"VIEW",0x0008,-1},
    {4,184,56,52,"OCARINA",0,-1},
    {260,4,56,56,"Y",0x0002,-1},
    {260,64,56,56,"I",0x0004,-1},
    {260,124,56,56,"X",0x0001,-1},
    {260,184,56,52,"BOOTS",0,-1},
    {66,208,45,30,"MAP",0,PANEL_PAGE_MAP},
    {113,208,45,30,"ITEMS",0,PANEL_PAGE_ITEMS},
    {160,208,45,30,"GEAR",0,PANEL_PAGE_GEAR},
    {207,208,47,30,"QUEST",0,PANEL_PAGE_QUEST}
};
/* Match the donor's floor list interaction within the existing 320x240
 * central map area. Keep the N64 touch/START buttons independent. */
enum {MAP_X=66,MAP_Y=34,MAP_W=RGDS_MAP_BASE_W,MAP_H=RGDS_MAP_BASE_H,
      FLOOR_W=24,FLOOR_H=16,FLOOR_INSET=34};
static int floor_btn_y(int k,int n){return MAP_Y+(MAP_H-n*(FLOOR_H+3)+3)/2+k*(FLOOR_H+3);}
static int floor_list_valid(const PortFloorMap *f){
    unsigned slots=0;
    if(f->numFloors<0||f->numFloors>PORT_FLOOR_MAX)return 0;
    for(int i=0;i<f->numFloors;i++){
        unsigned slot=f->slot[i],label=f->label[i];
        if(slot>=PORT_FLOOR_MAX||label<1||label>16||(slots&(1u<<slot)))return 0;
        slots|=1u<<slot;
    }
    return f->numFloors;
}
static int floor_index(const struct RgdsPanel *p,int slot){
    for(int i=0;i<p->floor_count;i++)if(p->floor_snapshot.slot[i]==slot)return i;
    return -1;
}
static void floor_select(struct RgdsPanel *p,int slot){
    if(p->floor_view!=slot){p->map_dirty=1;p->floor_ready=0;p->floor_snapshot.tex=NULL;}
    p->floor_view=slot;
    p->floor_requested_serial=gPortFloorMap.serial;
    gPortFloorReq=slot;
}
static void floor_tap(struct RgdsPanel *p,int x,int y){
    for(int k=0;k<p->floor_count;k++){
        int by=floor_btn_y(k,p->floor_count);
        if(x>=MAP_X+5&&x<MAP_X+5+FLOOR_W&&y>=by&&y<by+FLOOR_H){
            int slot=p->floor_snapshot.slot[k];
            floor_select(p,p->floor_view==slot?-1:slot);
            return;
        }
    }
    if(p->floor_view>=0&&x>=MAP_X+FLOOR_INSET&&x<MAP_X+MAP_W&&y>=MAP_Y&&y<MAP_Y+MAP_H)
        floor_select(p,-1);
}
static int hit(int x,int y){for(int i=0;i<PAD_COUNT;i++){const struct Pad *p=pads+i;if(x>=p->x&&x<p->x+p->w&&y>=p->y&&y<p->y+p->h)return i;}return -1;}
void rgds_touch_reset(struct RgdsTouch *t){memset(t,0,sizeof *t);t->contact=-1;}
int rgds_touch_bottom(struct RgdsTouch *t,int event,int64_t contact,int x,int y){
    int inside=x>=0&&x<320&&y>=0&&y<240;
    if(event==RGDS_TOUCH_DOWN){if(!inside||t->held||t->queued)return 0;t->held=t->queued=1;t->moved=0;t->contact=contact;t->x=t->tap_x=x;t->y=t->tap_y=y;return 1;}
    if(!t->held||t->contact!=contact)return 0;
    if(event==RGDS_TOUCH_MOVE||event==RGDS_TOUCH_UP){
        if(!inside||abs(x-t->tap_x)>5||abs(y-t->tap_y)>5)t->moved=1;
        t->x=inside?x:-1;t->y=inside?y:-1;
        if(event==RGDS_TOUCH_UP){t->held=0;t->contact=-1;}
        return 1;
    }return 0;
}
int rgds_touch_stacked(struct RgdsTouch *t,int event,int64_t contact,int x,int y,int w,int h){
    if(w<4||h<8||w>16384||h>16384)return 0;
    DobraLayout layout;
    const DobraLayer image={1,320,240,0};
    int lx,ly;
    if(!dobra_layout(w,h,w,h/2,&image,&image,&layout)||
       !dobra_touch_map(layout.lower,x,y,320,240,0,&lx,&ly))
        return rgds_touch_bottom(t,event,contact,-1,-1);
    return rgds_touch_bottom(t,event,contact,lx,ly);
}
/* Small process-owned snapshot; it survives the existing unconditional
 * platform scene reset. No game pointers or map/scene data live here. */
static unsigned session_epoch;
static struct {
    int open,valid;
    unsigned save_notice_ticks;
    PortHudInfo hud;
    unsigned icon_mask;
    uint8_t icon_bytes[6][4096];
} session;
void PortRgds_HudSessionBegin(void){
    memset(&session,0,sizeof session);session_epoch++;
    session.open=1;
    Port_GetHudInfo(&session.hud);
    session.hud.keys=-1; /* Interface_Draw has not exported this scene. */
    session.valid=session.hud.valid;
}
void PortRgds_HudSessionEnd(void){
    if(session.open){memset(&session,0,sizeof session);session_epoch++;}
}
void rgds_panel_autosave_result(int durable){
    if(durable&&session.open)session.save_notice_ticks=40; /* 2 seconds at 20 Hz */
}
static void age(unsigned *last,unsigned *value,unsigned now){if(now!=*last){*last=now;*value=0;}else if(*value<1000)(*value)++;}
void rgds_panel_init(struct RgdsPanel *p){
    int save_zoom=p->map_zoom,save_enemy_hp=p->show_enemy_hp;
    memset(p,0,sizeof *p);p->held_pad=-1;
    p->map_zoom=save_zoom;p->show_enemy_hp=save_enemy_hp;
    p->selected_item_slot=-1;p->drawn_selected_slot=-1;
    p->last_link_age=-1;
    /* A reset retires the previous gamestate, not the process-wide counters.
     * Only a subsequent export may establish a live game/HUD/map. */
    p->play_serial=gPortPlaySerial;p->hud_serial=gPortHudSerial;
    p->map_serial=gPortMinimap.serial;p->floor_serial=gPortFloorMap.serial;
    p->play_age=p->hud_age=p->map_age=p->floor_age=1000;p->floor_view=-1;p->map_dirty=1;
    memset(p->previous,255,sizeof p->previous);
    p->session_epoch=session_epoch;
    if(session.open&&session.valid){
        p->active=1;p->hud=p->hud_drawn=session.hud;
        p->icon_mask=session.icon_mask;
        memcpy(p->icon_bytes,session.icon_bytes,sizeof p->icon_bytes);
        p->last_link_age=p->hud.linkAge;
    }
}
static void clear_touch_requests(void){
    gPortTouchOcarina=0;gPortTouchBoots=0;gPortTouchPage=-1;
    gPortTouchAssignC=-1;gPortTouchAssignSlot=-1;gPortTouchEquip=-1;
}
void rgds_panel_retire_scene(struct RgdsPanel *p,struct RgdsTouch *t,int keep_hud){
    rgds_touch_reset(t);clear_touch_requests();gPortFloorReq=-1;
    if(!keep_hud)PortRgds_HudSessionEnd();
    rgds_panel_init(p);
}

/* Original OoT age & ownership rules (matching z_kaleido_scope.c & item.h). */
static int item_age_ok(int slot,int linkAge){
    /* linkAge: 1 = child, 0 = adult */
    switch(slot){
    case 0: case 6: case 12: case 14: case 23: return linkAge==1;
    case 3: case 4: case 9: case 10: case 15: case 16: case 22: return linkAge==0;
    default: return 1;
    }
}
static int equip_age_ok(int type,int val,int linkAge){
    if(type==0)return val==1?(linkAge==1):(linkAge==0);
    if(type==1)return val==1?(linkAge==1):val==3?(linkAge==0):1;
    if(type==2||type==3)return val==1?1:(linkAge==0);
    return 0;
}
static int equip_owned(uint16_t mask,int type,int val){
    if(type==0&&val==3)return (mask&((1u<<2)|(1u<<3)))!=0;
    return (mask&(1u<<(type*4+val-1)))!=0;
}
static int equip_item_id(int type,int val,int bgsFlag,uint16_t mask){
    if(type==0){
        if(val==1)return 0x3B;
        if(val==2)return 0x3C;
        return (bgsFlag||!(mask&(1u<<3)))?0x3D:0x55;
    }
    if(type==1)return 0x3E + val - 1;
    if(type==2)return 0x41+val-1;
    if(type==3)return 0x44+val-1;
    return 0xFF;
}

/* Map_Draw deliberately stops exporting in pause: its live DMA buffer
 * becomes the floor-map buffer. Read only a new export; keep an exact
 * owned snapshot for pause, not the borrowed pointer. */
static int same_map(const PortMinimap *a,const PortMinimap *b){
    unsigned ni=a->numIcons,nm=a->numMarks;
    if(ni>2||nm>PORT_MINIMAP_MAX_MARKS||ni!=b->numIcons||nm!=b->numMarks)return 0;
    return a->w==b->w&&a->h==b->h&&a->fmt==b->fmt&&a->r==b->r&&a->g==b->g&&a->b==b->b&&
        (!!a->tex)==(!!b->tex)&&a->x==b->x&&a->y==b->y&&a->compass==b->compass&&
        (!a->compass||(a->playerX==b->playerX&&a->playerY==b->playerY&&a->playerYaw==b->playerYaw&&
                       a->startX==b->startX&&a->startY==b->startY&&a->startYaw==b->startYaw))&&
        !memcmp(a->iconX,b->iconX,ni*sizeof a->iconX[0])&&!memcmp(a->iconY,b->iconY,ni*sizeof a->iconY[0])&&
        !memcmp(a->markX,b->markX,nm*sizeof a->markX[0])&&!memcmp(a->markY,b->markY,nm*sizeof a->markY[0])&&
        !memcmp(a->markType,b->markType,nm*sizeof a->markType[0]);
}
static void snapshot_map(struct RgdsPanel *p){
    if(p->map_age!=0)return;
    const PortMinimap *m=&gPortMinimap;
    if(m->w<=0||m->h<=0||m->w>256||m->h>256||
        (m->tex&&(((unsigned)m->w*m->h)%16||
         (m->fmt!=PORT_MINIMAP_I4&&m->fmt!=PORT_MINIMAP_IA4)))){
        if(p->map_owned)p->map_dirty=1;
        p->map_owned=0;p->map_base_valid=0;p->map_snapshot.tex=NULL;return;
    }
    if(!p->map_owned||!same_map(&p->map_snapshot,m))p->map_dirty=1;
    size_t bytes=(size_t)m->w*m->h/2;
    if(m->tex&&(!p->map_owned||!p->map_snapshot.tex||
        p->map_snapshot.w!=m->w||p->map_snapshot.h!=m->h||
        memcmp(p->map_source,m->tex,bytes))){
        memcpy(p->map_source,m->tex,bytes);p->map_base_valid=0;p->map_dirty=1;
    }
    p->map_snapshot=*m;
    p->map_snapshot.tex=m->tex?p->map_source:NULL;
    p->map_owned=1;
}
static void snapshot_floor(struct RgdsPanel *p){
    if(p->floor_age!=0)return;
    const PortFloorMap *f=&gPortFloorMap;
    PortFloorMap *dst=&p->floor_snapshot;
    int n=floor_list_valid(f);
    if(n!=dst->numFloors||f->curSlot!=dst->curSlot||
        memcmp(f->slot,dst->slot,(size_t)n)||memcmp(f->label,dst->label,(size_t)n))p->map_dirty=1;
    dst->numFloors=n;dst->curSlot=f->curSlot;
    memcpy(dst->slot,f->slot,(size_t)n);memcpy(dst->label,f->label,(size_t)n);
    dst->serial=f->serial;
    if(p->floor_view>=0&&n>0&&f->tex&&f->mapSlot==p->floor_view&&
        f->serial!=p->floor_requested_serial){
        if(!p->floor_ready||f->mapSlot!=dst->mapSlot||f->curRoomIndex!=dst->curRoomIndex||
            memcmp(f->pal,dst->pal,sizeof dst->pal)||memcmp(f->tex,p->floor_source,sizeof p->floor_source)){
            memcpy(p->floor_source,f->tex,sizeof p->floor_source);
            memcpy(dst->pal,f->pal,sizeof dst->pal);
            dst->mapSlot=f->mapSlot;dst->curRoomIndex=f->curRoomIndex;
            p->map_dirty=1;
        }
        dst->tex=p->floor_source;p->floor_ready=1;
    }else if(p->floor_ready){
        p->floor_ready=0;dst->tex=NULL;p->map_dirty=1;
    }
}
static void set_floor_count(struct RgdsPanel *p,int n){
    if(p->floor_count!=n)p->map_dirty=1;
    p->floor_count=n;
}

static int zoom_btn_hit(int x,int y){return x>=222&&x<250&&y>=37&&y<51;}

static void handle_items_tap(struct RgdsPanel *p,int x,int y){
    for(int r=0;r<4;r++)for(int c=0;c<6;c++){
        int cx=71+c*30,cy=40+r*30;
        if(x>=cx&&x<cx+28&&y>=cy&&y<cy+28){
            int slot=r*6+c;
            uint8_t item=p->hud.invItems[slot];
            if(item==0xFF||item==0)return;
            if(!item_age_ok(slot,p->hud.linkAge)){
                p->page_notice=p->hud.linkAge==1?1:2;
                p->selected_item_slot=-1;
                return;
            }
            p->page_notice=0;
            p->selected_item_slot=(p->selected_item_slot==slot)?-1:slot;
            return;
        }
    }
    p->selected_item_slot=-1;p->page_notice=0;
}
static void handle_gear_tap(struct RgdsPanel *p,int x,int y){
    for(int type=0;type<4;type++)for(int val=1;val<=3;val++){
        int cx=128+(val-1)*40,cy=40+type*38;
        if(x>=cx&&x<cx+36&&y>=cy&&y<cy+34){
            if(!equip_owned(p->hud.equipOwned,type,val))return;
            if(!equip_age_ok(type,val,p->hud.linkAge)){
                p->page_notice=p->hud.linkAge==1?1:2;
                return;
            }
            p->page_notice=0;
            gPortTouchEquip=(type<<4)|val;
            return;
        }
    }
}

uint16_t rgds_panel_poll(struct RgdsPanel *p,struct RgdsTouch *t,uint16_t physical){
    if(p->tap_feedback_ticks>0)p->tap_feedback_ticks--;
    if(session.open&&session.save_notice_ticks>0)session.save_notice_ticks--;
    if(p->session_epoch!=session_epoch){
        rgds_panel_init(p);rgds_touch_reset(t);clear_touch_requests();gPortFloorReq=-1;
    }
    gPortTouchPage=-1;
    if(gPortTouchOcarina>0)gPortTouchOcarina--;
    if(gPortTouchBoots>0)gPortTouchBoots--;
    age(&p->play_serial,&p->play_age,gPortPlaySerial);age(&p->hud_serial,&p->hud_age,gPortHudSerial);age(&p->map_serial,&p->map_age,gPortMinimap.serial);
    age(&p->floor_serial,&p->floor_age,gPortFloorMap.serial);
    PortHudInfo now={0};Port_GetHudInfo(&now);
    p->hud_live=session.open&&now.valid&&p->play_age<4;
    if(p->hud_live){
        if(p->hud_age>=4)now.keys=p->active?p->hud.keys:-1;
        if(p->last_link_age>=0&&now.linkAge!=p->last_link_age){
            p->selected_item_slot=-1;p->page_notice=0;p->touch_lockout=1;
            rgds_touch_reset(t);clear_touch_requests();
        }
        p->last_link_age=now.linkAge;
        p->hud=now;p->active=1;
        if(p->hud_age<4)p->hud_navi=gPortHudNavi!=0;
    }
    /* Touch safety: block during cutscenes, dialogues, death, transitions, or stale exports. */
    p->touch_allowed=p->active&&p->hud_live&&!gPortInCutscene&&p->hud.touchSafe;
    p->paused=p->active&&p->play_age<4&&gPortMenuInput>0;
    if(p->active&&p->play_age<4){snapshot_map(p);snapshot_floor(p);}
    int map_live=p->active&&p->play_age<4&&p->map_owned&&
        (p->map_age<4||(p->paused&&!gPortInCutscene));
    if(p->map_live!=map_live)p->map_dirty=1;
    p->map_live=map_live;
    if(!p->touch_allowed){
        if(t->held)p->touch_lockout=1;
        rgds_touch_reset(t);p->held_pad=-1;
        p->selected_item_slot=-1;p->page_notice=0;
        clear_touch_requests();
        if(p->floor_view>=0||p->floor_count>0)floor_select(p,-1);
        set_floor_count(p,0);
        if(!p->active)p->floor_age=1000;
        gPortFloorReq=-1;
        p->previous_pad=physical;
        return physical;
    }
    if(p->touch_lockout){
        t->queued=0;
        if(!t->held)p->touch_lockout=0;
        p->held_pad=-1;
        p->previous_pad=physical;
        return physical;
    }
    int paused=p->paused&&p->floor_age>=4&&p->floor_count>0;
    set_floor_count(p,(p->floor_age<4||paused)?p->floor_snapshot.numFloors:0);
    if(p->floor_view>=0&&floor_index(p,p->floor_view)<0)floor_select(p,-1);
    if(t->queued&&!t->moved&&p->page==PANEL_PAGE_MAP){
        int floor_before=p->floor_view;
        floor_tap(p,t->tap_x,t->tap_y);
        /* Floor selection is intentionally available over a paused map,
         * before the normal action gate below. Acknowledge only a real
         * selection change, without changing its existing input policy. */
        if(p->floor_view!=floor_before){
            p->tap_feedback_x=t->tap_x;p->tap_feedback_y=t->tap_y;
            p->tap_feedback_ticks=2;
        }
    }
    if(p->paused){
        rgds_touch_reset(t);p->held_pad=-1;clear_touch_requests();
        p->previous_pad=physical;return physical;
    }
    int phys_busy=physical!=0;
    int down=t->queued?hit(t->tap_x,t->tap_y):-1;
    int held=t->held?hit(t->x,t->y):-1;
    int tap_x=t->tap_x,tap_y=t->tap_y;
    int was_queued=t->queued;
    int tap_valid=was_queued&&!t->moved;
    t->queued=0;p->held_pad=held;
    if(tap_valid&&!phys_busy){
        /* Feedback is deliberately downstream of the same release, drag and
         * physical-input gates as actions. It is presentation-only. */
        if(down>=0||
           (tap_x>=MAP_X&&tap_x<MAP_X+MAP_W&&tap_y>=MAP_Y&&tap_y<MAP_Y+MAP_H&&
            (p->page==PANEL_PAGE_MAP||p->page==PANEL_PAGE_ITEMS||p->page==PANEL_PAGE_GEAR))){
            p->tap_feedback_x=tap_x;p->tap_feedback_y=tap_y;
            p->tap_feedback_ticks=2;
        }
        if(down>=PAD_TAB_MAP&&down<=PAD_TAB_QUEST){
            int new_page=pads[down].page;
            if(p->page!=new_page){
                p->page=new_page;p->selected_item_slot=-1;p->page_notice=0;
                p->map_dirty=1;
            }
        }else if(p->page==PANEL_PAGE_ITEMS&&p->selected_item_slot>=0&&
                 down>=PAD_LEFT&&down<=PAD_RIGHT){
            gPortTouchAssignC=down-PAD_LEFT;
            gPortTouchAssignSlot=p->selected_item_slot;
            p->selected_item_slot=-1;p->page_notice=0;
            p->previous_pad=physical;
            return physical;
        }else if(p->page==PANEL_PAGE_MAP&&p->floor_view<0&&zoom_btn_hit(tap_x,tap_y)){
            p->map_zoom=!p->map_zoom;
            p->map_zoom_dirty=1;
            p->map_base_valid=0;p->map_dirty=1;
        }else if(down==-1&&tap_x>=MAP_X&&tap_x<MAP_X+MAP_W&&tap_y>=MAP_Y&&tap_y<MAP_Y+MAP_H){
            if(p->page==PANEL_PAGE_ITEMS)handle_items_tap(p,tap_x,tap_y);
            else if(p->page==PANEL_PAGE_GEAR)handle_gear_tap(p,tap_x,tap_y);
        }
    }
    if(tap_valid&&!phys_busy){
        if(down==PAD_OCARINA)gPortTouchOcarina=3;
        if(down==PAD_BOOTS)gPortTouchBoots=3;
    }
    if(held>=0&&held<PAD_TAB_MAP)physical|=pads[held].button;
    if(tap_valid&&down>=0&&down<PAD_TAB_MAP&&!(p->page==PANEL_PAGE_ITEMS&&p->selected_item_slot>=0&&down>=PAD_LEFT&&down<=PAD_RIGHT))
        physical|=pads[down].button;
    p->previous_pad=physical;
    return physical;
}

static uint8_t *px(struct RgdsPanel *p,int x,int y){return x>=0&&x<320&&y>=0&&y<240?p->rgba+((size_t)y*320+x)*4:NULL;}
static void pixel(struct RgdsPanel *p,int x,int y,int r,int g,int b,int a){uint8_t *q=px(p,x,y);if(!q)return;for(int i=0;i<3;i++){int c=i==0?r:i==1?g:b;q[i]=(uint8_t)((q[i]*(255-a)+c*a+127)/255);}q[3]=255;}
static void rect(struct RgdsPanel *p,int x,int y,int w,int h,int r,int g,int b){
    int64_t right=(int64_t)x+w,bottom=(int64_t)y+h;
    if(w<=0||h<=0||x>=320||y>=240||right<=0||bottom<=0)return;
    if(x<0)x=0;
    if(y<0)y=0;
    int ex=right>320?320:(int)right,ey=bottom>240?240:(int)bottom;
    const uint8_t color[4]={(uint8_t)r,(uint8_t)g,(uint8_t)b,255};
    for(int j=y;j<ey;j++){
        uint8_t *row=p->rgba+((size_t)j*320+x)*4;
        for(int i=x;i<ex;i++)memcpy(row+(size_t)(i-x)*4,color,4);
    }
}
static void box_outline(struct RgdsPanel *p,int x,int y,int w,int h,int r,int g,int b){
    rect(p,x,y,w,1,r,g,b);rect(p,x,y+h-1,w,1,r,g,b);
    rect(p,x,y,1,h,r,g,b);rect(p,x+w-1,y,1,h,r,g,b);
}
static int grain_at(int x,int y){
    uint32_t h=(uint32_t)x*374761393u+(uint32_t)y*668265263u;
    h=(h^(h>>13))*1274126177u;
    return (int)((h>>24)&15u)-8;
}
static uint8_t clamp8(int v){return (uint8_t)(v<0?0:v>255?255:v);}
static void stone(struct RgdsPanel *p,int x,int y,int w,int h,int r,int g,int b,int grain){
    for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++){
        uint8_t *q=px(p,i,j);
        if(!q)continue;
        int n=grain_at(i,j)*grain/8;
        q[0]=clamp8(r+n);q[1]=clamp8(g+n);q[2]=clamp8(b+n);q[3]=255;
    }
}
static uint8_t parchment[MAP_W*MAP_H*4];
static int parchment_ready;
static void draw_parchment(struct RgdsPanel *p){
    if(!parchment_ready){
        for(int j=0;j<MAP_H;j++)for(int i=0;i<MAP_W;i++){
            int e=i;
            if(MAP_W-1-i<e)e=MAP_W-1-i;
            if(j<e)e=j;
            if(MAP_H-1-j<e)e=MAP_H-1-j;
            int dark=e<10?(10-e)*7:0;
            int n=grain_at((MAP_X+i)>>1,(MAP_Y+j)>>1)*2;
            uint8_t *q=parchment+((size_t)j*MAP_W+i)*4;
            q[0]=clamp8(206-dark+n);
            q[1]=clamp8(176-dark*5/4+n);
            q[2]=clamp8(116-dark*3/2+n);
            q[3]=255;
        }
        parchment_ready=1;
    }
    for(int j=0;j<MAP_H;j++)
        memcpy(px(p,MAP_X,MAP_Y+j),parchment+(size_t)j*MAP_W*4,MAP_W*4);
}
struct Glyph { char c;uint8_t rows[7]; };
static const struct Glyph font[]={
{'0',{14,17,19,21,25,17,14}},{'1',{4,12,4,4,4,4,14}},{'2',{14,17,1,2,4,8,31}},{'3',{30,1,1,14,1,1,30}},{'4',{2,6,10,18,31,2,2}},
{'5',{31,16,16,30,1,1,30}},{'6',{14,16,16,30,17,17,14}},{'7',{31,1,2,4,8,8,8}},{'8',{14,17,17,14,17,17,14}},{'9',{14,17,17,15,1,1,14}},
{'A',{14,17,17,31,17,17,17}},{'B',{30,17,17,30,17,17,30}},{'C',{14,17,16,16,16,17,14}},{'D',{28,18,17,17,17,18,28}},{'E',{31,16,16,30,16,16,31}},
{'F',{31,16,16,30,16,16,16}},{'G',{14,17,16,23,17,17,14}},{'H',{17,17,17,31,17,17,17}},{'I',{14,4,4,4,4,4,14}},{'J',{7,2,2,2,18,18,12}},
{'K',{17,18,20,24,20,18,17}},{'L',{16,16,16,16,16,16,31}},{'M',{17,27,21,21,17,17,17}},{'N',{17,25,21,19,17,17,17}},{'O',{14,17,17,17,17,17,14}},
{'P',{30,17,17,30,16,16,16}},{'Q',{14,17,17,17,21,18,13}},{'R',{30,17,17,30,20,18,17}},{'S',{15,16,16,14,1,1,30}},{'T',{31,4,4,4,4,4,4}},
{'U',{17,17,17,17,17,17,14}},{'V',{17,17,17,17,17,10,4}},{'W',{17,17,17,21,21,21,10}},{'X',{17,17,10,4,10,17,17}},{'Y',{17,17,10,4,4,4,4}},
{'Z',{31,1,2,4,8,16,31}},{'-',{0,0,0,31,0,0,0}},{'/',{1,2,2,4,8,8,16}},{'!',{4,4,4,4,4,0,4}},{':',{0,4,0,0,0,4,0}}};
static const struct Glyph *glyph(char ch){
    for(size_t i=0;i<sizeof font/sizeof font[0];i++)if(font[i].c==ch)return &font[i];
    return NULL;
}
static void text_pass(struct RgdsPanel *p,int x,int y,const char *s,int r,int g,int b,int advance,int bold){
    for(;*s;s++,x+=advance){
        const struct Glyph *v=glyph(*s);
        if(!v)continue;
        for(int j=0;j<7;j++)for(int i=0;i<5;i++)if(v->rows[j]&(1<<(4-i))){
            pixel(p,x+i,y+j,r,g,b,255);
            if(bold)pixel(p,x+i+1,y+j,r,g,b,255);
        }
    }
}
static void text_style(struct RgdsPanel *p,int x,int y,const char *s,int r,int g,int b,int advance,int bold){
    text_pass(p,x+1,y+1,s,20,20,24,advance,bold);
    text_pass(p,x,y,s,r,g,b,advance,bold);
}
static void text(struct RgdsPanel *p,int x,int y,const char *s,int r,int g,int b){
    text_style(p,x,y,s,r,g,b,8,0);
}
static int ink_width(const char *s,int advance,int bold,int *lo){
    int first=10000,last=-1;
    for(int k=0;s[k];k++){
        const struct Glyph *v=glyph(s[k]);if(!v)continue;
        unsigned bits=0;for(int j=0;j<7;j++)bits|=v->rows[j];
        for(int i=0;i<5;i++)if(bits&(1u<<(4-i))){
            int pos=k*advance+i;
            if(pos<first)first=pos;
            if(pos>last)last=pos;
        }
    }
    *lo=last<0?0:first;
    return last<0?0:last-first+1+bold;
}
static void text_center(struct RgdsPanel *p,int cx,int y,const char *s,int r,int g,int b,int bold,int limit){
    int adv=8,lo,w=ink_width(s,adv,bold,&lo);
    while(w>limit&&adv>5)w=ink_width(s,--adv,bold,&lo);
    text_style(p,cx-w/2-lo,y,s,r,g,b,adv,bold);
}
static void label(struct RgdsPanel *p,const struct Pad *q,int y){
    text_center(p,q->x+q->w/2,y,q->label,244,244,244,q->page>=0,q->w-6);
}
static int round_div(int a,int b){return a>=0?(a+b/2)/b:-((-a+b/2)/b);}
static void icon(struct RgdsPanel *p,int x,int y,int w,const uint8_t *tex,int dim){
    if(!tex)return;
    int x0=32,y0=32,x1=-1,y1=-1;
    for(int j=0;j<32;j++)for(int i=0;i<32;i++)if(tex[((j*32+i)*4+3)^7]){
        if(i<x0)x0=i;
        if(i>x1)x1=i;
        if(j<y0)y0=j;
        if(j>y1)y1=j;
    }
    if(x1<0)return;
    x+=round_div((32-x0-x1-1)*w,64);
    y+=round_div((32-y0-y1-1)*w,64);
    for(int j=0;j<w;j++)for(int i=0;i<w;i++){
        size_t o=(size_t)((j*32/w)*32+i*32/w)*4;
        int r=tex[o^7],g=tex[(o+1)^7],b=tex[(o+2)^7],a=tex[(o+3)^7];
        if(!a)continue;
        if(dim)r=g=b=(r+g+b)/6;
        pixel(p,x+i,y+j,r,g,b,a);
    }
}

static int map_alpha(const PortMinimap *m,int x,int y,int *lum){size_t i=(size_t)y*m->w+x;uint8_t q=((const uint8_t*)m->tex)[(i>>1)^7];q=(i&1)?q&15:q>>4;if(m->fmt==PORT_MINIMAP_I4){*lum=255;return q*17;}*lum=(q>>1)*255/7;return q&1?255:0;}
static void marker(struct RgdsPanel *p,float x,float y,int16_t yaw,int size,int r,int g,int b){
    int left=68+(p->floor_count?FLOOR_INSET:0);
    if(!isfinite(x)||!isfinite(y)||x<left||x>252||y<36||y>202)return;
    float a=yaw*(6.283185307179586f/65536.f),fx=sinf(a),fy=cosf(a);
    float vx[3]={x+fx*size,x-fx*size*.6f+fy*size*.6f,x-fx*size*.6f-fy*size*.6f};
    float vy[3]={y+fy*size,y-fy*size*.6f-fx*size*.6f,y-fy*size*.6f+fx*size*.6f};
    int x0=(int)floorf(fminf(vx[0],fminf(vx[1],vx[2])));
    int x1=(int)ceilf(fmaxf(vx[0],fmaxf(vx[1],vx[2])));
    int y0=(int)floorf(fminf(vy[0],fminf(vy[1],vy[2])));
    int y1=(int)ceilf(fmaxf(vy[0],fmaxf(vy[1],vy[2])));
    for(int yy=y0;yy<=y1;yy++)for(int xx=x0;xx<=x1;xx++){
        int pos=0;
        for(int i=0;i<3;i++){
            int n=(i+1)%3;
            float e=(vx[n]-vx[i])*(yy+.5f-vy[i])-(vy[n]-vy[i])*(xx+.5f-vx[i]);
            if(e>=0)pos++;
        }
        if((pos==0||pos==3)&&xx>=left&&xx<252&&yy>=36&&yy<202)
            pixel(p,xx,yy,r,g,b,255);
    }
}
static void draw_map_badges(struct RgdsPanel *p){
    /* Zoom toggle in top-right of map area. */
    rect(p,222,37,28,14,64,46,30);
    stone(p,223,38,26,12,p->map_zoom?60:110,p->map_zoom?120:100,p->map_zoom?190:88,6);
    text_center(p,236,40,p->map_zoom?"2X":"1X",244,244,244,0,24);
    /* Vanilla-owned dungeon items (never reveal unowned). */
    unsigned di=p->hud.dungeonItems;
    if(di&7){
        int bx=238;
        if(di&1){rect(p,bx,188,12,12,40,30,20);text(p,bx+3,190,"B",240,210,70);bx-=14;}
        if(di&2){rect(p,bx,188,12,12,40,30,20);text(p,bx+3,190,"C",220,90,70);bx-=14;}
        if(di&4){rect(p,bx,188,12,12,40,30,20);text(p,bx+3,190,"M",120,210,240);}
    }
}
static void draw_map(struct RgdsPanel *p){
    int left=68+(p->floor_count?FLOOR_INSET:0),right=252;
    const PortMinimap *m=&p->map_snapshot;
    if(!p->map_live){
        draw_parchment(p);
        draw_map_badges(p);
        return;
    }
    int focus_x=p->map_zoom&&m->compass?(int)roundf(m->playerX-m->x):0;
    int focus_y=p->map_zoom&&m->compass?(int)roundf(m->playerY-m->y):0;
    const int key[]={m->w,m->h,m->fmt,m->r,m->g,m->b,left,m->tex!=NULL,p->map_zoom,focus_x,focus_y};
    if(!p->map_base_valid||memcmp(key,p->map_key,sizeof key)){
        draw_parchment(p);
        memcpy(p->map_key,key,sizeof key);
        p->map_base_valid=1;p->map_base_builds++;
        int x0=m->w,y0=m->h,x1=-1,y1=-1,lum;
        if(m->tex)for(int y=0;y<m->h;y++)for(int x=0;x<m->w;x++)if(map_alpha(m,x,y,&lum)){if(x<x0)x0=x;if(y<y0)y0=y;if(x>x1)x1=x;if(y>y1)y1=y;}
        p->map_base_has_pixels=x1>=x0;
        if(!p->map_base_has_pixels){x0=y0=0;x1=m->w-1;y1=m->h-1;}
        float s=fminf(3.f,fminf((right-left-12.f)/(x1-x0+1),154.f/(y1-y0+1)));
        float ox=(left+right)*.5f-(x1+x0+1)*s*.5f,oy=119-(y1+y0+1)*s*.5f;
        if(p->map_zoom){
            s*=2.f;
            float fx=m->compass?(m->playerX-m->x):((x0+x1+1)*.5f);
            float fy=m->compass?(m->playerY-m->y):((y0+y1+1)*.5f);
            ox=(left+right)*.5f-fx*s;
            oy=119-fy*s;
        }
        p->map_scale=s;p->map_ox=ox;p->map_oy=oy;
        if(p->map_base_has_pixels){
            for(int y=36;y<202;y++)for(int x=left;x<right;x++){int tx=(int)floorf((x+.5f-ox)/s),ty=(int)floorf((y+.5f-oy)/s);if(tx<x0||tx>x1||ty<y0||ty>y1)continue;int a=map_alpha(m,tx,ty,&lum);if(a)pixel(p,x,y,m->r*2*lum/(5*255),m->g*2*lum/(5*255),(m->b*2/5+70)*lum/255,a);}
        }
        for(int y=0;y<MAP_H;y++)memcpy(p->map_base+(size_t)y*MAP_W*4,px(p,MAP_X,MAP_Y+y),MAP_W*4);
    }else{
        for(int y=0;y<MAP_H;y++)memcpy(px(p,MAP_X,MAP_Y+y),p->map_base+(size_t)y*MAP_W*4,MAP_W*4);
    }
    float s=p->map_scale,ox=p->map_ox,oy=p->map_oy;
    for(unsigned i=0;i<m->numIcons&&i<2;i++){
        int x=(int)(ox+(m->iconX[i]-m->x)*s),y=(int)(oy+(m->iconY[i]-m->y)*s);
        if(x>=left&&x<right-8&&y>=36&&y<194){rect(p,x,y,8,8,60,30,20);rect(p,x+1,y+1,6,6,220,70,40);}
    }
    for(unsigned i=0;i<m->numMarks&&i<PORT_MINIMAP_MAX_MARKS;i++){
        int x=(int)(ox+(m->markX[i]-m->x)*s),y=(int)(oy+(m->markY[i]-m->y)*s);
        if(x<left||x>=right-9||y<36||y>=193)continue;
        if(!m->markType[i]){
            rect(p,x,y,9,7,70,36,16);rect(p,x+1,y+1,7,5,210,60,40);rect(p,x+1,y+3,7,1,240,200,60);
        }else{
            rect(p,x,y,9,9,30,20,20);rect(p,x+1,y+1,7,7,240,240,240);
            rect(p,x+2,y+3,2,2,200,20,20);rect(p,x+5,y+3,2,2,200,20,20);
        }
    }
    if(m->compass){
        marker(p,ox+(m->startX-m->x)*s,oy+(m->startY-m->y)*s,m->startYaw,7,200,0,0);
        marker(p,ox+(m->playerX-m->x)*s,oy+(m->playerY-m->y)*s,m->playerYaw,9,40,40,20);
        marker(p,ox+(m->playerX-m->x)*s,oy+(m->playerY-m->y)*s,m->playerYaw,7,250,240,0);
    }
    draw_map_badges(p);
}

static void floor_label(unsigned id,char out[4]){
    out[2]=0;
    if(id>=1&&id<=8){out[0]=(char)('0'+9-id);out[1]='F';}
    else if(id>=9&&id<=16){out[0]='B';out[1]=(char)('0'+id-8);}
    else out[0]=0;
}
static void draw_floor_buttons(struct RgdsPanel *p){
    const PortFloorMap *f=&p->floor_snapshot;
    for(int k=0;k<p->floor_count;k++){
        int x=MAP_X+5,y=floor_btn_y(k,p->floor_count);
        int selected=f->slot[k]==p->floor_view;
        char lab[4];floor_label(f->label[k],lab);
        rect(p,x,y,FLOOR_W,FLOOR_H,64,46,30);
        stone(p,x+1,y+1,FLOOR_W-2,FLOOR_H-2,selected?60:150,selected?96:146,selected?200:138,selected?6:10);
        text_center(p,x+FLOOR_W/2,y+4,lab,244,244,244,0,FLOOR_W-4);
        if(f->slot[k]==f->curSlot)
            for(int i=0;i<4;i++)rect(p,x+FLOOR_W+1+i,y+4+i,1,8-2*i,250,210,30);
    }
}
static void draw_floor_view(struct RgdsPanel *p){
    const PortFloorMap *f=&p->floor_snapshot;
    int index=floor_index(p,p->floor_view);
    draw_parchment(p);
    if(index<0)return;
    const int left=MAP_X+FLOOR_INSET,right=MAP_X+MAP_W;
    char lab[4],title[12];
    floor_label(f->label[index],lab);
    snprintf(title,sizeof title,"%s MAP",lab);
    text_center(p,(left+right)/2,MAP_Y+9,title,70,44,20,1,right-left-16);
    rect(p,left+8,MAP_Y+MAP_H-28,right-left-16,20,64,46,30);
    stone(p,left+9,MAP_Y+MAP_H-27,right-left-18,18,60,96,200,6);
    text_center(p,(left+right)/2,MAP_Y+MAP_H-22,"BACK TO ROOM",244,244,244,0,right-left-20);
    if(!p->floor_ready||!f->tex||f->mapSlot!=p->floor_view)return;
    float s=fminf((right-left-8)/96.f,(MAP_H-18-20-20)/85.f);
    float ox=left+(right-left-96*s)*.5f;
    float oy=MAP_Y+4+18+(MAP_H-18-20-20-85*s)*.5f;
    for(int y=MAP_Y+22;y<MAP_Y+MAP_H-28;y++){
        int ty=(int)floorf((y+.5f-oy)/s);
        if(ty<0||ty>=85)continue;
        for(int x=left;x<right-2;x++){
            int tx=(int)floorf((x+.5f-ox)/s);
            if(tx<0||tx>=96)continue;
            unsigned idx=(unsigned)(ty*48+tx%48);
            uint8_t b=f->tex[((tx/48)*2048+(idx>>1))^7u];
            unsigned nib=(idx&1)?b&15:b>>4;
            uint16_t v=f->pal[nib];
            if((int)nib==f->curRoomIndex)pixel(p,x,y,110,210,255,255);
            else if(v&1)pixel(p,x,y,((v>>11)&31)*255/31,((v>>6)&31)*255/31,((v>>1)&31)*255/31,255);
        }
    }
}

/* Interactive Bottom-Screen Pages (Items, Gear, Quest). */
static void draw_items_page(struct RgdsPanel *p){
    stone(p,MAP_X,MAP_Y,MAP_W,MAP_H,30,28,24,4);
    box_outline(p,MAP_X,MAP_Y,MAP_W,MAP_H,76,68,54);
    for(int r=0;r<4;r++)for(int c=0;c<6;c++){
        int slot=r*6+c;
        int cx=71+c*30,cy=40+r*30;
        int sel=(p->selected_item_slot==slot);
        rect(p,cx,cy,28,28,sel?88:44,sel?74:42,sel?28:38);
        box_outline(p,cx,cy,28,28,sel?250:78,sel?210:74,sel?60:66);
        uint8_t item=p->hud.invItems[slot];
        if(item!=0xFF&&item!=0){
            int ok=item_age_ok(slot,p->hud.linkAge);
            const uint8_t *tex=(p->page_icon_mask&(1u<<slot))?p->page_icon_bytes[slot]:NULL;
            if(tex)icon(p,cx+2,cy+2,24,tex,!ok);
            else rect(p,cx+8,cy+8,12,12,ok?180:80,ok?170:80,ok?100:80);
            if(p->hud.invAmmo[slot]>=0){
                char b[8];snprintf(b,sizeof b,"%d",p->hud.invAmmo[slot]);
                /* A tiny dark chip keeps the count readable over both icon
                 * art and disabled-item hatching without changing the grid. */
                rect(p,cx+1,cy+19,19,8,22,22,20);
                text(p,cx+3,cy+20,b,p->hud.invAmmo[slot]?150:255,p->hud.invAmmo[slot]?250:110,p->hud.invAmmo[slot]?160:80);
            }
            for(int cb=0;cb<3;cb++){
                if(p->hud.cItem[cb]!=0xFF&&p->hud.cSlots[cb]==slot){
                    const char *tag=cb==0?"Y":cb==1?"I":"X";
                    rect(p,cx+18,cy+1,9,9,30,30,34);
                    text(p,cx+20,cy+2,tag,255,230,100);
                }
            }
        }
    }
    rect(p,71,166,178,30,24,22,20);
    box_outline(p,71,166,178,30,72,64,52);
    const char *msg="TAP ITEM TO ASSIGN";
    int mr=220,mg=216,mb=196;
    if(p->page_notice==1){msg="ADULT ONLY ITEM";mr=255;mg=130;mb=110;}
    else if(p->page_notice==2){msg="CHILD ONLY ITEM";mr=255;mg=130;mb=110;}
    else if(p->selected_item_slot>=0){msg="TAP Y / I / X TO EQUIP";mr=250;mg=220;mb=90;}
    text_center(p,160,177,msg,mr,mg,mb,0,170);
}

static void draw_gear_page(struct RgdsPanel *p){
    static const char *const row_labels[4]={"SWD","SHD","TUN","BTS"};
    stone(p,MAP_X,MAP_Y,MAP_W,MAP_H,28,30,28,4);
    box_outline(p,MAP_X,MAP_Y,MAP_W,MAP_H,72,78,68);
    for(int type=0;type<4;type++){
        int cy=40+type*38;
        text(p,74,cy+13,row_labels[type],220,216,180);
        for(int val=1;val<=3;val++){
            int cx=128+(val-1)*40;
            int owned=equip_owned(p->hud.equipOwned,type,val);
            int equipped=(p->hud.equipVal[type]==val);
            int ok=equip_age_ok(type,val,p->hud.linkAge);
            rect(p,cx,cy,36,34,equipped?34:38,equipped?64:38,equipped?40:40);
            box_outline(p,cx,cy,36,34,equipped?90:78,equipped?230:74,equipped?110:70);
            if(owned){
                int idx=type*3+(val-1);
                const uint8_t *tex=(p->page_icon_mask&(1u<<idx))?p->page_icon_bytes[idx]:NULL;
                if(tex)icon(p,cx+4,cy+3,28,tex,!ok);
                else rect(p,cx+10,cy+9,16,16,ok?170:80,ok?180:80,ok?210:80);
            }
        }
    }
    if(p->page_notice){
        rect(p,71,188,178,13,30,20,20);
        text_center(p,160,191,p->page_notice==1?"ADULT ONLY":"CHILD ONLY",255,130,110,0,170);
    }
}

static void draw_gem(struct RgdsPanel *p,int cx,int cy,int on,int r,int g,int b){
    for(int dy=-7;dy<=7;dy++)for(int dx=-6;dx<=6;dx++){
        if(abs(dx)+abs(dy)<=7)
            pixel(p,cx+dx,cy+dy,on?r:44,on?g:44,on?b:48,255);
    }
}
static void draw_medallion(struct RgdsPanel *p,int cx,int cy,int on,int r,int g,int b){
    for(int dy=-7;dy<=7;dy++)for(int dx=-7;dx<=7;dx++){
        int d=dx*dx+dy*dy;
        if(d<=49)pixel(p,cx+dx,cy+dy,d>=34?(on?210:60):(on?r:38),d>=34?(on?185:58):(on?g:38),d>=34?(on?90:54):(on?b:42),255);
    }
}
static void draw_note(struct RgdsPanel *p,int x,int y,int on,int r,int g,int b){
    int cr=on?r:46,cg=on?g:46,cb=on?b:50;
    rect(p,x+3,y+1,2,8,cr,cg,cb);
    rect(p,x+5,y+1,3,2,cr,cg,cb);
    rect(p,x+1,y+7,4,3,cr,cg,cb);
}
static void draw_quest_page(struct RgdsPanel *p){
    unsigned q=p->hud.questItems;
    stone(p,MAP_X,MAP_Y,MAP_W,MAP_H,28,26,30,4);
    box_outline(p,MAP_X,MAP_Y,MAP_W,MAP_H,76,70,82);
    /* Spiritual Stones (bits 18..20). */
    text(p,72,39,"STONES",210,200,160);
    draw_gem(p,82,60,(q>>18)&1,60,230,90);
    draw_gem(p,102,60,(q>>19)&1,240,60,60);
    draw_gem(p,122,60,(q>>20)&1,70,150,255);
    /* Medallions (bits 0..5): Light center + 5 around. */
    text(p,148,39,"MEDALLIONS",210,200,160);
    draw_medallion(p,195,72,(q>>5)&1,245,220,90);
    draw_medallion(p,195,54,(q>>0)&1,60,210,80);
    draw_medallion(p,215,63,(q>>1)&1,235,75,55);
    draw_medallion(p,215,83,(q>>2)&1,60,155,245);
    draw_medallion(p,175,83,(q>>3)&1,225,135,45);
    draw_medallion(p,175,63,(q>>4)&1,165,75,225);
    /* 12 Songs (bits 6..17). */
    text(p,72,103,"SONGS",210,200,160);
    static const int song_bits[12]={12,13,14,15,16,17,6,7,8,9,10,11};
    static const int song_rgb[12][3]={
        {190,140,255},{245,155,70},{90,235,90},{250,235,90},{110,190,255},{200,200,220},
        {80,220,100},{245,80,70},{80,170,255},{240,160,70},{180,90,240},{250,230,110}
    };
    for(int i=0;i<12;i++){
        int col=i%6,row=i/6;
        draw_note(p,76+col*28,116+row*16,(q>>song_bits[i])&1,song_rgb[i][0],song_rgb[i][1],song_rgb[i][2]);
    }
    /* Gold Skulltulas, Heart Pieces, Stone of Agony, Gerudo Card. */
    rect(p,70,156,180,42,22,20,24);
    box_outline(p,70,156,180,42,64,60,70);
    char sb[16];snprintf(sb,sizeof sb,"GS:%d",p->hud.gsTokens);
    text(p,76,164,sb,245,220,80);
    int hp=(int)((q>>28)&0xF);if(hp>3)hp=3;
    char hb[16];snprintf(hb,sizeof hb,"HP:%d/4",hp);
    text(p,142,164,hb,240,90,110);
    int ag=(q>>21)&1,gc=(q>>22)&1;
    rect(p,76,180,76,12,ag?64:34,ag?52:34,ag?24:36);
    text_center(p,114,182,"AGONY",ag?250:110,ag?220:110,ag?90:115,0,72);
    rect(p,160,180,82,12,gc?70:34,gc?48:34,gc?64:36);
    text_center(p,201,182,"GERUDO",gc?240:110,gc?180:110,gc?240:115,0,78);
}

static int hud_changed(struct RgdsPanel *p,const uint8_t *icons[6]){
    unsigned mask=0;
    int changed=p->draw_mode!=1||p->hud_drawn_pad!=p->held_pad||
        p->hud_drawn_touch!=(p->touch_allowed&&!p->paused)||p->hud_drawn_navi!=p->hud_navi||
        p->drawn_page!=p->page||p->drawn_selected_slot!=p->selected_item_slot||
        p->drawn_map_zoom!=p->map_zoom||p->drawn_show_enemy_hp!=p->show_enemy_hp||
        p->drawn_page_notice!=p->page_notice||
        p->drawn_tap_feedback_ticks!=p->tap_feedback_ticks||
        (p->tap_feedback_ticks&&
         (p->drawn_tap_feedback_x!=p->tap_feedback_x||
          p->drawn_tap_feedback_y!=p->tap_feedback_y))||
        p->drawn_save_notice!=(session.save_notice_ticks!=0)||
        memcmp(&p->hud_drawn,&p->hud,sizeof p->hud);
    for(unsigned i=0;i<6;i++){
        int same=i<3?p->hud.cItem[i]==p->hud_drawn.cItem[i]:
            i==3?p->hud.ocarina==p->hud_drawn.ocarina:
            i==4?p->hud.boots==p->hud_drawn.boots:p->hud.bItem==p->hud_drawn.bItem;
        if(!icons[i]){
            if(same&&(p->icon_mask&(1u<<i)))mask|=1u<<i;
            continue;
        }
        mask|=1u<<i;
        if(!(p->icon_mask&(1u<<i))||memcmp(p->icon_bytes[i],icons[i],4096)){
            memcpy(p->icon_bytes[i],icons[i],4096);
            changed=1;
        }
    }
    if(mask!=p->icon_mask)changed=1;
    if(p->page==PANEL_PAGE_ITEMS){
        unsigned pmask=0;
        for(int s=0;s<24;s++){
            uint8_t id=p->hud.invItems[s];
            const uint8_t *t=(p->hud_live&&id!=0xFF&&id!=0)?Port_GetItemIcon(id):NULL;
            if(!t){
                if(id!=0xFF&&id==p->page_icon_ids[s]&&(p->page_icon_mask&(1u<<s)))pmask|=1u<<s;
                continue;
            }
            pmask|=1u<<s;
            if(!(p->page_icon_mask&(1u<<s))||p->page_icon_ids[s]!=id||memcmp(p->page_icon_bytes[s],t,4096)){
                memcpy(p->page_icon_bytes[s],t,4096);
                p->page_icon_ids[s]=id;
                changed=1;
            }
        }
        if(pmask!=p->page_icon_mask)changed=1;
        p->page_icon_mask=pmask;
    }else if(p->page==PANEL_PAGE_GEAR){
        unsigned pmask=0;
        for(int type=0;type<4;type++)for(int val=1;val<=3;val++){
            int idx=type*3+(val-1);
            int id=equip_owned(p->hud.equipOwned,type,val)?equip_item_id(type,val,p->hud.bgsFlag,p->hud.equipOwned):0xFF;
            const uint8_t *t=(p->hud_live&&id!=0xFF)?Port_GetItemIcon(id):NULL;
            if(!t){
                if(id!=0xFF&&id==p->page_icon_ids[idx]&&(p->page_icon_mask&(1u<<idx)))pmask|=1u<<idx;
                continue;
            }
            pmask|=1u<<idx;
            if(!(p->page_icon_mask&(1u<<idx))||p->page_icon_ids[idx]!=id||memcmp(p->page_icon_bytes[idx],t,4096)){
                memcpy(p->page_icon_bytes[idx],t,4096);
                p->page_icon_ids[idx]=(uint8_t)id;
                changed=1;
            }
        }
        if(pmask!=p->page_icon_mask)changed=1;
        p->page_icon_mask=pmask;
    }
    p->icon_mask=mask;
    p->hud_drawn_pad=p->held_pad;p->hud_drawn_touch=p->touch_allowed&&!p->paused;
    p->hud_drawn_navi=p->hud_navi;
    p->drawn_page=p->page;p->drawn_selected_slot=p->selected_item_slot;
    p->drawn_map_zoom=p->map_zoom;p->drawn_show_enemy_hp=p->show_enemy_hp;
    p->drawn_page_notice=p->page_notice;
    p->drawn_tap_feedback_ticks=p->tap_feedback_ticks;
    p->drawn_tap_feedback_x=p->tap_feedback_x;
    p->drawn_tap_feedback_y=p->tap_feedback_y;
    p->drawn_save_notice=session.save_notice_ticks!=0;
    memcpy(&p->hud_drawn,&p->hud,sizeof p->hud);
    return changed;
}

static void heart(struct RgdsPanel *p,int x,int y,int fill){
    static const char *const shape[]={".XX.XX.","XXXXXXX","XXXXXXX","XXXXXXX",".XXXXX.","..XXX..","...X..."};
    if(fill<0)fill=0;
    if(fill>16)fill=16;
    for(int j=0;j<7;j++)for(int i=0;i<7;i++)if(shape[j][i]=='X'){
        int on=fill>=16||(fill>0&&i<(fill*7+15)/16);
        pixel(p,x+i,y+j,on?230:70,on?30:40,on?40:44,255);
    }
}
static void draw_counters(struct RgdsPanel *p){
    char b[24];
    if(p->hud.rupees>=0){
        snprintf(b,sizeof b,"%d",p->hud.rupees);
        int lo,w=ink_width(b,8,0,&lo),x=32-(14+w)/2;
        int cap=p->hud.walletCapacity;
        int rr=cap>=500?240:cap>=200?60:90;
        int rg=cap>=500?200:cap>=200?150:230;
        int rb=cap>=500?50:cap>=200?250:110;
        for(int j=0;j<14;j++){
            int half=j<4?j+2:j<10?5:15-j;
            rect(p,x+5-half,62+j,half*2,1,j<7?rr:rr*2/3,j<7?rg:rg*2/3,j<7?rb:rb*2/3);
        }
        int full=(cap>0&&p->hud.rupees>=cap);
        text(p,x+14-lo,65,b,full?140:240,full?255:244,full?140:230);
    }
    if(p->hud.keys>=0){
        snprintf(b,sizeof b,"%d",p->hud.keys);
        int lo,w=ink_width(b,8,0,&lo),x=32-(12+w)/2;
        rect(p,x,84,7,7,210,210,220);rect(p,x+2,86,3,3,40,42,46);
        rect(p,x+2,91,3,9,210,210,220);rect(p,x+5,95,3,2,210,210,220);rect(p,x+5,98,3,2,210,210,220);
        text(p,x+12-lo,88,b,244,244,244);
    }
    /* B-button / Sword indicator in left HUD column. */
    if(p->hud.bItem!=0xFF&&p->hud.bItem!=0){
        rect(p,6,106,52,26,30,34,38);
        box_outline(p,6,106,52,26,72,110,80);
        text(p,9,115,"B",100,230,120);
        if(p->icon_mask&32u)icon(p,24,108,22,p->icon_bytes[5],p->hud.bDisabled);
    }
    /* Stone of Agony indicator (when owned). */
    if((p->hud.questItems>>21)&1){
        int act=p->hud.agonyActive!=0;
        rect(p,6,138,52,18,act?160:38,act?110:36,act?20:34);
        box_outline(p,6,138,52,18,act?255:80,act?220:76,act?70:70);
        text_center(p,32,143,act?"SECRET!":"AGONY",act?255:170,act?240:165,act?140:140,0,46);
    }
}
static void draw_view(struct RgdsPanel *p){
    int navi=p->hud_navi&&p->touch_allowed&&!p->paused;
    if(navi){
        for(int y=-16;y<=16;y++)for(int x=-24;x<=24;x++){
            int wx=abs(x),up=y+5,down=y-7,d=x*x+y*y;
            if((wx>5&&(wx-13)*(wx-13)*9+up*up*49<=9*49*4)||
               (wx>5&&(wx-11)*(wx-11)*16+down*down*64<=16*64*2))
                pixel(p,32+x,24+y,200,235,255,150);
            if(d<=144)pixel(p,32+x,24+y,120,200,255,255-d*255/144);
            if(d<=16)pixel(p,32+x,24+y,250,255,255,255);
        }
        text_center(p,32,43,"NAVI",150,220,255,0,48);
    }else{
        for(int y=-9;y<=9;y++)for(int x=-18;x<=18;x++){
            int d=x*x+y*y;
            if(x*x*81+y*y*324<=81*324)pixel(p,32+x,25+y,240,240,248,255);
            if(d<=49)pixel(p,32+x,25+y,100,80,200,255);
            if(d<=9)pixel(p,32+x,25+y,16,16,32,255);
        }
        text_center(p,32,43,"VIEW",244,244,244,0,48);
    }
}
static void draw_plate(struct RgdsPanel *p,int i){
    const struct Pad *q=pads+i;
    int locked=!p->touch_allowed||p->paused;
    int held=p->held_pad==i;
    int rim=held?150:196;
    stone(p,q->x,q->y,q->w,q->h,rim,rim-6,rim-16,10);
    rect(p,q->x,q->y,q->w,1,236,232,220);
    rect(p,q->x,q->y+q->h-1,q->w,1,70,66,60);
    rect(p,q->x+q->w-1,q->y,1,q->h,96,92,84);
    if(i>=PAD_TAB_MAP){
        static const int colors[4][3]={{140,44,48},{48,72,150},{52,116,60},{145,108,38}};
        const int *rgb=colors[i-PAD_TAB_MAP];
        int active_tab=(q->page==p->page);
        int d=(held||locked)?2:1;
        int br=active_tab?rgb[0]+35:rgb[0],bg=active_tab?rgb[1]+35:rgb[1],bb=active_tab?rgb[2]+35:rgb[2];
        stone(p,q->x+3,q->y+3,q->w-6,q->h-3,clamp8(br)/d,clamp8(bg)/d,clamp8(bb)/d,6);
        if(active_tab)rect(p,q->x+2,q->y+1,q->w-4,2,250,225,110);
        label(p,q,q->y+12);
    }else{
        int f=held?96:locked?80:150;
        stone(p,q->x+3,q->y+3,q->w-6,q->h-6,f,f-4,f-12,12);
        if(p->page==PANEL_PAGE_ITEMS&&p->selected_item_slot>=0&&i>=PAD_LEFT&&i<=PAD_RIGHT)
            box_outline(p,q->x+2,q->y+2,q->w-4,q->h-4,250,220,70);
    }
    rect(p,q->x,q->y,1,1,0,0,0);
    rect(p,q->x+q->w-1,q->y,1,1,0,0,0);
    rect(p,q->x,q->y+q->h-1,1,1,0,0,0);
    rect(p,q->x+q->w-1,q->y+q->h-1,1,1,0,0,0);
}

int rgds_panel_draw(struct RgdsPanel *p){
    int mode=p->active&&session.open&&p->session_epoch==session_epoch?1:2;
    int full=p->draw_mode!=mode;
    if(mode!=1&&!full)return 0;
    if(mode==1){
        const uint8_t *icons[6]={0};
        for(unsigned i=0;i<3;i++)
            if(p->hud_live&&p->hud_age==0&&gPortHudIconSeg&&p->hud.cItem[i]<0x56)
                icons[i]=gPortHudIconSeg+(size_t)(i+1)*4096;
        if(p->hud_live&&(p->hud.ocarina==7||p->hud.ocarina==8))icons[3]=Port_GetItemIcon(p->hud.ocarina);
        if(p->hud_live&&p->hud.boots>=1&&p->hud.boots<=3)icons[4]=Port_GetItemIcon(0x44+p->hud.boots-1);
        if(p->hud_live&&p->hud_age==0&&gPortHudIconSeg&&p->hud.bItem<0x56)icons[5]=gPortHudIconSeg;
        full=hud_changed(p,icons);
        if(full){
            session.valid=1;session.hud=p->hud;
            session.icon_mask=p->icon_mask;
            memcpy(session.icon_bytes,p->icon_bytes,sizeof session.icon_bytes);
            p->hud_redraws++;
            stone(p,0,0,320,240,40,42,46,6);
            stone(p,64,0,192,240,26,22,20,4);
            for(int i=0;i<PAD_COUNT;i++)draw_plate(p,i);
            draw_view(p);
            for(int i=0;i<3;i++){
                const struct Pad *q=pads+PAD_LEFT+i;
                const uint8_t *t=(p->icon_mask&(1u<<i))?p->icon_bytes[i]:NULL;
                icon(p,q->x+6,q->y+5,44,t,p->hud.cDisabled[i]);
                if(t&&p->hud.cAmmo[i]>=0){
                    char b[16];snprintf(b,sizeof b,"%d",p->hud.cAmmo[i]);
                    int lo,w=ink_width(b,8,0,&lo);
                    text(p,q->x+q->w-5-w-lo,q->y+q->h-13,b,
                        p->hud.cAmmo[i]?120:255,p->hud.cAmmo[i]?250:90,p->hud.cAmmo[i]?120:60);
                }
                text(p,q->x+4,q->y+4,q->label,255,230,120);
            }
            if(p->icon_mask&8)icon(p,12,187,40,p->icon_bytes[3],0);
            if(p->icon_mask&16)icon(p,268,187,40,p->icon_bytes[4],0);
            text_center(p,32,224,"OCARINA",p->hud.ocarina==7||p->hud.ocarina==8?244:196,p->hud.ocarina==7||p->hud.ocarina==8?244:198,p->hud.ocarina==7||p->hud.ocarina==8?244:206,0,48);
            text_center(p,288,224,"BOOTS",244,244,244,0,48);
            draw_counters(p);
            int hearts=p->hud.healthCapacity/16;if(hearts>20)hearts=20;
            for(int i=0;i<hearts;i++)heart(p,72+(i%10)*10,3+(i/10)*8,p->hud.health-i*16);
            if(p->hud.magicCapacity>0){
                int cap=p->hud.magicCapacity;if(cap>96)cap=96;
                int n=p->hud.magic;if(n<0)n=0;if(n>cap)n=cap;
                int w=cap*(MAP_W-12)/96,f=n*(MAP_W-12)/96;
                rect(p,71,20,w+2,6,230,230,230);rect(p,72,21,w,4,20,20,20);
                rect(p,72,21,f,4,40,200,60);
            }
            if(p->show_enemy_hp&&p->hud.targetActive&&p->hud.targetMaxHp>0){
                int hp=p->hud.targetHp;if(hp<0)hp=0;if(hp>p->hud.targetMaxHp)hp=p->hud.targetMaxHp;
                int fw=hp*174/p->hud.targetMaxHp;
                rect(p,71,27,176,5,210,180,120);
                rect(p,72,28,174,3,30,16,16);
                rect(p,72,28,fw,3,230,45,45);
            }
        }
        if(p->page==PANEL_PAGE_MAP){
            if(!full&&!p->map_dirty)return 0;
            if(p->floor_view>=0)draw_floor_view(p);else draw_map(p);
            draw_floor_buttons(p);
            p->map_dirty=0;p->map_compositions++;
        }else{
            if(!full&&!p->map_dirty)return 0;
            if(p->page==PANEL_PAGE_ITEMS)draw_items_page(p);
            else if(p->page==PANEL_PAGE_GEAR)draw_gear_page(p);
            else draw_quest_page(p);
            p->map_dirty=0;
        }
        if(session.save_notice_ticks){
            /* Keep the minimap unobstructed; this spare lower-left gutter
             * sits below the owned counters and above the Ocarina pad. */
            rect(p,5,161,52,13,22,24,28);
            box_outline(p,5,161,52,13,90,112,92);
            text_center(p,31,164,"SAVED",150,220,160,0,46);
        }
        if(p->tap_feedback_ticks){
            int x=p->tap_feedback_x,y=p->tap_feedback_y;
            int d=p->tap_feedback_ticks==2?3:2;
            /* Alpha-blended outline acknowledges map/grid touches while
             * preserving the sampled minimap pixels beneath the pulse. */
            for(int i=-d;i<=d;i++){
                pixel(p,x+i,y-d,255,235,190,112);
                pixel(p,x+i,y+d,255,235,190,112);
                if(i>-d&&i<d){
                    pixel(p,x-d,y+i,255,235,190,112);
                    pixel(p,x+d,y+i,255,235,190,112);
                }
            }
        }
    }else{
        stone(p,0,0,320,240,40,42,46,6);
        stone(p,12,12,296,216,65,58,44,6);
        stone(p,15,15,290,210,26,22,20,4);
    }
    p->draw_mode=mode;
    if(!full&&p->page==PANEL_PAGE_MAP){
        int changed=0;
        for(int y=MAP_Y;y<MAP_Y+MAP_H;y++){
            size_t off=((size_t)y*320+MAP_X)*4;
            if(memcmp(p->rgba+off,p->previous+off,MAP_W*4)){
                memcpy(p->previous+off,p->rgba+off,MAP_W*4);
                changed=1;
            }
        }
        return changed;
    }
    if(!memcmp(p->rgba,p->previous,sizeof p->rgba))return 0;
    memcpy(p->previous,p->rgba,sizeof p->rgba);return 1;
}

void rgds_panel_probe(struct RgdsPanel *p,const struct RgdsTouch *t){
    p->draw_mode=0;
    rect(p,0,0,160,120,0,255,255);rect(p,160,0,160,120,255,0,255);
    rect(p,0,120,160,120,255,128,0);rect(p,160,120,160,120,128,0,255);
    rect(p,112,110,96,20,0,0,0);text_center(p,160,116,"TOUCH TEST",255,255,255,0,92);
    int x=t->held?t->x:t->tap_x,y=t->held?t->y:t->tap_y;
    if(x>=0&&x<320&&y>=0&&y<240&&(t->held||t->queued)){
        rect(p,x-7,y-1,15,3,255,255,255);
        rect(p,x-1,y-7,3,15,255,255,255);
    }
}
