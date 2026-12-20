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
map_src = read("src/code/z_map_exp.c")
player = read("src/overlays/actors/ovl_player_actor/z_player.c")
pause = read("src/overlays/misc/ovl_kaleido_scope/z_kaleido_scope.c")
ge = read("src/overlays/actors/ovl_En_Ge3/z_en_ge3.c")
map_data = read("src/code/z_map_data.c")
assert "sOwEntranceFlag[20]" in map_data
assert "sOwEntranceIconPosX[24]" in map_data
assert "sOwEntranceIconPosY[24]" in map_data
assert code(map_src).count("if (Map_RgdsEntranceVisible(mapIndex))") == 2
assert "gMapData->owEntranceIconPosY[sEntranceIconMapIndex] << 2" not in code(map_src)
assert "(gMapData->owEntranceIconPosY[sEntranceIconMapIndex] + 8) * 4" in code(map_src)
for src in (water, map_src, player):
    assert '#include "rgds_fix_rules.h"' in code(src)
flags = (root / "port/native_actor_flags.h").read_text()
gameplay = (root / "port/native_gameplay.c").read_text()
assert code(zo).count("GET_EVENTCHKINF(EVENTCHKINF_GAVE_LETTER_TO_KING_ZORA)") == 1
zora_fragment = one_between(flags,"static inline int rgds_zora_event(","#undef GET_EVENTCHKINF")
water_fragment = one_between(water,
    "#ifdef PORT_RGDS_NATIVE\n                extern int PortRgds_FixWaterSpawnsEnabled",
    "                spawnPos.y = floorY;")
map_fragment = one_between(map_src, "static int Map_RgdsEntranceVisible(", "\n#endif")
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


# 0104: actual donor camera/ledge/vine fragments.
camera = read("src/code/z_camera.c")
player = read("src/overlays/actors/ovl_player_actor/z_player.c")
native_camera = (root / "port/native_camera.c").read_text()
trig = one_between(native_camera, "Vec3f Camera_RgdsGeoToVec3f(",
                   "\nvoid rgds_camera_reset(")
assert code(camera).count("Camera_RgdsGeoToVec3f(") == 4
drift_start = "#ifdef PORT_RGDS_NATIVE\n    extern int PortRgds_FixCameraDriftEnabled(void);"
drift_parts = camera.split(drift_start)
assert len(drift_parts) == 3
drift = drift_start + drift_parts[1].split("\n}", 1)[0]
assert drift == drift_start + drift_parts[2].split("\n}", 1)[0]
swing = one_between(camera,
    "#ifdef PORT_RGDS_NATIVE\n        extern int PortRgds_FixCameraSwingEnabled",
    "\n        if (rwData->swing.unk_18 != 0)")
ledge = one_between(camera,
    "#ifdef PORT_RGDS_NATIVE\n    extern int PortRgds_FixLedgeSwingEnabled",
    "\n    *eyeNext = Camera_AddVecGeoToVec3f(at, &sp8C);")
vine = one_between(player,
    "#ifdef PORT_RGDS_NATIVE\n        {\n            extern int PortRgds_FixVineFallEnabled",
    "\n        sShapeYawToTouchedWall = ABS(yawDiff);")
