#include "play_state.h"
#include "player.h"
#include "save.h"
#include "sram.h"
#include "native_sram.h"
#include "native_save_session.h"

SaveContext gSaveContext;
u32 gBitFlags[32];
u8 gItemSlots[56];
u16 gSramSlotOffsets[6]={0,100,200,300,400,500};
s32 gTransitionTileState;
static PlayState play;
static Player player;
static int scheduled, writes, completed, outcome, last;
static unsigned generation;
u32 GameState_IsRunning(GameState *s) { return s->running; }
int Play_InCsMode(PlayState *p) { return 0; }
void Play_SaveSceneFlags(PlayState *p) {
    gSaveContext.save.info.sceneFlags[p->sceneId].chest=42;
}
void Sram_WriteSave(SramContext *s) {
    if(s!=&play.sramCtx) __builtin_trap();
    gSaveContext.save.info.checksum.value=99;
    writes++;
}
int PortRgds_AutosaveSchedule(unsigned gen,int slot,int mode,int present,int hp,
                              int entrance,int scene,int blocked,int exiting) {
    if(slot!=1 || !gen || !present || scene!=1) __builtin_trap();
    generation=gen;
    scheduled++;
    return !blocked;
}
int PortSram_AutosaveBegin(unsigned a,unsigned b,unsigned n) {
    if(a!=100 || b!=400 || n!=sizeof(SaveContext)) __builtin_trap();
    return 1;
}
int PortSram_AutosaveFinish(int ok) {
    if(!ok) __builtin_trap();
    return outcome;
}
void PortRgds_AutosaveComplete(int result) { completed++; last=result; }

int main(void) {
    unsigned old;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head=&player.actor;
    play.state.running=1;
    play.gameplayFrames=60;
    play.sceneId=1;
    play.transitionTrigger=TRANS_TRIGGER_OFF;
    play.transitionMode=TRANS_MODE_OFF;
    play.roomCtx.prevRoom.num=-1;
    gSaveContext.fileNum=1;
    gSaveContext.save.info.equips.buttonItems[0]=ITEM_SWORD_KOKIRI;
    gSaveContext.save.info.playerData.health=16;
    rgds_save_session_open(1);
    PortRgds_AutosaveAtSafePoint(&play,0);
    if(scheduled) return 1;
    __builtin_memcpy(gSaveContext.save.info.playerData.newf,"ZELDAZ",6);
    play.pauseCtx.state=PAUSE_STATE_MAIN;
    PortRgds_AutosaveAtSafePoint(&play,0);
    if(scheduled!=1 || writes) return 2;
    play.pauseCtx.state=PAUSE_STATE_OFF;
    PortRgds_AutosaveAtSafePoint(&play,0);
    if(writes!=1 || completed!=1 || last || gSaveContext.save.info.checksum.value ||
       gSaveContext.save.info.playerData.savedSceneId || gSaveContext.save.info.sceneFlags[1].chest) return 3;
    old=generation;
    PortRgds_AutosaveSessionClosed();
    PortRgds_AutosaveAtSafePoint(&play,1);
    rgds_save_session_open(0);
    PortRgds_AutosaveAtSafePoint(&play,1);
    if(scheduled!=2 || writes!=1) return 4;
    rgds_save_session_open(1);
    outcome=2;
    PortRgds_AutosaveAtSafePoint(&play,1);
    if(generation==old || writes!=2 || last!=2 || gSaveContext.save.info.checksum.value!=99 ||
       gSaveContext.save.info.playerData.savedSceneId!=1 || gSaveContext.save.info.sceneFlags[1].chest!=42) return 5;
    return 0;
}
