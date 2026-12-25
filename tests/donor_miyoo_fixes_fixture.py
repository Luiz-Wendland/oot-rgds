#!/usr/bin/env python3
"""Exercise exact patched donor fragments with synthetic game/graphics state.

This does not execute the game or compile asset-dependent translation units.
It catches disconnected hooks, preprocessor/comment mistakes, option behavior,
and divergent map predicates on either display.
"""
import pathlib
import re
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
donor = pathlib.Path(sys.argv[1])
def read(path):
    return (donor / path).read_text()
def one_between(text, begin, end):
    assert text.count(begin) == 1, begin
    i = text.index(begin)
    j = text.index(end, i)
    return text[i:j]
def code(text):
    return re.sub(r"/\*[\s\S]*?\*/|//[^\n]*", "", text)
zo = read("src/overlays/actors/ovl_En_Zo/z_en_zo.c")
water = read("src/overlays/actors/ovl_En_Encount1/z_en_encount1.c")
water_bind = (root / "port/native_water_spawn.c").read_text()
map_src = read("src/code/z_map_exp.c")
map_bind = (root / "port/native_map_upper_bind.c").read_text()
player = read("src/overlays/actors/ovl_player_actor/z_player.c")
pause = read("src/overlays/misc/ovl_kaleido_scope/z_kaleido_scope.c")
ge = read("src/overlays/actors/ovl_En_Ge3/z_en_ge3.c")
map_data = read("src/code/z_map_data.c")
assert "sOwEntranceFlag[20]" in map_data
assert "sOwEntranceIconPosX[24]" in map_data
assert "sOwEntranceIconPosY[24]" in map_data
# z_en_encount1.c and z_map_exp.c are pristine: hooks live in port/ binders.
assert "PORT_RGDS_NATIVE" not in code(water)
assert "Map_RgdsEntranceVisible" not in code(map_src)
assert "rgds_fix_rules.h" not in code(map_src)
assert code(map_bind).count("if (Map_RgdsEntranceVisible(mapIndex))") == 2
assert "gMapData->owEntranceIconPosY[sEntranceIconMapIndex] << 2" not in code(map_bind)
assert "(gMapData->owEntranceIconPosY[sEntranceIconMapIndex] + 8) * 4" in code(map_bind)
for src in (map_bind, player):
    assert '#include "rgds_fix_rules.h"' in code(src)
flags = (root / "port/native_actor_flags.h").read_text()
gameplay = (root / "port/native_gameplay.c").read_text()
assert code(zo).count("GET_EVENTCHKINF(EVENTCHKINF_GAVE_LETTER_TO_KING_ZORA)") == 1
zora_fragment = one_between(flags,"static inline int rgds_zora_event(","#undef GET_EVENTCHKINF")
water_fragment = one_between(water_bind,
    "                if ((player->actor.depthInWater != BGCHECK_Y_MIN)",
    "                spawnPos.y = floorY;")
map_fragment = one_between(map_bind, "static int Map_RgdsEntranceVisible(", "\nstatic s32 Minimap_ExportToBottomRgds(")
idle_fragment = one_between(player,
    "#ifdef PORT_RGDS_NATIVE\n                    extern int PortRgds_FixTwoHandedIdleEnabled",
    "                        //! @bug It is possible")
lr_fragment = one_between(pause,
    "    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 90, 100, 130, 255);",
    "    if (pauseCtx->cursorSpecialPos != 0) {")
ge_fragment = one_between(ge,
    "s32 EnGe3_OverrideLimbDraw(PlayState* play, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot, void* thisx) {\n",
    "\nvoid EnGe3_PostLimbDraw")
