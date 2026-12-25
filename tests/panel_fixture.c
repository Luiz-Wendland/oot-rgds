#include "dobra_frame.h"
#include "rgds_panel.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
/* Only fixtures define game-side symbols. Production port uses the donor's
 * real definitions, and must not link this file. No extracted game data. */
PortMinimap gPortMinimap;
PortFloorMap gPortFloorMap;
int gPortMinimapOnBottom=1;
const unsigned char *gPortHudIconSeg;
unsigned gPortHudSerial,gPortPlaySerial;
int gPortHudKeys,gPortHudNavi,gPortHudTop,gPortInCutscene,gPortMenuInput;
volatile int gPortTouchOcarina,gPortTouchBoots,gPortTouchPage=-1,gPortFloorReq=-1;
volatile int gPortTouchAssignC=-1,gPortTouchAssignSlot=-1,gPortTouchEquip=-1;
static PortHudInfo hud;
static unsigned char icons[4*4096],item[4096],map[128];
static struct RgdsPanel panel;
static uint64_t floor_tex[4096/8];
void Port_GetHudInfo(PortHudInfo *out){*out=hud;}
const unsigned char *Port_GetItemIcon(int id){return id==7||id==0x44?item:NULL;}
static void update(void){gPortPlaySerial++;gPortHudSerial++;gPortMinimap.serial++;}
static void tap(struct RgdsTouch *t,int x,int y){assert(rgds_touch_bottom(t,RGDS_TOUCH_DOWN,1,x,y));assert(rgds_touch_bottom(t,RGDS_TOUCH_UP,1,x,y));}
static void drag_before_poll(struct RgdsTouch *t,int x0,int y0,int x1,int y1){
    assert(rgds_touch_bottom(t,RGDS_TOUCH_DOWN,1,x0,y0));
    assert(rgds_touch_bottom(t,RGDS_TOUCH_MOVE,1,x1,y1));
    assert(rgds_touch_bottom(t,RGDS_TOUCH_UP,1,x1,y1));
}
static uint8_t *at(int x,int y){return panel.rgba+(y*320+x)*4;}
static int grain(int x,int y){uint32_t h=(uint32_t)x*374761393u+(uint32_t)y*668265263u;h=(h^(h>>13))*1274126177u;return (int)((h>>24)&15u)-8;}
static int parchment_red(int x,int y){int e=x-66;if(253-x<e)e=253-x;if(y-34<e)e=y-34;if(203-y<e)e=203-y;return 206-(e<10?(10-e)*7:0)+grain(x>>1,y>>1)*2;}
int main(void){
    assert(dobra_stacked_4_3(640,960));
    assert(dobra_stacked_4_3(1024,1536));
    assert(dobra_stacked_4_3(800,1200));
    assert(!dobra_stacked_4_3(640,480));
    assert(!dobra_stacked_4_3(642,963));
    assert(!dobra_stacked_4_3(640,961));
    assert(!dobra_stacked_4_3(0,0));
    assert(!dobra_stacked_4_3(-640,-960));
    for(int model=0;model<2;model++){
        int w=model?1024:640,h=model?1536:960;
        struct RgdsTouch check;rgds_touch_reset(&check);
        assert(!rgds_touch_stacked(&check,RGDS_TOUCH_DOWN,1,0,h/2-1,w,h));
        assert(rgds_touch_stacked(&check,RGDS_TOUCH_DOWN,1,0,h/2,w,h));
        assert(check.x==0&&check.y==0);
        assert(rgds_touch_stacked(&check,RGDS_TOUCH_UP,1,0,h/2,w,h));
        rgds_touch_reset(&check);
        assert(rgds_touch_stacked(&check,RGDS_TOUCH_DOWN,2,w-1,h-1,w,h));
        assert(check.x==319&&check.y==239);
        assert(rgds_touch_stacked(&check,RGDS_TOUCH_UP,2,w-1,h-1,w,h));
    }
    struct RgdsTouch t;rgds_touch_reset(&t);rgds_panel_init(&panel);
    assert(rgds_panel_poll(&panel,&t,0x8000)==0x8000);assert(!panel.active);assert(rgds_panel_draw(&panel));
    uint8_t idle_pixel[4];memcpy(idle_pixel,at(160,100),sizeof idle_pixel);
    assert(idle_pixel[0]>0&&!rgds_panel_draw(&panel));
    hud.valid=1;hud.touchSafe=1;hud.linkAge=1;hud.walletCapacity=99;
    hud.bItem=0x3B;hud.equipVal[0]=1;hud.equipVal[1]=1;hud.equipVal[2]=1;hud.equipVal[3]=1;
    hud.equipOwned=(1u<<0)|(1u<<4)|(1u<<8)|(1u<<12)|(1u<<14); /* Kokiri Sword, Deku Shield, Kokiri Tunic, Kokiri+Hover Boots */
    memset(hud.invItems,0xFF,sizeof hud.invItems);
    for(int i=0;i<24;i++)hud.invAmmo[i]=-1;
    hud.invItems[0]=0;hud.invAmmo[0]=10; /* Deku Stick (child) */
    hud.invItems[2]=2;hud.invAmmo[2]=15; /* Bomb (any age) */
    hud.invItems[3]=3;hud.invAmmo[3]=20; /* Bow (adult only) */
    hud.health=48;hud.healthCapacity=48;hud.ocarina=7;hud.boots=1;hud.cItem[0]=3;hud.cAmmo[0]=15;hud.cItem[1]=hud.cItem[2]=0xff;hud.cAmmo[1]=hud.cAmmo[2]=-1;hud.keys=-1;
    for(unsigned o=0;o<4096;o+=4){icons[4096+(o^7)]=255;icons[4096+((o+1)^7)]=32;icons[4096+((o+2)^7)]=64;icons[4096+((o+3)^7)]=255;item[o^7]=20;item[(o+1)^7]=190;item[(o+2)^7]=90;item[(o+3)^7]=255;}
    gPortHudIconSeg=icons;
    memset(map,0xff,sizeof map);gPortMinimap.tex=map;gPortMinimap.w=16;gPortMinimap.h=16;gPortMinimap.fmt=PORT_MINIMAP_I4;gPortMinimap.r=100;gPortMinimap.g=gPortMinimap.b=255;gPortMinimap.compass=1;gPortMinimap.playerX=8;gPortMinimap.playerY=8;
    PortRgds_HudSessionBegin();rgds_panel_init(&panel);
    assert(panel.active&&!panel.touch_allowed&&panel.hud.health==48);
    tap(&t,100,222);assert(rgds_panel_poll(&panel,&t,0)==0&&gPortTouchPage==-1);
    assert(panel.tap_feedback_ticks==0); /* rejected while HUD touch is unsafe */
    assert(rgds_panel_draw(&panel)); /* visible before first Play_Draw */
    unsigned initial_redraws=panel.hud_redraws;
    update();assert(rgds_panel_poll(&panel,&t,0)==0);assert(panel.active&&panel.map_live);assert(rgds_panel_draw(&panel));assert(at(278,20)[0]==255&&at(278,20)[1]==32);assert(at(22,200)[1]==190);assert(!rgds_panel_draw(&panel));
    assert(panel.hud_redraws==initial_redraws+1);
    /* Donor grain, bevel and clipped corners, not flat rectangles. */
    assert(at(4,4)[0]==0&&at(5,4)[0]==236);
    assert(at(10,12)[0]==150+grain(10,12)*12/8);
    assert(at(0,120)[0]==40+grain(0,120)*6/8);
    assert(at(66,34)[0]==parchment_red(66,34));
    /* Same address, one changed RGBA source: redraw the HUD exactly. */
    for(unsigned o=0;o<4096;o+=4)icons[4096+(o^7)]=77;
    assert(rgds_panel_draw(&panel)&&at(278,20)[0]==77&&panel.hud_redraws==initial_redraws+2);
    assert(!rgds_panel_draw(&panel)&&panel.hud_redraws==initial_redraws+2);
    /* Normal stacked SDL coordinates at the real Plus panel resolution. */
    assert(!rgds_touch_stacked(&t,RGDS_TOUCH_DOWN,2,900,32,1024,1536));assert(rgds_panel_poll(&panel,&t,0x8000)==0x8000);
    assert(rgds_touch_stacked(&t,RGDS_TOUCH_DOWN,3,920,790,1024,1536));assert(!rgds_touch_stacked(&t,RGDS_TOUCH_DOWN,4,20,790,1024,1536));
    assert(rgds_panel_poll(&panel,&t,0x8000)==0x8002);assert(rgds_touch_stacked(&t,RGDS_TOUCH_MOVE,3,920,32,1024,1536));assert(rgds_panel_poll(&panel,&t,0x8000)==0x8000);assert(rgds_touch_stacked(&t,RGDS_TOUCH_UP,3,920,32,1024,1536));
    update();tap(&t,26,210);assert(rgds_panel_poll(&panel,&t,0)==0&&gPortTouchOcarina==3);assert(rgds_panel_poll(&panel,&t,0)==0&&gPortTouchOcarina==2);
    update();tap(&t,280,210);assert(rgds_panel_poll(&panel,&t,0)==0&&gPortTouchBoots==3);
    update();tap(&t,135,222);assert(rgds_panel_poll(&panel,&t,0)==0&&panel.page==PANEL_PAGE_ITEMS);
    assert(panel.tap_feedback_ticks==2&&panel.tap_feedback_x==135&&panel.tap_feedback_y==222);
    assert(rgds_panel_draw(&panel));
    assert(rgds_panel_poll(&panel,&t,0)==0&&panel.tap_feedback_ticks==1);
    assert(rgds_panel_draw(&panel));
    assert(rgds_panel_poll(&panel,&t,0)==0&&panel.tap_feedback_ticks==0);
    assert(rgds_panel_draw(&panel)); /* clear the last pulse frame */
    assert(!rgds_panel_draw(&panel)); /* settled pulse produces no repeat upload */
    update();tap(&t,182,222);assert(rgds_panel_poll(&panel,&t,0)==0&&panel.page==PANEL_PAGE_GEAR);
    update();tap(&t,230,222);assert(rgds_panel_poll(&panel,&t,0)==0&&panel.page==PANEL_PAGE_QUEST);
    update();tap(&t,88,222);assert(rgds_panel_poll(&panel,&t,0)==0&&panel.page==PANEL_PAGE_MAP);
    int feedback_before_block=panel.tap_feedback_ticks;
    update();tap(&t,88,222);assert(rgds_panel_poll(&panel,&t,0x1000)==0x1000&&panel.page==PANEL_PAGE_MAP); /* physical button blocks tab switch */
    assert(panel.tap_feedback_ticks<=feedback_before_block); /* rejected action gets no new acknowledgement */
    update();assert(rgds_panel_poll(&panel,&t,0)==0);
    assert(rgds_panel_draw(&panel));
    unsigned stable_redraws=panel.hud_redraws;
    unsigned map_builds=panel.map_base_builds;assert(map_builds==1);
    update();gPortMinimap.playerX=12;rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(panel.map_base_builds==map_builds&&panel.hud_redraws==stable_redraws);
    assert(at(140,100)[0]==40&&at(140,100)[1]==102&&at(140,100)[2]==172);
    uint8_t minimap_center[4];memcpy(minimap_center,at(140,100),sizeof minimap_center);
    tap(&t,140,100);assert(rgds_panel_poll(&panel,&t,0)==0&&panel.tap_feedback_ticks==2);
    assert(rgds_panel_draw(&panel)&&!memcmp(minimap_center,at(140,100),sizeof minimap_center));
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(!rgds_panel_draw(&panel)); /* map-touch pulse settles without idle redraws */
    /* Source address is unchanged; DMA overwrites all texels. */
    memset(map,0,sizeof map);update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(panel.map_base_builds==++map_builds&&at(140,100)[0]==parchment_red(140,100));
    assert(at(66,34)[0]==parchment_red(66,34));
    assert(at(66,34)[0]<at(140,100)[0]);
    assert(at(100,80)[0]==parchment_red(100,80));
    memset(map,0xff,sizeof map);update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(panel.map_base_builds==++map_builds&&at(140,100)[0]==40);
    gPortMinimap.r=200;update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(panel.map_base_builds==++map_builds&&at(140,100)[0]==80);
    gPortMinimap.r=100;update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(panel.map_base_builds==++map_builds&&at(140,100)[0]==40);
    /* Fresh exports with identical values must not trigger redundant map
     * composition or bottom uploads, even if serials advance every tick. */
    unsigned compositions=panel.map_compositions;
    for(int i=0;i<1200;i++){
        update();assert(rgds_panel_poll(&panel,&t,0)==0);
        assert(!rgds_panel_draw(&panel)&&panel.map_compositions==compositions);
    }
    gPortMinimap.w=gPortMinimap.h=0;gPortMinimap.tex=NULL;
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel)&&!panel.map_live);
    assert(at(140,100)[0]==parchment_red(140,100));
    update();rgds_panel_poll(&panel,&t,0);assert(!rgds_panel_draw(&panel));
    gPortMinimap.w=gPortMinimap.h=16;gPortMinimap.tex=map;
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel)&&panel.map_live);
    map_builds=panel.map_base_builds;
    puts("PASS: room base reuse, explicit hide, same-address DMA/tint invalidation, 1200 stable fresh exports");

    /* Donor floor export and exact touch behavior. Floor IDs are not
     * indices; the selected request is the game slot, not the button. */
    gPortFloorMap.numFloors=2;gPortFloorMap.slot[0]=3;gPortFloorMap.slot[1]=4;
    gPortFloorMap.label[0]=5;gPortFloorMap.label[1]=6;gPortFloorMap.curSlot=4;
    gPortFloorMap.mapSlot=3;gPortFloorMap.tex=(const unsigned char*)floor_tex;
    gPortFloorMap.pal[1]=0xf801;gPortFloorMap.pal[2]=0x07c1;gPortFloorMap.curRoomIndex=-1;
    memset(floor_tex,0xff,sizeof floor_tex);
    memset((unsigned char*)floor_tex,0x11,2040);
    memset((unsigned char*)floor_tex+2048,0x22,2040);
    gPortFloorMap.serial++;
    update();rgds_panel_poll(&panel,&t,0);
    assert(panel.floor_count==2&&panel.floor_view==-1);
    assert(rgds_panel_draw(&panel));assert(at(73,103)[0]==150+grain(73,103)*10/8);
    assert(panel.map_base_builds==map_builds+1); /* changed floor inset */
    int feedback_before=panel.tap_feedback_ticks;
    drag_before_poll(&t,82,109,170,180);assert(rgds_panel_poll(&panel,&t,0)==0);
    assert(panel.floor_view==-1&&gPortFloorReq==-1&&panel.tap_feedback_ticks<=feedback_before);
    tap(&t,82,109);assert(rgds_panel_poll(&panel,&t,0x4000)==0x4000);
    assert(panel.floor_view==3&&gPortFloorReq==3);
    assert(rgds_panel_draw(&panel));assert(at(130,90)[0]==parchment_red(130,90)); /* wait for new export */
    gPortFloorMap.serial++;update();rgds_panel_poll(&panel,&t,0);
    assert(rgds_panel_draw(&panel));
    assert(at(130,90)[0]==255&&at(130,90)[1]==0&&at(225,90)[1]==255);
    assert(!rgds_panel_draw(&panel));
    tap(&t,82,128);assert(rgds_panel_poll(&panel,&t,0)==0);
    assert(panel.floor_view==4&&gPortFloorReq==4);
    gPortFloorMap.mapSlot=4;gPortFloorMap.curRoomIndex=2;gPortFloorMap.serial++;
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(at(225,90)[0]==110&&at(225,90)[1]==210&&at(225,90)[2]==255);
    assert(panel.floor_snapshot.tex==panel.floor_source&&panel.floor_ready);
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(!rgds_panel_draw(&panel));
    compositions=panel.map_compositions;
    for(int i=0;i<20;i++){
        update();gPortFloorMap.serial++;rgds_panel_poll(&panel,&t,0);
        assert(!rgds_panel_draw(&panel)&&panel.map_compositions==compositions);
    }
    /* Pause must not treat the reused map DMA buffer as a room map. Nor
     * may a mutation of the borrowed floor buffer or metadata leak. */
    gPortMenuInput=1;
    memset(map,0,sizeof map);
    memset(floor_tex,0,sizeof floor_tex);gPortFloorMap.pal[2]=0;
    gPortFloorMap.slot[0]=7;gPortFloorMap.label[0]=9;
    for(int i=0;i<6;i++){gPortPlaySerial++;gPortHudSerial++;rgds_panel_poll(&panel,&t,0);rgds_panel_draw(&panel);}
    assert(panel.floor_snapshot.slot[0]==3&&panel.floor_snapshot.label[0]==5);
    assert(at(225,90)[0]==110&&at(225,90)[1]==210&&at(225,90)[2]==255);
    assert(panel.map_live&&panel.map_snapshot.tex==panel.map_source&&panel.map_source[0]==255);
    assert(panel.floor_view==4&&panel.floor_count==2);
    tap(&t,170,180);assert(rgds_panel_poll(&panel,&t,0)==0);
    assert(panel.floor_view==-1&&gPortFloorReq==-1);
    tap(&t,82,109);rgds_panel_poll(&panel,&t,0);
    assert(panel.floor_view==3&&gPortFloorReq==3&&!panel.floor_ready);
    assert(rgds_panel_draw(&panel));
    tap(&t,280,210);assert(rgds_panel_poll(&panel,&t,0)==0&&gPortTouchBoots==0);
    tap(&t,220,222);assert(rgds_panel_poll(&panel,&t,0)==0&&gPortTouchPage==-1);
    gPortMenuInput=0;memset(map,0xff,sizeof map);
    gPortFloorMap.numFloors=0;gPortFloorMap.serial++;
    update();rgds_panel_poll(&panel,&t,0);
    assert(panel.floor_count==0&&panel.floor_view==-1&&gPortFloorReq==-1);
    puts("PASS: real donor floor slots, fresh export, two CI4 halves, visited palette, current-room highlight, pause retention and dungeon exit");
    /* Compass-only dungeon: donor supplies coordinates without map texels.
     * Yaw zero must point down (+Z), not up. */
    gPortMinimap.tex=NULL;gPortMinimap.playerX=8;gPortMinimap.playerY=8;
    gPortMinimap.startX=0;gPortMinimap.startY=0;gPortMinimap.playerYaw=0;
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(panel.map_live&&!panel.map_snapshot.tex);
    assert(at(160,124)[0]==250&&at(160,124)[1]==240);
    assert(at(160,112)[0]!=250);
    gPortMinimap.playerYaw=0x4000;update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(at(165,119)[0]==250&&at(165,119)[1]==240);
    gPortMinimap.tex=map;update();rgds_panel_poll(&panel,&t,0);rgds_panel_draw(&panel);
    puts("PASS: donor compass-only map, +Z/+X yaw, and owned room map while paused");

    /* Cutscene is visible, yet all virtual actions are suppressed, even
     * when Interface_Draw and the play serial go temporarily stale. */
    gPortInCutscene=1;update();tap(&t,26,210);
    assert(rgds_panel_poll(&panel,&t,0x8000)==0x8000);
    assert(panel.active&&!panel.touch_allowed&&gPortTouchOcarina==0);
    assert(rgds_panel_draw(&panel));assert(at(278,20)[0]==77);
    hud.valid=0;gPortHudIconSeg=NULL;
    for(int i=0;i<6;i++){
        tap(&t,280,210);assert(rgds_panel_poll(&panel,&t,0x4000)==0x4000);
        assert(panel.active&&!panel.touch_allowed&&gPortTouchBoots==0&&gPortTouchPage==-1);
        rgds_panel_draw(&panel);
    }
    assert(panel.hud.health==48&&at(278,20)[0]==77);
    tap(&t,100,222);assert(rgds_panel_poll(&panel,&t,0)==0&&gPortTouchPage==-1);
    assert(rgds_touch_bottom(&t,RGDS_TOUCH_DOWN,8,280,20));
    assert(rgds_panel_poll(&panel,&t,0)==0);
    gPortInCutscene=0;hud.valid=1;gPortHudIconSeg=icons;update();
    assert(rgds_panel_poll(&panel,&t,0)==0&&panel.touch_allowed);
    assert(!rgds_touch_bottom(&t,RGDS_TOUCH_MOVE,8,280,20));
    assert(rgds_panel_draw(&panel));
    /* Existing platform reset calls init unconditionally: this must retain
     * the current save's owned HUD, without requiring a platform edit. */
    rgds_panel_init(&panel);rgds_touch_reset(&t);hud.valid=0;gPortHudIconSeg=NULL;
    assert(rgds_panel_poll(&panel,&t,0)==0&&panel.active&&!panel.touch_allowed);
    assert(rgds_panel_draw(&panel));assert(at(278,20)[0]==77&&!panel.map_live);
    /* Full reset (including file select) cannot treat old nonzero serials
     * or a leftover valid-looking save as the next save. */
    rgds_panel_retire_scene(&panel,&t,0);hud.valid=1;
    assert(rgds_panel_poll(&panel,&t,0)==0&&!panel.active&&!panel.icon_mask);
    assert(rgds_panel_draw(&panel));assert(!memcmp(idle_pixel,at(160,100),sizeof idle_pixel));
    hud.health=16;hud.cItem[0]=0xff;
    PortRgds_HudSessionBegin();rgds_panel_init(&panel);
    assert(panel.active&&panel.hud.health==16&&!panel.icon_mask&&!panel.touch_allowed);
    update();
    assert(rgds_panel_poll(&panel,&t,0)==0&&panel.active&&panel.hud.health==16);
    assert(rgds_panel_draw(&panel)&&!(panel.icon_mask&1));
    puts("PASS: persistent cutscene HUD, owned icon snapshot, stale input rejection, same-save retirement and new-save isolation");
    rgds_touch_reset(&t);rgds_panel_probe(&panel,&t);
    assert(at(20,20)[1]==255&&at(20,20)[2]==255);
    assert(at(300,20)[0]==255&&at(300,20)[2]==255);
    assert(at(20,220)[0]==255&&at(20,220)[1]==128);
    assert(at(300,220)[0]==128&&at(300,220)[2]==255);
    assert(rgds_touch_stacked(&t,RGDS_TOUCH_DOWN,7,1023,1535,1024,1536));
    assert(t.x==319&&t.y==239);rgds_panel_probe(&panel,&t);assert(at(319,239)[0]==255&&at(319,239)[1]==255);
    puts("PASS: swizzled live-data fixtures, map changes, independent physical input, top touch rejection, C buttons, ocarina/boots requests, cutscene gating");

    /* Phase 2: Interactive Items, Gear, Quest, Map Zoom, Full Bottom HUD, and Touch Safety. */
    rgds_panel_retire_scene(&panel,&t,0);
    panel.show_enemy_hp=1;
    hud.valid=1;hud.touchSafe=1;hud.linkAge=1;hud.walletCapacity=200;hud.rupees=150;
    hud.questItems=(1u<<18)|(1u<<0)|(1u<<12)|(1u<<21)|(1u<<22)|(2u<<28);
    hud.gsTokens=42;hud.dungeonItems=7;hud.agonyActive=1;hud.targetActive=1;hud.targetHp=5;hud.targetMaxHp=10;
    PortRgds_HudSessionBegin();rgds_panel_init(&panel);
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    /* Map zoom toggle & persistence flag. */
    assert(panel.map_zoom==0);
    update();tap(&t,235,44);rgds_panel_poll(&panel,&t,0);
    assert(panel.map_zoom==1&&panel.map_zoom_dirty==1);
    assert(rgds_panel_draw(&panel));
    drag_before_poll(&t,135,222,182,222);rgds_panel_poll(&panel,&t,0);
    assert(panel.page==PANEL_PAGE_MAP);
    /* Items page: select child-allowed Bomb (slot 2) and assign to C-Down (index 1). */
    update();tap(&t,135,222);rgds_panel_poll(&panel,&t,0);assert(panel.page==PANEL_PAGE_ITEMS&&rgds_panel_draw(&panel));
    drag_before_poll(&t,71+2*30+14,40+14,280,80);rgds_panel_poll(&panel,&t,0);
    assert(panel.selected_item_slot==-1&&gPortTouchAssignC==-1);
    update();tap(&t,71+2*30+14,40+14);rgds_panel_poll(&panel,&t,0);assert(panel.selected_item_slot==2);
    update();tap(&t,280,80);rgds_panel_poll(&panel,&t,0);
    assert(gPortTouchAssignC==1&&gPortTouchAssignSlot==2&&panel.selected_item_slot==-1);
    gPortTouchAssignC=-1;gPortTouchAssignSlot=-1;
    /* Age restriction: Child Link cannot select Adult Bow (slot 3). */
    update();tap(&t,71+3*30+14,40+14);rgds_panel_poll(&panel,&t,0);
    assert(panel.selected_item_slot==-1&&panel.page_notice==1);
    /* Gear page: equip owned Kokiri Shield (type 1, val 1), reject Adult Hover Boots (type 3, val 3) as child. */
    update();tap(&t,182,222);rgds_panel_poll(&panel,&t,0);assert(panel.page==PANEL_PAGE_GEAR&&rgds_panel_draw(&panel));
    drag_before_poll(&t,128+10,40+38+10,280,80);rgds_panel_poll(&panel,&t,0);
    assert(gPortTouchEquip==-1);
    update();tap(&t,128+2*40+10,40+3*38+10);rgds_panel_poll(&panel,&t,0);
    assert(gPortTouchEquip==-1&&panel.page_notice==1);
    update();tap(&t,128+0*40+10,40+1*38+10);rgds_panel_poll(&panel,&t,0);
    assert(gPortTouchEquip==((1<<4)|1));
    gPortTouchEquip=-1;
    /* Quest page renders cleanly without redundant redraws. */
    update();tap(&t,230,222);rgds_panel_poll(&panel,&t,0);assert(panel.page==PANEL_PAGE_QUEST&&rgds_panel_draw(&panel));
    assert(!rgds_panel_draw(&panel));
    /* Touch safety: held touch across unsafe state (dialogue/transition) is locked out until release. */
    assert(rgds_touch_bottom(&t,RGDS_TOUCH_DOWN,9,135,222));
    hud.touchSafe=0;update();rgds_panel_poll(&panel,&t,0);
    assert(!panel.touch_allowed&&panel.touch_lockout);
    hud.touchSafe=1;update();
    assert(rgds_touch_bottom(&t,RGDS_TOUCH_DOWN,10,135,222));
    rgds_panel_poll(&panel,&t,0);
    assert(panel.page==PANEL_PAGE_QUEST); /* still locked out until finger lifts */
    assert(rgds_touch_bottom(&t,RGDS_TOUCH_UP,10,135,222));
    rgds_panel_poll(&panel,&t,0);
    assert(!panel.touch_lockout);
    /* Age change clears selection and rejects any touch on that tick. */
    tap(&t,135,222);hud.linkAge=0;update();rgds_panel_poll(&panel,&t,0);
    assert(panel.page==PANEL_PAGE_QUEST&&!panel.touch_lockout);
    assert(rgds_panel_draw(&panel));
    /* Autosave UI feedback is emitted only after the durable commit result.
     * Its timer changes every logic tick, but visible state redraws once on
     * appearance and once on expiry, not continuously while it is shown. */
    assert(!rgds_panel_draw(&panel));
    rgds_panel_autosave_result(0);
    assert(!rgds_panel_draw(&panel));
    rgds_panel_autosave_result(1);
    assert(rgds_panel_draw(&panel)&&at(6,162)[0]==22);
    unsigned save_notice_redraws=panel.hud_redraws;
    for(int i=0;i<39;i++){
        update();assert(rgds_panel_poll(&panel,&t,0)==0);
        assert(!rgds_panel_draw(&panel));
    }
    assert(panel.hud_redraws==save_notice_redraws);
    update();assert(rgds_panel_poll(&panel,&t,0)==0);
    assert(rgds_panel_draw(&panel)); /* expiry clears the one-shot badge */
    assert(!rgds_panel_draw(&panel));
    /* Starting another save session cannot inherit an old notification. */
    PortRgds_HudSessionEnd();PortRgds_HudSessionBegin();rgds_panel_init(&panel);
    update();rgds_panel_poll(&panel,&t,0);assert(rgds_panel_draw(&panel));
    assert(!rgds_panel_draw(&panel));
    puts("PASS: Phase 2 interactive Items/Gear/Quest/Map zoom, full bottom HUD, and touch safety");
    return 0;
}
