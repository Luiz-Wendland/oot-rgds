#include "play_state.h"
#include "sfx.h"
#include "overlays/actors/ovl_En_G_Switch/z_en_g_switch.h"
/* Mirror the one initialized definition after the production binding. */
static s16 sCollectedCount=0;
extern void EnGSwitch_SilverRupeeTracker(EnGSwitch *,PlayState *);
static PlayState game;
static EnGSwitch tracker;
Vec3f gSfxDefaultPos;
static int pitch=-1, killed, flag, cleared, chime;
void Audio_PlaySfxTransposed(Vec3f *p,u16 id,s8 n){(void)p;(void)id;pitch=n;}
void Actor_Kill(Actor *a){(void)a;++killed;}
void Flags_SetSwitch(PlayState *p,s32 f){(void)p;flag=f;}
void Flags_SetTempClear(PlayState *p,s32 f){(void)p;cleared=f;}
void Sfx_PlaySfxCentered(u16 id){if(id==NA_SE_SY_CORRECT_CHIME) ++chime;}
int main(void){
    static const int expected[]={0,2,4,5,7,9,11,13,15,17};
    int i;
    tracker.switchFlag=7;tracker.silverCount=10;
    for(i=0;i<10;++i){
        sCollectedCount=i+1;
        EnGSwitch_SilverRupeeTracker(&tracker,&game);
        if(pitch!=expected[i] || tracker.noteIndex!=i+1) return 1;
    }
    if(killed!=1 || flag!=7 || cleared || chime!=1) return 2;
    game.sceneId=SCENE_GERUDO_TRAINING_GROUND;tracker.actor.room=2;
    pitch=-1;tracker.noteIndex=-1;
    EnGSwitch_SilverRupeeTracker(&tracker,&game);
    if(pitch!=-1 || cleared!=2 || killed!=2 || chime!=1) return 3;
    tracker.noteIndex=0;sCollectedCount=11;
    EnGSwitch_SilverRupeeTracker(&tracker,&game);
    return pitch!=-1;
}