ge_fragment += one_between((root / "port/native_gerudo.h").read_text(),"static s32 rgds_gerudo_limb(","static inline void rgds_draw_gerudo(")
# The copied fragments are private temporary compiler input, not checked-in assets.
src = r'''
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "rgds_fix_rules.h"
#define PORT_RGDS_NATIVE 1
#define EVENTCHKINF_GAVE_LETTER_TO_KING_ZORA 0
#define EVENTCHKINF_31 1
#define GET_EVENTCHKINF(k) (event_bits & (1u << (k)))
static unsigned event_bits;
static int enabled;
int PortRgds_FixZoraHintEnabled(void){return enabled;}
int PortRgds_FixWaterSpawnsEnabled(void){return enabled;}
int PortRgds_FixEntranceIconsEnabled(void){return enabled;}
int PortRgds_FixTwoHandedIdleEnabled(void){return enabled;}
int PortRgds_FixPauseLREnabled(void){return enabled;}
int PortRgds_FixGerudoClothesEnabled(void){return enabled;}
#define EVENTCHKINF_MASK(k) (1u << (k))
''' + zora_fragment + r'''
static int zora(void) {
    assert(rgds_zora_event(EVENTCHKINF_31)==(int)(event_bits&2));
    return rgds_zora_event(EVENTCHKINF_GAVE_LETTER_TO_KING_ZORA) ? 0x4010 : 0x400F;
}
#define BGCHECK_Y_MIN (-32000.0f)
typedef struct { int rightHandType, currentShield, melee;
    struct { float depthInWater; struct {struct {float y;} pos;} world;} actor;
} Player;
static int water_allows(float floorY, float y, float depth) {
    Player state={0}, *player=&state;
    state.actor.world.pos.y=y; state.actor.depthInWater=depth;
    do {
''' + water_fragment + r'''
        return 1;
    } while(0);
    return 0;
}
typedef struct {unsigned short *owEntranceFlag; short *owEntranceIconPosY;} MapData;
static MapData map_storage, *gMapData=&map_storage;
static int sEntranceIconMapIndex;
static struct {struct {struct {unsigned short infTable[30];} info;} save;} gSaveContext;
#define INFTABLE_INDEX_1AX 26
''' + map_fragment + r'''
#define PLAYER_MODELTYPE_RH_SHIELD 1
#define PLAYER_SHIELD_NONE 0
#define FIDGET_SWORD_SWING 3
#define FIDGET_ADJUST_SHIELD 4
static int Player_GetMeleeWeaponHeld2(Player* p){return p->melee;}
static int idle_allows(Player *this,int commonType){
''' + idle_fragment + r'''
        return 1;
    }
    return 0;
}
typedef int s32;
typedef int Gfx;
typedef struct {float x,y,z;} Vec3f;
typedef struct {short x,y,z;} Vec3s;
typedef struct {int unused;} PlayState;
typedef struct {struct {int y;} headRot;} EnGe3;
#define OOT_VERSION 0
#define PAL_1_1 4
#define FALLTHROUGH ((void)0)
#define GERUDO_RED_LIMB_VEIL 1
#define GERUDO_RED_LIMB_R_SWORD 2
#define GERUDO_RED_LIMB_L_SWORD 3
#define GERUDO_RED_LIMB_HEAD 4
#define GERUDO_RED_LIMB_NECK 5
#define false 0
#define OPEN_DISPS(...) ((void)0)
#define CLOSE_DISPS(...) ((void)0)
#define gDPPipeSync(...) ((void)0)
static unsigned env_color,prim_color,left_color,right_color;
static unsigned color(unsigned r,unsigned g,unsigned b,unsigned a){
    return (r<<24)|(g<<16)|(b<<8)|a;
}
#define gDPSetEnvColor(d,r,g,b,a) (env_color=color(r,g,b,a))
#define gDPSetPrimColor(d,m,l,r,g,b,a) (prim_color=color(r,g,b,a))
''' + ge_fragment + r'''
#define gInfoPanelBgDL 0
#define gLButtonIconDL 1
#define gRButtonIconDL 2
#define gSPVertex(...) ((void)0)
#define gSPDisplayList(d,id) do { if ((id)==1)left_color=prim_color; if((id)==2)right_color=prim_color; } while(0)
#define PAUSE_CURSOR_PAGE_LEFT 1
#define PAUSE_CURSOR_PAGE_RIGHT 2
#define PAUSE_MAIN_STATE_IDLE 0
static unsigned sLRSelectedPrimR=12,sLRSelectedPrimG=34,sLRSelectedPrimB=56,sLRSelectedPrimA=78;
static void draw_lr(int selected){
    struct {int cursorSpecialPos, mainState;} pause={selected,0}, *pauseCtx=&pause;
''' + lr_fragment + r'''
}
int main(void) {
    for(enabled=0;enabled<2;enabled++)for(event_bits=0;event_bits<4;event_bits++)
        assert(zora()==((event_bits&1u)||(enabled&&(event_bits&2u))?0x4010:0x400F));
    enabled=0; assert(water_allows(95,100,10)); assert(water_allows(1,100,BGCHECK_Y_MIN));
    enabled=1; assert(!water_allows(95,100,10)); assert(water_allows(115,100,10));
    unsigned short flags[20]={0}; short ys[24]={0};
    flags[2]=0xFFFF; flags[3]=5; ys[23]=-833;
    map_storage.owEntranceFlag=flags; map_storage.owEntranceIconPosY=ys;
    sEntranceIconMapIndex=23;
    assert(Map_RgdsEntranceVisible(2)); assert(!Map_RgdsEntranceVisible(20));
    assert(!Map_RgdsEntranceVisible(3)); gSaveContext.save.info.infTable[26]=1u<<5;
    assert(Map_RgdsEntranceVisible(3));
    sEntranceIconMapIndex=22; assert(!Map_RgdsEntranceVisible(2));
    enabled=0; assert(Map_RgdsEntranceVisible(2));
    Player p={0}; p.melee=1;
    assert(!idle_allows(&p,0)); enabled=1; assert(idle_allows(&p,0));
    p.rightHandType=1; assert(!idle_allows(&p,1)); p.currentShield=1; assert(idle_allows(&p,1));
    enabled=0; draw_lr(0); assert(left_color==color(90,100,130,255)); assert(right_color==color(180,210,255,220));
    enabled=1; draw_lr(0); assert(left_color==right_color);
    draw_lr(1); assert(left_color==color(12,34,56,78)&&right_color==color(180,210,255,220));
    draw_lr(2); assert(right_color==color(12,34,56,78)&&left_color==color(180,210,255,220));
    EnGe3 actor={{2}}; Vec3s rot={0}; Gfx* dl=(Gfx*)1;
    enabled=0; env_color=0xDEADBEEF; rgds_gerudo_limb(0,GERUDO_RED_LIMB_HEAD,&dl,0,&rot,&actor);
    assert(rot.x==2&&env_color==0xDEADBEEF);
    enabled=1; rgds_gerudo_limb(0,GERUDO_RED_LIMB_HEAD,&dl,0,&rot,&actor);
    assert(rot.x==4&&env_color==color(80,60,10,255));
    rgds_gerudo_limb(0,6,&dl,0,&rot,&actor); assert(env_color==color(140,0,0,255));
    rgds_gerudo_limb(0,GERUDO_RED_LIMB_VEIL,&dl,0,&rot,&actor); assert(dl==0);
    puts("PASS: all six actual donor fix fragments, synthetic state, no assets");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-donor-fixes-") as tmp:
    path = pathlib.Path(tmp)
    (path / "fixture.c").write_text(src)
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-Wno-unused-parameter", "-Wno-implicit-fallthrough",
                    "-I", str(root / "port"), str(path / "fixture.c"),
                    "-o", str(path / "fixture")], check=True)
    subprocess.run([str(path / "fixture")], check=True)


# 0103: extract the new real donor branches, not copies of the rules.
parameter = read("src/code/z_parameter.c")
stage = read("src/overlays/actors/ovl_En_Dnt_Demo/z_en_dnt_demo.c")
floor = read("src/overlays/actors/ovl_Obj_Switch/z_obj_switch.c")
darunia = read("src/overlays/actors/ovl_En_Du/z_en_du.c")
player_lib = read("src/code/z_player_lib.c")
assert code(darunia).count("Animation_ChangeByInfo(") == 8
assert code(floor).count("Actor_SetFocus(") == 1
assert code(stage).count("GET_ITEMGETINF(ITEMGETINF_FOREST_STAGE_NUT_UPGRADE)") == 1
saw_fragment = one_between(parameter,
    "#ifdef PORT_RGDS_NATIVE\n        extern int PortRgds_FixDekuNutUpgradeEnabled",
    "\n        temp = INV_CONTENT(item);")
stage_fragment = one_between(flags, "static inline int rgds_stage_claimed(","#undef GET_ITEMGETINF")
floor_fragment = one_between(gameplay, "void rgds_switch_focus(","void rgds_dance_animation(")
dance_fragment = one_between(gameplay, "void rgds_dance_animation(","extern void EnKz_Mweep")
eye_fragment = one_between(player_lib,
    "#ifdef PORT_RGDS_NATIVE\n    extern int PortRgds_FixSleepingEyesEnabled",
    "\n#ifndef AVOID_UB")
src = r'''
#include <assert.h>
#include <stdio.h>
#include "rgds_fix_rules.h"
#define PORT_RGDS_NATIVE 1
static int enabled, stage_flag, owns, merchant, level, mask, adult;
int PortRgds_FixDekuNutUpgradeEnabled(void){return enabled;}
int PortRgds_FixFloorSwitchesEnabled(void){return enabled;}
int PortRgds_FixDaruniaDanceEnabled(void){return enabled;}
int PortRgds_FixSleepingEyesEnabled(void){return enabled;}
#define ITEM_POACHERS_SAW 1
#define ITEM_DEKU_NUT 2
#define ITEMGETINF_FOREST_STAGE_NUT_UPGRADE 0
#define GET_ITEMGETINF(k) (stage_flag)
#define SET_ITEMGETINF(k) (stage_flag = 1)
#define GET_INFTABLE(k) (merchant)
#define INV_CONTENT(k) (owns ? ITEM_DEKU_NUT : 0)
#define CUR_UPG_VALUE(k) (level)
#define PLAYER_MASK_SKULL 1
#define Player_GetMask(play) (mask)
static void receive_trade(int item) {
''' + saw_fragment + r'''
}
''' + stage_fragment + r'''
static int judge(void) {
    assert(rgds_stage_claimed(1)==stage_flag);
    return !rgds_stage_claimed(ITEMGETINF_FOREST_STAGE_NUT_UPGRADE) && mask != PLAYER_MASK_SKULL;
}
typedef float f32;
typedef struct { int params; struct {struct {float y;} pos;} home, world; } Actor;
static float focus;
static void Actor_SetFocus(Actor *a,float offset){focus=a->world.pos.y+offset;}
''' + floor_fragment + r'''
static float switch_y(int type,int params) {
    Actor actor={0};
    actor.params=(params&~15)|type;
    actor.home.pos.y=10.0f;
    actor.world.pos.y=type<2?11.0f:20.0f;
    rgds_switch_focus(&actor,2.0f);
    assert(focus==actor.world.pos.y+2.0f);
    return actor.world.pos.y;
}
typedef int s32;
enum { ENDU_ANIM_7=7,ENDU_ANIM_8,ENDU_ANIM_9,ENDU_ANIM_10,
       ENDU_ANIM_11,ENDU_ANIM_12,ENDU_ANIM_13,ENDU_ANIM_14 };
