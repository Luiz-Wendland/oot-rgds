#include "native_play_hud.h"
#include "sfx.h"
#include "play_state.h"
#include "player.h"
#include "save.h"
#include "inventory.h"

SaveContext gSaveContext;
u32 gBitFlags[32];
u8 gEquipShifts[EQUIP_TYPE_MAX]={0,4,8,12};
Vec3f gSfxDefaultPos;
f32 gSfxDefaultFreqAndVolScale;
s8 gSfxDefaultReverb;
int gPortMenuInput, gPortInCutscene, gPortTouchSafe, gPortAgonyActive, gPortTargetActive;
short gPortTargetHp, gPortTargetMaxHp;
volatile int gPortTouchAssignC=-1, gPortTouchAssignSlot=-1, gPortTouchEquip=-1;
unsigned gPortPlaySerial;
static PlayState play;
static Player player;
static Actor target;
static int cutscene, sounds, icons, changes, refreshes, ended;
int Play_InCsMode(PlayState *p) { return cutscene; }
void Play_Init(GameState *s) { __builtin_trap(); }
GameStateFunc GameState_GetInit(GameState *s) { return NULL; }
void PortRgds_HudSessionEnd(void) { ended++; }
void Interface_LoadItemIcon1(PlayState *p,u16 button) { icons |= 1 << button; }
void Audio_PlaySfxGeneral(u16 id,Vec3f *pos,u8 token,f32 *freq,f32 *vol,s8 *reverb) { sounds++; }
void Inventory_ChangeEquipment(s16 type,u16 value) {
    if(type!=EQUIP_TYPE_SWORD || value!=1) __builtin_trap();
    changes++;
}
void Player_SetEquipmentData(PlayState *p,Player *who) {
    if(p!=&play || who!=&player) __builtin_trap();
    refreshes++;
}

int main(void) {
    unsigned i;
    for(i=0;i<32;i++) gBitFlags[i]=1u<<i;
    play.state.running=1;
    play.transitionTrigger=TRANS_TRIGGER_OFF;
    play.transitionMode=TRANS_MODE_OFF;
    play.msgCtx.msgMode=MSGMODE_NONE;
    gSaveContext.save.info.playerData.health=16;
    gSaveContext.save.info.inventory.equipment=1;
    gSaveContext.save.info.inventory.questItems=gBitFlags[QUEST_STONE_OF_AGONY];
    gPortTouchEquip=1;
    rgds_play_hud_update(&play);
    if(gPortTouchSafe || !gPortInCutscene || changes) return 1;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head=&player.actor;
    play.pauseCtx.state=PAUSE_STATE_MAIN;
    rgds_play_hud_update(&play);
    if(gPortTouchSafe || gPortMenuInput!=2 || changes) return 2;
    play.pauseCtx.state=PAUSE_STATE_OFF;
    cutscene=1;
    rgds_play_hud_update(&play);
    if(gPortTouchSafe || !gPortInCutscene || gPortAgonyActive || changes) return 3;
    cutscene=0;
    player.stateFlags1=PLAYER_STATE1_DEAD;
    rgds_play_hud_update(&play);
    if(gPortTouchSafe || changes || gPortTouchEquip!=1) return 4;
    player.stateFlags1=0;
    gSaveContext.save.linkAge=0;
    rgds_play_hud_update(&play);
    if(!gPortTouchSafe || !gPortAgonyActive || changes || gPortTouchEquip!=-1) return 5;
    gSaveContext.save.linkAge=1;
    gPortTouchEquip=1;
    rgds_play_hud_update(&play);
    if(changes!=1 || refreshes!=1 || sounds!=1 || icons!=1 ||
       gSaveContext.save.info.equips.buttonItems[0]!=ITEM_SWORD_KOKIRI) return 6;
    gSaveContext.save.info.equips.cButtonSlots[0]=1;
    gSaveContext.save.info.equips.cButtonSlots[1]=2;
    gSaveContext.save.info.equips.buttonItems[1]=ITEM_DEKU_NUT;
    gSaveContext.save.info.inventory.items[2]=ITEM_BOMB;
    gPortTouchAssignC=0;
    gPortTouchAssignSlot=2;
    player.focusActor=&target;
    target.category=ACTORCAT_ENEMY;
    target.colChkInfo.health=10;
    rgds_play_hud_update(&play);
    if(gSaveContext.save.info.equips.buttonItems[1]!=ITEM_BOMB ||
       gSaveContext.save.info.equips.buttonItems[2]!=ITEM_DEKU_NUT ||
       gSaveContext.save.info.equips.cButtonSlots[1]!=1 || icons!=7 || sounds!=2 ||
       gPortTouchAssignC!=-1 || gPortTouchAssignSlot!=-1) return 7;
    target.colChkInfo.health=3;
    rgds_play_hud_update(&play);
    if(!gPortTargetActive || gPortTargetHp!=3 || gPortTargetMaxHp!=10) return 8;
    target.colChkInfo.health=0;
    play.state.running=0;
    rgds_play_hud_update(&play);
    if(gPortTargetActive || gPortTargetMaxHp || ended!=1 || gPortPlaySerial!=9) return 9;
    return 0;
}