src = r'''
#include <assert.h>
#include <stdio.h>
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
static int drift_on,swing_on,ledge_on,vine_on;
int PortRgds_FixCameraDriftEnabled(void){return drift_on;}
int PortRgds_FixCameraSwingEnabled(void){return swing_on;}
int PortRgds_FixLedgeSwingEnabled(void){return ledge_on;}
int PortRgds_FixVineFallEnabled(void){return vine_on;}
static Vec3f OLib_VecGeoToVec3f(VecGeo* g){return (Vec3f){g->r,123.0f,456.0f};}
''' + trig + r'''
typedef struct {float swingUpdateRate; int unk_18;} Swing;
typedef struct {float dist,rUpdateRateInv,yawUpdateRateInv;} Camera;
typedef struct {int startSwingTimer,swingYawTarget,yawTarget; Swing swing;} RW;
typedef struct {float distMin,unk_0C;} RO;
static Camera* sPortCamHold;
static int helper_calls, collision_calls, collided;
static void func_80046E20(Camera* c,VecGeo* g,float min,float rate,float* x,Swing* s){
    (void)c;(void)g;(void)min;(void)x;helper_calls++;s->swingUpdateRate=rate;
}
static int Camera_BGCheck(Camera* c,Vec3f* a,Vec3f* b){
    (void)c;(void)a;collision_calls++;b->x=5.0f;return collided;
}
static void normal(Camera* camera,RW* rwData,RO* roData,Vec3f* at,Vec3f* eye,Vec3f* eyeNext){
    VecGeo eyeAdjustment={0},atEyeNextGeo={.yaw=77}; float sp98=1.0f; Vec3f sp88;
''' + swing + r'''
}
static float Camera_LERPCeilF(float target,float cur,float step,float min){
    float diff=target-cur;return fabsf(diff)>=min?cur+diff*step:target;
}
static float distance(Camera* camera,float distTarget){
''' + drift + r'''
}
static int Camera_LERPFloorS(int target,int cur,float step,int min){
    int diff=target-cur;return abs(diff)>=min?cur+(int)(diff*step+0.5f):cur;
}
static int ledge_yaw(RW* rwData,int initial){
    VecGeo sp8C={0},eyeNextAtOffset={.yaw=initial};
''' + ledge + r'''
    return sp8C.yaw;
}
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
    Camera cam={10.0f,2.0f,0}; drift_on=0; assert(distance(&cam,10.1f)==10.1f);
    drift_on=1;assert(fabsf(distance(&cam,10.1f)-10.05f)<0.0001f);
    RW rw={0}; RO ro={2.0f,3.0f}; Vec3f at={0},eye={0},next={9,0,0};
    swing_on=0; collided=0; normal(&cam,&rw,&ro,&at,&eye,&next);
    assert(helper_calls==0&&collision_calls==1&&eye.x==9.0f);
    swing_on=1;rw.swing.unk_18=1;normal(&cam,&rw,&ro,&at,&eye,&next);
    assert(helper_calls==1&&rw.swing.unk_18==0&&cam.yawUpdateRateInv==6.0f);
    rw.startSwingTimer=2;rw.swing.unk_18=1;normal(&cam,&rw,&ro,&at,&eye,&next);
    assert(helper_calls==2&&rw.swing.unk_18==1);
    sPortCamHold=&cam;rw.startSwingTimer=0;collided=1;
    normal(&cam,&rw,&ro,&at,&eye,&next);
    assert(helper_calls==2&&eye.x==5.0f);
    rw.yawTarget=1000;ledge_on=0;assert(ledge_yaw(&rw,0)==0);
    ledge_on=1;assert(ledge_yaw(&rw,0)==500);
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
    puts("PASS: four actual donor camera/vine fix fragments");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-donor-camera-") as tmp:
    path = pathlib.Path(tmp)
    (path / "fixture.c").write_text("#include <stdlib.h>\n" + src)
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    str(path / "fixture.c"), "-lm", "-o", str(path / "fixture")], check=True)
    subprocess.run([str(path / "fixture")], check=True)


# 0105: compile the actual presentation integration with isolated synthetic
# camera and collision state. The shared helper is the same production header.
camera = read("src/code/z_camera.c")
surface = native_camera[native_camera.index("void rgds_camera_reset("):]
assert code(camera).count("rgds_camera_reset(camera);") == 1
assert code(camera).count("rgds_camera_before_update(camera);") == 1
assert code(camera).count("Camera_RgdsSurfaceView(camera, &viewEye, &viewAt);") == 1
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
assert "u8 rgdsDampeReward;" in item_header
assert code(tk).count("EnTk_RgdsDropReward(this, play, &rewardPos, rewardParams);") == 1
drop = one_between(tk, "static int EnTk_RgdsRewardPending(",
                   "\n#endif\n\nvoid EnTk_Dig(")
pickup = one_between(items,
    "    switch (*params) {\n        case ITEM00_HEART_PIECE:",
    "\n    if ((*params <= ITEM00_RUPEE_RED)")
src = r'''
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#define PORT_RGDS_NATIVE 1
typedef int s32;
typedef struct {float x,y,z;} Vec3f;
typedef struct Actor {
    int id,params,live,has_parent;
    void* update;
    struct Actor* next;
} Actor;
typedef struct {Actor actor;int collectibleFlag;unsigned char rgdsDampeReward;} EnItem00;
typedef struct {int currentReward,validDigHere;} EnTk;
#define ACTORCAT_MISC 0
#define ACTOR_EN_ITEM00 2
#define ITEM00_HEART_PIECE 6
#define ITEM00_HEART_CONTAINER 7
#define ITEM00_SMALL_KEY 17
#define ITEM00_SHIELD_DEKU 21
#define ITEM00_SHIELD_HYLIAN 22
#define ITEM00_TUNIC_ZORA 23
#define ITEM00_TUNIC_GORON 24
#define SCENE_GRAVEYARD 83
#define ITEMGETINF_1C 1
typedef struct {int sceneId;struct {struct {Actor* head;} actorLists[1];} actorCtx;} PlayState;
static int flag,enabled,fail,spawned_count,heart_count,collectible_sets;
#define GET_ITEMGETINF(k) (flag)
#define SET_ITEMGETINF(k) (flag=1)
int PortRgds_FixGravediggingTourEnabled(void){return enabled;}
static EnItem00 pool[32];
static EnItem00* Item_DropCollectible(PlayState* play,Vec3f* pos,s32 params){
    (void)pos;
    if(fail)return NULL;
    assert(spawned_count<32);
    EnItem00* x=&pool[spawned_count++];
    *x=(EnItem00){.actor={.id=ACTOR_EN_ITEM00,.params=params,.live=1,.update=x,.next=play->actorCtx.actorLists[0].head}};
    play->actorCtx.actorLists[0].head=&x->actor;
    if(params==ITEM00_HEART_PIECE)heart_count++;
    return x;
}
static int Actor_HasParent(Actor* actor,PlayState* play){(void)play;return actor->has_parent;}
static void Flags_SetCollectible(PlayState* play,int k){(void)play;(void)k;collectible_sets++;}
static void Actor_Kill(Actor* actor){actor->live=0;actor->update=NULL;}
''' + drop + r'''
static void collect(EnItem00* this,PlayState* play){
    int* params=&this->actor.params;
''' + pickup + r'''
}
static s32 rewards[]={0,1,2,20,ITEM00_HEART_PIECE};
static EnTk dig(PlayState* play,int choice){
    EnTk tk={choice,1};Vec3f pos={0};
    EnTk_RgdsDropReward(&tk,play,&pos,rewards);return tk;
}
int main(void){
    PlayState play={.sceneId=SCENE_GRAVEYARD};
    enabled=1;fail=1;
    assert(dig(&play,3).currentReward==-1&&!flag&&heart_count==0);
    fail=0;assert(dig(&play,3).currentReward==4&&!flag&&heart_count==1);
    EnItem00* first=&pool[0];assert(first->rgdsDampeReward);
    assert(dig(&play,3).currentReward==3&&heart_count==1);
    enabled=0;assert(dig(&play,3).currentReward==3&&!flag&&heart_count==1);
    collect(first,&play);assert(!flag&&first->actor.live);
    first->actor.has_parent=1;collect(first,&play);
    assert(flag&&!first->actor.live&&collectible_sets==1);
    enabled=1;assert(dig(&play,3).currentReward==3&&heart_count==1);
    /* New unclaimed slot: abandon the live drop and return; no persistent flag. */
    flag=0;play.actorCtx.actorLists[0].head=NULL;
    assert(dig(&play,3).currentReward==4&&!flag&&heart_count==2);
    EnItem00* abandoned=&pool[spawned_count-1];Actor_Kill(&abandoned->actor);
    assert(dig(&play,3).currentReward==4&&!flag&&heart_count==3);
    EnItem00* again=&pool[spawned_count-1];again->actor.has_parent=1;collect(again,&play);assert(flag);
    /* Ambiguous legacy saves remain protected even if the fix is enabled. */
    play.actorCtx.actorLists[0].head=NULL;
    assert(dig(&play,3).currentReward==3&&heart_count==3);
    /* Original Vanilla spawn flag; later enabling cannot duplicate it. */
    flag=0;enabled=0;
    assert(dig(&play,3).currentReward==4&&flag&&heart_count==4);
    assert(!pool[spawned_count-1].rgdsDampeReward);
    enabled=1;assert(dig(&play,3).currentReward==3&&heart_count==4);
    /* Other heart pieces never write the Dampe flag. */
    flag=0;EnItem00 unrelated={.actor={.params=ITEM00_HEART_PIECE,.has_parent=1}};
    collect(&unrelated,&play);assert(!flag);
    puts("PASS: actual Dampe drop and collection, failed spawn, abandon, duplicate, toggle, legacy flag");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-donor-dampe-") as tmp:
    path = pathlib.Path(tmp)
    (path / "fixture.c").write_text(src)
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    str(path / "fixture.c"), "-o", str(path / "fixture")], check=True)
    subprocess.run([str(path / "fixture")], check=True)

# Independent P0 regression shares this ROM-free patched-donor CI entry point.
# It does not use the Miyoo option fixtures or change the release baseline.
subprocess.run([sys.executable, str(root / "tests/native-overlay-host-fixture.py"),
                str(donor.resolve())], check=True)