typedef struct {float playSpeed; int anim, morph, mode;} AnimationInfo;
typedef struct {AnimationInfo selected;} EnDu;
typedef AnimationInfo SkelAnime;
static AnimationInfo sAnimationInfo[15];
static void Animation_ChangeByInfo(AnimationInfo* dst, AnimationInfo* table,int i){*dst=table[i];}
''' + dance_fragment + r'''
#define CS_STATE_IDLE 0
#define PLAYER_EYES_CLOSED 2
#define GET_PLAYER(play) ((play)->player)
#define LINK_IS_ADULT adult
typedef struct {int id;} Cue;
typedef struct {void* player; struct {int state; Cue* playerCue;} csCtx;} Play;
static int draw_eyes(Play* play,void* data,int eyesIndex) {
''' + eye_fragment + r'''
    return eyesIndex;
}
int main(void) {
    enabled=0; stage_flag=0; receive_trade(ITEM_POACHERS_SAW); assert(stage_flag);
    enabled=1; stage_flag=0; receive_trade(ITEM_POACHERS_SAW); assert(!stage_flag);
    receive_trade(8); assert(!stage_flag);
    for(enabled=0;enabled<2;enabled++)for(stage_flag=0;stage_flag<2;stage_flag++)
      for(owns=0;owns<2;owns++)for(merchant=0;merchant<2;merchant++)
        for(level=0;level<4;level++)for(mask=1;mask<=2;mask++){
            int expected=mask!=PLAYER_MASK_SKULL &&
                (enabled? ((!merchant||owns)&&level<3&&level==owns+merchant):!stage_flag);
            int old=stage_flag; assert(judge()==expected); assert(stage_flag==old);
        }
    enabled=0; assert(switch_y(0,0x1200)==11.0f); assert(switch_y(0,0x3A00)==11.0f);
    enabled=1; assert(switch_y(0,0x1200)==10.0f); assert(switch_y(0,0x3A00)==10.0f);
    assert(switch_y(1,0x3A00)==11.0f); assert(switch_y(0,0x1300)==11.0f); assert(switch_y(2,0x1200)==20.0f);
    EnDu du={0};
    for(int i=0;i<15;i++)sAnimationInfo[i]=(AnimationInfo){1.0f,i,17+i,3};
    for(enabled=0;enabled<2;enabled++)for(int i=0;i<15;i++){
        rgds_dance_animation(&du.selected,sAnimationInfo,i);
        float expected=!enabled?1.0f:(i==7||i==9||i==13)?0.78f:(i==8||i==10)?0.77f:1.0f;
        assert(du.selected.playSpeed==expected);
        assert(du.selected.anim==i&&du.selected.morph==17+i&&du.selected.mode==3);
        assert(sAnimationInfo[i].playSpeed==1.0f);
    }
    int main_player=0, preview=0; Cue cue={28}; Play play={&main_player,{1,&cue}};
    enabled=0; adult=0; assert(draw_eyes(&play,&main_player,4)==4);
    enabled=1; assert(draw_eyes(&play,&main_player,4)==PLAYER_EYES_CLOSED);
    cue.id=29; assert(draw_eyes(&play,&main_player,0)==PLAYER_EYES_CLOSED);
    assert(draw_eyes(&play,&preview,4)==4);
    adult=1; assert(draw_eyes(&play,&main_player,4)==4); adult=0;
    cue.id=30; assert(draw_eyes(&play,&main_player,4)==4);
    cue.id=28; play.csCtx.state=CS_STATE_IDLE; assert(draw_eyes(&play,&main_player,4)==4);
    play.csCtx.state=1; play.csCtx.playerCue=NULL; assert(draw_eyes(&play,&main_player,4)==4);
    puts("PASS: native progression and animation services with donor trade and eye rules");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-donor-progress-") as tmp:
    path = pathlib.Path(tmp)
    (path / "fixture.c").write_text(src)
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-I", str(root / "port"), str(path / "fixture.c"),
                    "-o", str(path / "fixture")], check=True)
    subprocess.run([str(path / "fixture")], check=True)


