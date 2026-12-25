#!/usr/bin/env python3
"""Exercise real patched action fragments and the real settings implementation.
No ROM, asset extraction, or game execution. The census compiles full TUs.
"""
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
donor = pathlib.Path(sys.argv[1])
player = (donor / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
param = (donor / "src/code/z_parameter.c").read_text()
msg = (donor / "src/code/z_message.c").read_text()
pause = (donor / "src/overlays/misc/ovl_kaleido_scope/z_kaleido_scope.c").read_text()


def between(source, begin, end):
    assert source.count(begin) == 1, begin
    start = source.index(begin)
    return source[start:source.index(end, start)]


assert player.count("extern int PortRgds_FastClimbEnabled(void);") == 1
assert player.count("extern int PortRgds_FastCrawlEnabled(void);") == 1
assert player.index("void Player_Action_8084BF1C(Player* this, PlayState* play) {") < player.index("extern int PortRgds_FastClimbEnabled(void);")
assert player.index("void Player_Action_8084C760(Player* this, PlayState* play) {") < player.index("extern int PortRgds_FastCrawlEnabled(void);")
assert msg.count("msgCtx->textDrawPos = PortRgds_TextAdvance(") == 1
assert msg.count("rgds_dialogue_choice(msgCtx);") == 2
assert "R_PAUSE_UI_ANIMS_DURATION = sRgdsPauseDuration;" in pause
climb = between(player, "    this->skelAnime.playSpeed = phi_f2 * phi_f0;", "\n\n    if (this->av2.actionVar2 >= 0)")
crawl = between(player, "                this->speedXZ = sControlInput->rel.stick_y * 0.03f;", "\n            }")
putaway = between(player, "#ifdef PORT_RGDS_NATIVE\n        {\n            extern int PortRgds_InstantPutawayEnabled", "\n\n        Interface_SetDoAction")
bottle = between(player, "void Player_Action_8084EFC0(Player* this, PlayState* play) {", "\n\n    if (LinkAnimation_Update")
rupee = between(param, "    if (gSaveContext.rupeeAccumulator != 0) {", "\n\n    switch (interfaceCtx->unk_1EC)")
src = r'''
#include "rgds_settings.h"
#include "rgds_fix_rules.h"
#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#define PORT_RGDS_NATIVE 1
#define DO_ACTION_PUTAWAY 1
#define DO_ACTION_NONE 0
typedef int16_t s16;
typedef struct { struct {float playSpeed,curFrame;} skelAnime; float speedXZ; uint8_t putAwayCooldownTimer; } Player;
typedef struct {int unused;} PlayState;
static struct {struct {int stick_y;} rel;} input, *sControlInput=&input;
static struct {s16 rupeeAccumulator; struct {struct {struct {s16 rupees;} playerData;} info;} save;} gSaveContext;
#define CUR_CAPACITY(...) 99
#define SFX_PLAY_CENTERED(...) ((void)0)
#define PRINTF(...) ((void)0)
static void Player_DecelerateToZero(Player *p){p->speedXZ=0;}
static void climb(Player *this,float phi_f2,float phi_f0){
''' + climb + r'''
}
static void crawl(Player *this,int stick){
    input.rel.stick_y=stick;
''' + crawl + r'''
}
static int putaway(Player *this,int doAction){
''' + putaway + r'''
    return doAction;
}
''' + bottle + r'''
    (void)play;
}
static void rupees(void){
''' + rupee + r'''
}
int main(void){
    struct RgdsCapabilities caps;
    for(unsigned i=0;i<sizeof caps.enabled;i++)caps.enabled[i]=1;
    rgds_settings_set_capabilities(&caps);
    Player p={0};p.putAwayCooldownTimer=20;
    climb(&p,-1,2);assert(p.skelAnime.playSpeed==-2);
    crawl(&p,40);assert(fabsf(p.speedXZ-1.2f)<0.001f);
    assert(putaway(&p,1)==0&&p.putAwayCooldownTimer==19);
    p.skelAnime.playSpeed=0.8f;Player_Action_8084EFC0(&p,0);assert(p.skelAnime.playSpeed==0.8f);
    assert(rgds_settings_set(RGDS_FAST_CLIMB,1));
    assert(rgds_settings_set(RGDS_FAST_CRAWL,1));
    assert(rgds_settings_set(RGDS_INSTANT_PUTAWAY,1));
    assert(rgds_settings_set(RGDS_FAST_BOTTLE,1));
    climb(&p,-1,2);assert(p.skelAnime.playSpeed==-3);
    crawl(&p,-40);assert(fabsf(p.speedXZ+1.8f)<0.001f);
    assert(putaway(&p,1)==1&&p.putAwayCooldownTimer==0);
    p.skelAnime.curFrame=30;Player_Action_8084EFC0(&p,0);assert(p.skelAnime.playSpeed==3);
    p.skelAnime.curFrame=61;Player_Action_8084EFC0(&p,0);assert(p.skelAnime.playSpeed==1);
    gSaveContext.save.info.playerData.rupees=10;gSaveContext.rupeeAccumulator=-7;rupees();
    assert(gSaveContext.save.info.playerData.rupees==9&&gSaveContext.rupeeAccumulator==-6);
    assert(rgds_settings_set(RGDS_FAST_RUPEE,1));
    rupees();assert(gSaveContext.save.info.playerData.rupees==4&&gSaveContext.rupeeAccumulator==-1);
    rupees();assert(gSaveContext.save.info.playerData.rupees==3&&gSaveContext.rupeeAccumulator==0);
    gSaveContext.save.info.playerData.rupees=98;gSaveContext.rupeeAccumulator=20;
    rupees();assert(gSaveContext.save.info.playerData.rupees==99&&gSaveContext.rupeeAccumulator==19);
    rupees();assert(gSaveContext.rupeeAccumulator==0);
    gSaveContext.save.info.playerData.rupees=2;gSaveContext.rupeeAccumulator=-8;
    rupees();assert(gSaveContext.save.info.playerData.rupees==0);
    rupees();assert(gSaveContext.rupeeAccumulator==0);
    puts("PASS: real donor enhancement action fragments, ON/OFF and wallet bounds");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-enhancements-") as tmp:
    c = pathlib.Path(tmp) / "fixture.c"
    exe = pathlib.Path(tmp) / "fixture"
    c.write_text(src)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
                    "-I", str(root / "port"), str(c), str(root / "port/rgds_settings.c"), str(root / "port/rgds_settings_store.c"),
                    "-lm", "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)


# Real save confirmation and Farore arrival are state transitions, not just
# getters. Extract exact patched branches and vary disk status / live toggle.
save = between(pause,
    "#ifndef PORT_RGDS_NATIVE\n                            SFX_PLAY_CENTERED(NA_SE_SY_PIECE_OF_HEART);",
    "\n                        }\n                    } else if (CHECK_BTN_ALL(input->press.button, BTN_START)")
farore = between(player,
    "void Player_Action_FaroresWindArrive(Player* this, PlayState* play) {",
    "\nstatic LinkAnimationHeader* D_80854A58")
src = r'''
#include <assert.h>
#include <stdio.h>
#include "rgds_settings.h"
#include "rgds_fix_rules.h"
#define PORT_RGDS_NATIVE 1
typedef int s32;
#define PAUSE_SAVE_PROMPT_STATE_SAVED 2
#define NA_SE_SY_PIECE_OF_HEART 1
#define NA_SE_SY_ERROR 2
#define NA_SE_PL_MAGIC_WIND_WARP 3
#define RESPAWN_MODE_TOP 0
typedef struct {int unused;} SramContext;
typedef struct {int sceneId;SramContext sramCtx;} PlayState;
typedef struct {int savePromptState;} PauseContext;
static struct {struct {struct {struct {int savedSceneId;} playerData;} info;} save;
    struct {int data,pos;} respawn[1];} gSaveContext;
static int success,error,flush_ok,writes,flags,flushes,sounds,finish;
static void sfx(int id){if(id==1){assert(flushes==writes&&flush_ok);success++;}else if(id==2)error++;}
#define SFX_PLAY_CENTERED(x) sfx(x)
static void Play_SaveSceneFlags(PlayState *p){(void)p;flags++;}
static void Sram_WriteSave(SramContext *p){(void)p;assert(flags==writes+1);writes++;}
int PortSram_FlushVerified(void){assert(writes==flushes+1);flushes++;return flush_ok;}
static int manual_save(PlayState *play,PauseContext *pauseCtx,int *delay){
    int sDelayTimer=*delay;
    do {
''' + save + r'''
    }while(0);
    *delay=sDelayTimer;
    return pauseCtx->savePromptState;
}
typedef struct {struct {short appearTimer;} av2;struct {void(*draw)(void);
    struct {struct {float y;} pos;} world;} actor;} Player;
static void Player_Draw(void){}
static void func_80837B9C(Player *p,PlayState *play){(void)p;(void)play;finish++;}
static void Sfx_PlaySfxAtPos(int *pos,int id){(void)pos;assert(id==3);sounds++;}
''' + farore + r'''
static void arrival_case(int toggle_frame,int initially_on,int toggle_on,int expected_ticks){
    Player p={0};PlayState play={0};
    finish=sounds=0;gSaveContext.respawn[0].data=9;
    assert(rgds_settings_set(RGDS_FAST_FARORE,initially_on));
    int ticks=0;
    while(!finish && ticks<30){
        if(ticks==toggle_frame)assert(rgds_settings_set(RGDS_FAST_FARORE,toggle_on));
        Player_Action_FaroresWindArrive(&p,&play);ticks++;
    }
    assert(finish==1&&sounds==1&&gSaveContext.respawn[0].data==10);
    assert(ticks==expected_ticks&&p.actor.world.pos.y==60.0f&&p.actor.draw==Player_Draw);
}
int main(void){
    struct RgdsCapabilities caps;
    for(unsigned i=0;i<sizeof caps.enabled;i++)caps.enabled[i]=1;
    rgds_settings_set_capabilities(&caps);
    PlayState p={.sceneId=42};PauseContext pause={.savePromptState=1};int delay=7;
    flush_ok=0;
    assert(manual_save(&p,&pause,&delay)==1&&delay==7&&success==0&&error==1);
    assert(writes==1&&flushes==1&&gSaveContext.save.info.playerData.savedSceneId==42);
    flush_ok=1;assert(manual_save(&p,&pause,&delay)==2&&delay==90&&success==1);
    pause.savePromptState=1;assert(rgds_settings_set(RGDS_FAST_SAVE,1));
    assert(manual_save(&p,&pause,&delay)==2&&delay==3&&success==2);
    arrival_case(-1,0,0,22);
    arrival_case(-1,1,1,4);
    arrival_case(3,1,0,4); /* disable after the canonical event */
    arrival_case(8,0,1,22); /* late enable cannot skip the event */
    arrival_case(1,0,1,4);
    puts("PASS: actual manual save confirmation, disk failure/retry, Farore arrival live-toggle integrity");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-save-transition-") as tmp:
    c=pathlib.Path(tmp)/"fixture.c"
    exe=pathlib.Path(tmp)/"fixture"
    c.write_text(src)
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-O2",
                    "-I",str(root/"port"),str(c),str(root/"port/rgds_settings.c"),str(root/"port/rgds_settings_store.c"),
                    "-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