# 0104: camera hooks removed from the donor delta; verify pristine donor z_camera.c,
# keep the real z_player.c vine fix test, and exercise the real port/ camera modules.
camera = read("src/code/z_camera.c")
player = read("src/overlays/actors/ovl_player_actor/z_player.c")
native_camera = (root / "port/native_camera.c").read_text()
native_drift = (root / "port/native_camera_drift.c").read_text()
native_bind = (root / "port/native_camera_surface_bind.c").read_text()

# z_camera.c is pristine: no PORT_RGDS_NATIVE hooks remain in the donor delta.
assert "PORT_RGDS_NATIVE" not in code(camera)
assert "Camera_RgdsGeoToVec3f(" not in code(camera)
assert "rgds_camera_reset" not in code(camera)
assert "rgds_camera_before_update" not in code(camera)
assert "Camera_RgdsSurfaceView" not in code(camera)

# The vine hook survives in z_player.c (untouched by the camera delta removal).
vine = one_between(player,
    "#ifdef PORT_RGDS_NATIVE\n        {\n            extern int PortRgds_FixVineFallEnabled",
    "\n        sShapeYawToTouchedWall = ABS(yawDiff);")

# Verify the real port/ modules carry the expected entry points.
trig = one_between(native_camera, "Vec3f Camera_RgdsGeoToVec3f(",
                   "\nvoid rgds_camera_reset(")
assert "0x3FFF" in trig and "0xFFFCu" in trig
surface_wrap = one_between(native_bind, "Vec3s Camera_Update(Camera* camera) {", "\n}")
assert "CameraTerra_DonorUpdate(camera)" in surface_wrap
assert "rgds_camera_before_update(camera)" in surface_wrap

# 0104a: real z_player.c vine fragment + real native_camera.c Camera_RgdsGeoToVec3f.
src = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#define PORT_RGDS_NATIVE 1
#define __3DS__ 1
typedef int16_t s16;
typedef uint16_t u16;
typedef int32_t s32;
typedef float f32;
typedef struct {float x,y,z;} Vec3f;
typedef struct {float r; s16 pitch,yaw;} VecGeo;
static int drift_on,vine_on;
int PortRgds_FixCameraDriftEnabled(void){return drift_on;}
int PortRgds_FixVineFallEnabled(void){return vine_on;}
static Vec3f OLib_VecGeoToVec3f(VecGeo* g){return (Vec3f){g->r,123.0f,456.0f};}
''' + trig + r'''
#define WALL_FLAG_3 8u
typedef struct {struct {s16 x,y,z;} normal; unsigned flags;} CollisionPoly;
typedef struct {int colCtx;} PlayState;
typedef struct {struct {
    s16 wallYaw; int wallBgId; CollisionPoly* wallPoly;
    struct {Vec3f pos;} world; struct {struct {s16 y;} rot;} shape;
} actor;} Player;
static unsigned sTouchedWallFlags;
static CollisionPoly old_wall={{0,0,1},WALL_FLAG_3},new_wall={{1,0,0},0};
static int ray_calls,ray_mode;
static float Math_CosS(int a){return cosf((float)(u16)a*3.14159265358979323846f/32768.0f);}
static float Math_SinS(int a){return sinf((float)(u16)a*3.14159265358979323846f/32768.0f);}
static s16 Math_Atan2S(s16 z,s16 x){(void)z;(void)x;return 1234;}
static unsigned SurfaceType_GetWallFlags(int* ctx,CollisionPoly* p,int bg){(void)ctx;(void)bg;return p->flags;}
static int BgCheck_EntityLineTest1(int* ctx,Vec3f* a,Vec3f* b,Vec3f* out,CollisionPoly** poly,
    bool walls,bool floors,bool ceilings,bool one_face,s32* bg){
    (void)ctx;(void)out;
    assert(walls&&!floors&&!ceilings&&one_face);
    assert(a->y==36.0f&&b->y==36.0f);
    float dx=b->x-a->x,dz=b->z-a->z;
    assert(fabsf(dx*dx+dz*dz-4900.0f)<0.02f);
    ray_calls++; *poly=ray_mode==2?NULL:&new_wall; *bg=9;
    return ray_mode!=0;
}
static s16 recheck(PlayState* play,Player* this,s16 yawDiff){
''' + vine + r'''
    return yawDiff;
}
int main(void){
    VecGeo geo={.r=10.0f,.pitch=0,.yaw=0};
    drift_on=0; Vec3f v=Camera_RgdsGeoToVec3f(&geo); assert(v.y==123.0f);
    drift_on=1;
    for(int y=0;y<65536;y+=1009)for(int p=-16000;p<=16000;p+=4000){
        geo.yaw=(s16)y;geo.pitch=(s16)p;v=Camera_RgdsGeoToVec3f(&geo);
        assert(fabsf(v.x*v.x+v.y*v.y+v.z*v.z-100.0f)<0.001f);
    }
    geo.yaw=0x4000;geo.pitch=0;v=Camera_RgdsGeoToVec3f(&geo);
    assert(v.x>9.999f&&fabsf(v.z)<0.001f);
    Player link={0};PlayState play={0};link.actor.world.pos.y=10.0f;
    link.actor.wallPoly=&old_wall;link.actor.wallBgId=2;
    vine_on=0;sTouchedWallFlags=WALL_FLAG_3;assert(recheck(&play,&link,20)==20&&ray_calls==0);
    vine_on=1;sTouchedWallFlags=0;assert(recheck(&play,&link,20)==20&&ray_calls==0);
    sTouchedWallFlags=WALL_FLAG_3;ray_mode=0;assert(recheck(&play,&link,20)==20&&ray_calls==1);
    assert(link.actor.wallPoly==&old_wall);
    ray_mode=2;assert(recheck(&play,&link,20)==20&&ray_calls==2&&link.actor.wallPoly==&old_wall);
    ray_mode=1;assert(recheck(&play,&link,20)!=(s16)20&&ray_calls==3);
    assert(link.actor.wallPoly==&new_wall&&link.actor.wallBgId==9&&link.actor.wallYaw==1234);
    assert(sTouchedWallFlags==0);
    puts("PASS: camera geo and actual z_player.c vine fix fragment");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-donor-vine-") as tmp:
    path = pathlib.Path(tmp)
    (path / "fixture.c").write_text(src)
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    str(path / "fixture.c"), "-lm", "-o", str(path / "fixture")], check=True)
    subprocess.run([str(path / "fixture")], check=True)

# 0104b: compile the real port/ camera modules (drift, normal1, unique1,
# surface_bind, native_camera) against actual donor headers and verify
# behavioral equivalence for trig, LERP/ClampDist, swing, C-stick hold+wall,
# crit-health shake, ledge swing, init reset, and nested update save/restore.
port_cam_harness = r'''
#include <string.h>
#include "camera.h"
#include "olib.h"
#include "play_state.h"
#include "player.h"
#include "save.h"
#include "camera-table-types.h"

extern int puts(const char*);
extern int printf(const char*, ...);
#define CHECK(cond) do { if (!(cond)) { printf("CHECK FAILED line %d: %s\n", __LINE__, #cond); return 1; } } while (0)

extern Vec3f CameraTerra_GeoToVec3f(VecGeo* geo);
extern f32 Camera_LERPClampDist(Camera* camera, f32 dist, f32 min, f32 max);
extern f32 Camera_ClampDist(Camera* camera, f32 dist, f32 min, f32 max, s16 timer);
extern s32 Camera_Normal1(Camera* camera);
extern s32 Camera_Unique1(Camera* camera);
extern void* CameraTerra_InitMemset(void* dst, int value, size_t size);
extern Vec3s Camera_Update(Camera* camera);
extern void CameraTerra_LookAt(View* view, Vec3f* eye, Vec3f* at, Vec3f* up);

SaveContext gSaveContext;
static CameraModeValue sValues[10] = {
    { 10, 0 }, { 120, 0 }, { 200, 0 }, { 10, 0 }, { 3, 0 },
    { 20, 0 }, { 50, 0 }, { 60, 0 }, { 50, 0 }, { 0, 0 }
};
static CameraMode sModes[1] = { { 0, 10, sValues } };
CameraSetting sCameraSettings[CAM_SET_MAX];
s32 sCameraInterfaceField, sUpdateCameraDirection;
s8 gPortCamX, gPortCamY;

static int sDriftOn, sRightOn, sSwingOn, sShakeOn, sLedgeOn, sSurfaceOn;
static int sSwingCalls, sBgCalls, sCollided, sRngCalls, sLastFloorThresh, sWallCalls, sViewCalls, sBlocked;
static int sNestedSub;
static Camera sMainCam, sSubCam;
static PlayState sPlay;
static f32 sLastViewX;

int PortRgds_FixCameraDriftEnabled(void) { return sDriftOn; }
int PortRgds_RightCameraEnabled(void) { return sRightOn; }
int PortRgds_FixCameraSwingEnabled(void) { return sSwingOn; }
s32 PortRgds_CritHealthShakeEnabled(void) { return sShakeOn; }
int PortRgds_FixLedgeSwingEnabled(void) { return sLedgeOn; }
int PortRgds_FixSurfaceHopEnabled(void) { return sSurfaceOn; }

Vec3f OLib_VecGeoToVec3f(VecGeo* g) { Vec3f v = { g->r, 123.0f, 456.0f }; return v; }
f32 Player_GetHeight(Player* p) { (void)p; return 68.0f; }
f32 Math_SinS(s16 a) { return (f32)a / 32768.0f; }
f32 Rand_ZeroOne(void) { ++sRngCalls; return 0.5f; }
f32 Camera_LERPCeilF(f32 target, f32 cur, f32 step, f32 min) {
    f32 diff = target - cur;
    return fabsf(diff) >= min ? cur + diff * step : target;
}
s16 Camera_LERPCeilS(s16 target, s16 cur, f32 step, s16 min) {
    s16 diff = target - cur;
    return (diff < 0 ? -diff : diff) >= min ? cur + (s16)(diff * step) : cur;
}
s16 Camera_LERPFloorS(s16 target, s16 cur, f32 step, s16 min) {
    s16 diff = target - cur;
    sLastFloorThresh = min;
    return (diff < 0 ? -diff : diff) >= min ? cur + (s16)(diff * step + 0.5f) : cur;
}
VecGeo OLib_Vec3fDiffToVecGeo(Vec3f* a, Vec3f* b) {
    VecGeo g; g.r = b->z - a->z; g.yaw = (s16)(b->x - a->x); g.pitch = (s16)(b->y - a->y); return g;
}
Vec3f Camera_AddVecGeoToVec3f(Vec3f* a, VecGeo* g) {
    Vec3f r; r.x = a->x + g->yaw; r.y = a->y + g->pitch; r.z = a->z + g->r; return r;
}
s32 Camera_BGCheck(Camera* c, Vec3f* a, Vec3f* b) {
    (void)c; (void)a; ++sBgCalls;
    if (sCollided) b->x = 5.0f;
    return sCollided;
}
s16 Camera_GetPitchAdjFromFloorHeightDiffs(Camera* c, s16 y, s16 z) { (void)c; (void)y; (void)z; return 0; }
f32 Camera_ClampLERPScale(Camera* c, f32 x) { (void)c; return x; }
s32 Camera_CalcAtDefault(Camera* c, VecGeo* g, f32 y, s16 f) { (void)c; (void)g; (void)y; (void)f; return 1; }
s32 func_800458D4(Camera* c, VecGeo* g, f32 x, f32* y, s16 f) { (void)c; (void)g; (void)x; (void)y; (void)f; return 1; }
s32 func_80045B08(Camera* c, VecGeo* g, f32 x, s16 f) { (void)c; (void)g; (void)x; (void)f; return 1; }
s16 Camera_CalcDefaultPitch(Camera* c, s16 a, s16 b, s16 d) { (void)c; (void)a; return b + d; }
s16 Camera_CalcDefaultYaw(Camera* c, s16 a, s16 b, f32 x, f32 d) { (void)c; (void)a; (void)x; (void)d; return b; }
void func_80046E20(Camera* c, VecGeo* g, f32 d, f32 x, f32* s, SwingAnimation* a) {
    (void)c; (void)g; (void)d; (void)x; (void)s;
    ++sSwingCalls; a->swingUpdateRate = x;
}
PosRot Actor_GetFocus(Actor* actor) { PosRot p; (void)actor; memset(&p, 0, sizeof(p)); return p; }
s32 BgCheck_CameraLineTest1(CollisionContext* c, Vec3f* a, Vec3f* b, Vec3f* hit,
                            CollisionPoly** poly, s32 w, s32 f, s32 ce, s32 fa, s32* bg) {
    (void)c; (void)a; (void)b; (void)hit; (void)poly;
    (void)w; (void)f; (void)ce; (void)fa; (void)bg;
    ++sWallCalls; return sBlocked;
}
void View_LookAt(View* v, Vec3f* eye, Vec3f* at, Vec3f* up) {
    (void)v; (void)at; (void)up;
    ++sViewCalls; sLastViewX = eye->x;
}
Vec3s CameraTerra_DonorUpdate(Camera* c) {
    Vec3f eye = c->eye, at = c->at, up = { 0.0f, 1.0f, 0.0f };
    if (sNestedSub && c == &sMainCam) {
        sNestedSub = 0;
        Camera_Update(&sSubCam);
    }
    CameraTerra_LookAt(&c->play->view, &eye, &at, &up);
    return c->inputDir;
}

int main(void) {
    int i;
    Player player;
    Camera cam;
    VecGeo geo = { 10.0f, 0, 0 };
    Vec3f v;
    for (i = 0; i < CAM_SET_MAX; ++i) sCameraSettings[i].cameraModes = sModes;
    memset(&player, 0, sizeof(player));
    memset(&sPlay, 0, sizeof(sPlay));

    /* 1. CameraTerra_GeoToVec3f */
    sDriftOn = 0; v = CameraTerra_GeoToVec3f(&geo); CHECK(v.y == 123.0f);
    sDriftOn = 1; geo.yaw = 0x4000; geo.pitch = 0;
    v = CameraTerra_GeoToVec3f(&geo);
    CHECK(v.x > 9.999f && fabsf(v.z) < 0.001f);

    /* 2. Camera_LERPClampDist and Camera_ClampDist */
    memset(&cam, 0, sizeof(cam)); cam.dist = 10.0f; cam.rUpdateRateInv = 2.0f;
    sDriftOn = 0;
    CHECK(Camera_LERPClampDist(&cam, 10.1f, 5.0f, 20.0f) == 10.1f);
    cam.dist = 10.0f; cam.rUpdateRateInv = 2.0f;
    sDriftOn = 1;
    CHECK(fabsf(Camera_LERPClampDist(&cam, 10.1f, 5.0f, 20.0f) - (10.0f + 0.1f / 1.5f)) < 0.001f);
    cam.dist = 10.0f; cam.rUpdateRateInv = 2.0f;
    sDriftOn = 0;
    CHECK(Camera_ClampDist(&cam, 10.1f, 5.0f, 20.0f, 0) == 10.1f);
    cam.dist = 10.0f; cam.rUpdateRateInv = 2.0f;
    sDriftOn = 1;
    CHECK(fabsf(Camera_ClampDist(&cam, 10.1f, 5.0f, 20.0f, 0) - (10.0f + 0.1f / 1.5f)) < 0.001f);

    /* 3. Camera_Normal1: swing fix, C-stick hold + wall collision, crit shake */
    memset(&cam, 0, sizeof(cam));
    cam.play = &sPlay; cam.player = &player; cam.status = CAM_STAT_ACTIVE;
    cam.eye.z = cam.eyeNext.z = 150.0f;
    cam.yawUpdateRateInv = cam.pitchUpdateRateInv = 20.0f;
    cam.speedRatio = 0.4f; cam.animState = 1;
    cam.paramData.norm1.rwData.startSwingTimer = 0;
    cam.paramData.norm1.rwData.swing.unk_18 = 1;
    gSaveContext.save.info.playerData.health = 48;
    sSwingOn = 0; sRightOn = 0; sCollided = 0; sSwingCalls = sBgCalls = 0;
    Camera_Normal1(&cam);
    CHECK(sSwingCalls == 0 && sBgCalls == 1 && cam.paramData.norm1.rwData.swing.unk_18 == 0);

    cam.animState = 1;
    cam.paramData.norm1.rwData.startSwingTimer = 0;
    cam.paramData.norm1.rwData.swing.unk_18 = 1;
    sSwingOn = 1; sSwingCalls = sBgCalls = 0;
    Camera_Normal1(&cam);
    CHECK(sSwingCalls == 1 && cam.paramData.norm1.rwData.swing.unk_18 == 0 && cam.yawUpdateRateInv == 6.0f);

    cam.animState = 1;
    cam.paramData.norm1.rwData.startSwingTimer = 2;
    cam.paramData.norm1.rwData.swing.unk_18 = 1;
    sSwingCalls = 0;
    Camera_Normal1(&cam);
    CHECK(sSwingCalls == 1 && cam.paramData.norm1.rwData.swing.unk_18 == 1);

    /* C-stick hold + wall collision snaps eye to hit point (5.0f) */
    sRightOn = 1; sSwingOn = 1; sCollided = 1; sSwingCalls = sBgCalls = 0;
    cam.paramData.norm1.rwData.startSwingTimer = 0;
    gPortCamX = 10; gPortCamY = 0; cam.xzSpeed = 0.0f;
    Camera_Normal1(&cam);
    CHECK(sSwingCalls == 0 && sBgCalls == 1 && cam.eye.x == 5.0f);
    gPortCamX = 0;

    /* Crit-health shake toggle */
    gSaveContext.save.info.playerData.health = 16;
    sPlay.state.frames = 256; sRightOn = 0; sCollided = 0;
    sShakeOn = 0; sRngCalls = 0; Camera_Normal1(&cam); CHECK(sRngCalls == 0);
    sShakeOn = 1; sRngCalls = 0; Camera_Normal1(&cam); CHECK(sRngCalls == 1);

    /* 4. Camera_Unique1: ledge swing fix */
    memset(&cam, 0, sizeof(cam));
    cam.play = &sPlay; cam.player = &player; cam.animState = 1;
    cam.eye.z = cam.eyeNext.z = 150.0f; cam.eyeNext.x = 500.0f;
    cam.pitchUpdateRateInv = 20.0f;
    cam.paramData.uniq1.rwData.yawTarget = 2500;
    sLedgeOn = 0; Camera_Unique1(&cam);
    CHECK(sLastFloorThresh == 0x2710);
    cam.eye.z = cam.eyeNext.z = 150.0f; cam.eyeNext.x = 500.0f;
    cam.paramData.uniq1.rwData.yawTarget = 2500;
    sLedgeOn = 1; Camera_Unique1(&cam);
    CHECK(sLastFloorThresh == 0xA);

    /* 5. Surface bind: CameraTerra_InitMemset + Camera_Update + nested subcam + LookAt */
    memset(&sMainCam, 0, sizeof(sMainCam));
    memset(&sSubCam, 0, sizeof(sSubCam));
    sMainCam.play = sSubCam.play = &sPlay;
    sMainCam.player = sSubCam.player = &player;
    sMainCam.camId = CAM_ID_MAIN; sSubCam.camId = 1;
    sMainCam.status = sSubCam.status = CAM_STAT_ACTIVE;
    sMainCam.eye.z = sSubCam.eye.z = 100.0f;
    sPlay.activeCamId = CAM_ID_MAIN;
    sPlay.transitionMode = TRANS_MODE_OFF;
    sPlay.csCtx.state = CS_STATE_IDLE;
    gSaveContext.gameMode = GAMEMODE_NORMAL;
    sSurfaceOn = 1; sBlocked = 0; sWallCalls = sViewCalls = 0;
    sMainCam.stateFlags = CAM_STATE_PLAYER_DIVING; sPlay.gameplayFrames = 1;
    Camera_Update(&sMainCam);
    CHECK(sViewCalls == 1 && sWallCalls == 0 && sLastViewX == 0.0f);
    sMainCam.stateFlags = 0; sMainCam.eye.x = sMainCam.at.x = 12.0f;
    sSubCam.eye.x = sSubCam.at.x = 999.0f;
    sPlay.gameplayFrames = 2; sNestedSub = 1;
    Camera_Update(&sMainCam);
    CHECK(sViewCalls == 3 && sWallCalls == 2 && sLastViewX == 2.0f);
    CameraTerra_InitMemset(&sMainCam, 0, sizeof(sMainCam));
    sMainCam.play = &sPlay; sMainCam.player = &player;
    sMainCam.camId = CAM_ID_MAIN; sMainCam.status = CAM_STAT_ACTIVE;
    sMainCam.eye.x = sMainCam.at.x = 30.0f; sMainCam.eye.z = 100.0f;
    sPlay.gameplayFrames = 3; sWallCalls = 0;
    Camera_Update(&sMainCam);
    CHECK(sWallCalls == 0 && sLastViewX == 30.0f);

    puts("PASS: real port/ camera modules (drift, normal1, unique1, surface_bind, native_camera)");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-port-camera-") as tmp:
    path = pathlib.Path(tmp)
    (path / "harness.c").write_text(port_cam_harness)
    cam_flags = [
        "-O2", "-std=gnu90", "-fno-builtin", "-fno-strict-aliasing", "-funsigned-char",
        "-fno-pie", "-Wno-multichar", "-Werror=implicit-function-declaration",
        "-DPORT_RGDS_NATIVE", "-DCOMPILER_GCC", "-DNON_MATCHING", "-DAVOID_UB",
        "-DPLATFORM_N64=1", "-DPLATFORM_GC=0", "-DPLATFORM_IQUE=0",
        "-DOOT_VERSION=NTSC_1_0", "-DOOT_REVISION=0", "-DOOT_REGION=REGION_US",
        "-DLIBULTRA_VERSION=LIBULTRA_VERSION_I", "-DLIBULTRA_PATCH=1",
        "-DDEBUG_FEATURES=0", "-DNDEBUG", "-DF3DEX_GBI_2", "-D_LANGUAGE_C",
        "-DMML_VERSION=MML_VERSION_OOT", "-D_MIPS_SZINT=32", "-D_MIPS_SZLONG=64", "-D_MIPS_SZPTR=64",
        f"-I{root}/port/abi", "-include", f"{root}/port/native_platform_abi.h",
        f"-I{root}/port/abi/freestanding", f"-I{donor}/port/include", f"-I{donor}/port/src",
        f"-I{donor}/port/src/gfx", f"-I{donor}/port/src/gfx/PR",
        f"-I{donor}/include", f"-I{donor}/include/libc", f"-I{donor}/include/audio",
        f"-I{donor}/src", f"-I{root}/port", f"-I{donor}",
    ]
    objs = []
    for unit in ("native_camera", "native_camera_drift", "native_camera_normal1",
                 "native_camera_unique1", "native_camera_surface_bind"):
        obj = path / f"{unit}.o"
        subprocess.run(["cc", *cam_flags, "-c", str(root / "port" / f"{unit}.c"), "-o", str(obj)], check=True)
        objs.append(str(obj))
    hobj = path / "harness.o"
    subprocess.run(["cc", *cam_flags, "-c", str(path / "harness.c"), "-o", str(hobj)], check=True)
    exe = path / "port-camera-fixture"
    subprocess.run(["cc", "-no-pie", str(hobj), *objs, "-lm", "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)



# 0105: compile the actual presentation integration with isolated synthetic
# camera and collision state. The shared helper is the same production header.
camera = read("src/code/z_camera.c")
surface = native_camera[native_camera.index("void rgds_camera_reset("):]
# z_camera.c is pristine: the delta no longer binds surface/init/view into the donor.
assert "rgds_camera_reset(camera);" not in code(camera)
assert "rgds_camera_before_update(camera);" not in code(camera)
assert "Camera_RgdsSurfaceView(camera, &viewEye, &viewAt);" not in code(camera)
# Real surface binding lives in port/ and is compiled by the surface fixture below.
assert "void rgds_camera_reset(" in surface
assert "Camera_RgdsSurfaceView" in surface
src = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rgds_surface_blend.h"
typedef int32_t s32;
typedef struct {float x,y,z;} Vec3f;
typedef struct {int unused;} CollisionPoly;
#define CAM_ID_MAIN 0
#define CAM_STAT_ACTIVE 7
#define TRANS_MODE_OFF 0
#define CS_STATE_IDLE 0
#define GAMEMODE_NORMAL 0
#define CAM_SET_TURN_AROUND 9
#define CAM_STATE_PLAYER_DIVING 0x8000
#define CAM_STATE_CAMERA_IN_WATER 0x20
typedef struct {
    int activeCamId,transitionMode,sceneId,colCtx;
    uint32_t gameplayFrames;
    struct {int state;} csCtx;
    struct {struct {int num;} curRoom;} roomCtx;
} Play;
typedef struct {
    int camId,status,setting,stateFlags,uid;
    void* player;
    Play* play;
} Camera;
static struct {int gameMode;} gSaveContext;
static struct RgdsSurfaceBlend sRgdsSurfaceBlend;
static int enabled,blocked,rays;
static int PortRgds_FixSurfaceHopEnabled(void){return enabled;}
static int BgCheck_CameraLineTest1(int* c,Vec3f* a,Vec3f* b,Vec3f* hit,CollisionPoly** poly,
    int wall,int floor,int ceiling,int ignored,s32* bg){
    (void)c;(void)a;(void)b;(void)hit;(void)poly;(void)bg;
    assert(wall&&floor&&ceiling&&ignored==-1);rays++;return blocked;
}
''' + surface + r'''
int main(void){
    Play play={0};int player=0;
    Camera cam={0,CAM_STAT_ACTIVE,0,CAM_STATE_PLAYER_DIVING,0,&player,&play};
    Vec3f a={0,0,0},e={0,0,50};
    enabled=1;Camera_RgdsSurfaceView(&cam,&e,&a);assert(!rays);
    play.gameplayFrames=1;cam.stateFlags=0;a.x=e.x=12;
    Camera_RgdsSurfaceView(&cam,&e,&a);
    assert(e.x==2&&a.x==2&&rays==2&&sRgdsSurfaceBlend.remaining==10);
    a.x=e.x=12;Camera_RgdsSurfaceView(&cam,&e,&a);
    assert(e.x==2&&sRgdsSurfaceBlend.remaining==10);
    play.gameplayFrames=2;a.x=e.x=12;blocked=1;
    Camera_RgdsSurfaceView(&cam,&e,&a);assert(e.x==12&&sRgdsSurfaceBlend.remaining==0);
    play.gameplayFrames=3;cam.stateFlags=CAM_STATE_PLAYER_DIVING;
    Camera_RgdsSurfaceView(&cam,&e,&a);
    Camera sub=cam;sub.camId=1;Camera_RgdsSurfaceView(&sub,&e,&a);
    assert(sRgdsSurfaceBlend.owner==&cam);
    rgds_camera_reset(&sub);
    assert(sRgdsSurfaceBlend.owner==&cam);
    cam.status=0;
    rgds_camera_before_update(&cam);
    assert(!sRgdsSurfaceBlend.valid);
    cam.status=CAM_STAT_ACTIVE;
    Camera_RgdsSurfaceView(&cam,&e,&a);
    rgds_camera_reset(&cam);
    assert(!sRgdsSurfaceBlend.valid);
    Camera_RgdsSurfaceView(&cam,&e,&a);
    enabled=0;Camera_RgdsSurfaceView(&cam,&e,&a);assert(!sRgdsSurfaceBlend.valid);
    puts("PASS: actual camera surface presentation hook, duplicate tick, collision rejection");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-donor-surface-") as tmp:
    path = pathlib.Path(tmp)
    (path / "fixture.c").write_text(src)
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-I", str(root / "port"), str(path / "fixture.c"),
                    "-o", str(path / "fixture")], check=True)
    subprocess.run([str(path / "fixture")], check=True)


# 0106: exercise the real reward selection and acceptance hooks, with runtime
# actor identities and the original persistent flag. No private save/ROM data.
tk = read("src/overlays/actors/ovl_En_Tk/z_en_tk.c")
items = read("src/code/z_en_item00.c")
item_header = read("include/z_en_item00.h")
assert "rgdsDampeReward" not in item_header
assert code(tk).count("Item_DropCollectible(play, &rewardPos, rewardParams[this->currentReward]);") == 1
assert code(tk).count("SET_ITEMGETINF(ITEMGETINF_1C)") == 1
pickup = one_between(items, "    switch (*params) {\n        case ITEM00_HEART_PIECE:",
                     "\n    if ((*params <= ITEM00_RUPEE_RED)")
assert "if (Actor_HasParent(&this->actor, play))" in pickup
assert "Flags_SetCollectible(play, this->collectibleFlag);" in pickup
with tempfile.TemporaryDirectory(prefix="rgds-donor-dampe-") as tmp:
    subprocess.run(["bash", "-ec", r'''
        repo=$1 donor=$2 tmp=$3 cc=gcc qemu=env
        cd "$donor"
        mapfile -t flags < <(make -s --no-print-directory -f "$repo/Makefile.native" CC=gcc ARCH= native-game-flags)
        source "$repo/tools/native-donor-options.sh"
        source "$repo/tools/test-native-dampe.sh"
    ''', "dampe", str(root), str(donor.resolve()), tmp], check=True)

# Independent P0 regression shares this ROM-free patched-donor CI entry point.
# It does not use the Miyoo option fixtures or change the release baseline.
subprocess.run([sys.executable, str(root / "tests/native-overlay-host-fixture.py"),
                str(donor.resolve())], check=True)
