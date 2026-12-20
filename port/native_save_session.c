/* Game-side autosave session. The storage module owns the SRAM image. */
#include "array_count.h"
#include "play_state.h"
#include "player.h"
#include "save.h"
#include "sram.h"
#include "native_sram.h"
#include "native_save_session.h"

static unsigned sAutoSession;
static int sAutoSlot = -1;

void rgds_save_session_open(int slot) {
    sAutoSlot = slot;
    if (++sAutoSession == 0) ++sAutoSession;
}

/*
 * Called only after the port's current-state safe gate has passed. Reuse the
 * donor's serializer and active file number; never copy/serialize a cached
 * SaveContext or choose a neighboring slot.
 */
int PortRgds_AutosaveSerialize(PlayState* play, u8 expectedFileNum) {
    if (play == NULL || expectedFileNum >= 3 || gSaveContext.fileNum != expectedFileNum ||
        play->sceneId < 0 || play->sceneId >= ARRAY_COUNT(gSaveContext.save.info.sceneFlags)) {
        return 0;
    }

    Play_SaveSceneFlags(play);
    gSaveContext.save.info.playerData.savedSceneId = play->sceneId;
    Sram_WriteSave(&play->sramCtx);
    return 1;
}
extern int PortRgds_AutosaveSchedule(unsigned,int,int,int,int,int,int,int,int);
extern void PortRgds_AutosaveComplete(int);

/* Only use the live PlayState on its owning game thread. Check the save
 * marker again, and never carry a permission from a previous frame. */
void PortRgds_AutosaveSessionClosed(void) { sAutoSlot = -1; }
void PortRgds_AutosaveAtSafePoint(PlayState* play, int exiting) {
    Player* player;
    int slot, scene, blocked, granted, result;
    u8 b;
    char* marker;
    SavedSceneFlags flags;
    s16 savedScene;
    u16 checksum;
    if (!play) return;
    player = GET_PLAYER(play);
    slot = gSaveContext.fileNum;
    scene = play->sceneId;
    marker = gSaveContext.save.info.playerData.newf;
    if (slot < 0 || slot >= 3 || slot != sAutoSlot ||
        marker[0] != 'Z' || marker[1] != 'E' || marker[2] != 'L' ||
        marker[3] != 'D' || marker[4] != 'A' || marker[5] != 'Z') return;
    if (scene < 0 || scene >= ARRAY_COUNT(gSaveContext.save.info.sceneFlags)) return;
    b = gSaveContext.save.info.equips.buttonItems[0];
    blocked = !player || !GameState_IsRunning(&play->state) || play->gameplayFrames < 60 ||
        play->csCtx.state != CS_STATE_IDLE || (player && Play_InCsMode(play)) ||
        IS_CUTSCENE_LAYER || gSaveContext.cutsceneTrigger ||
        IS_PAUSED(&play->pauseCtx) || play->msgCtx.msgMode != MSGMODE_NONE ||
        play->gameOverCtx.state != GAMEOVER_INACTIVE ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->transitionMode != TRANS_MODE_OFF ||
        gTransitionTileState != TRANS_TILE_OFF || play->roomCtx.status != 0 ||
        play->roomCtx.curRoom.num < 0 || play->roomCtx.prevRoom.num >= 0 ||
        gSaveContext.respawnFlag || gSaveContext.minigameState ||
        gSaveContext.timerState != TIMER_STATE_OFF || gSaveContext.subTimerState != SUBTIMER_STATE_OFF ||
        (player && (player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_TALKING | PLAYER_STATE1_CARRYING_ACTOR))) ||
        gSaveContext.buttonStatus[0] != BTN_ENABLED ||
        (b != ITEM_SWORD_KOKIRI && b != ITEM_SWORD_MASTER &&
         b != ITEM_SWORD_BIGGORON && b != ITEM_GIANTS_KNIFE) ||
        scene == SCENE_CHAMBER_OF_THE_SAGES || scene == SCENE_CUTSCENE_MAP ||
        (INV_CONTENT(ITEM_OCARINA_OF_TIME) == ITEM_OCARINA_OF_TIME && !CHECK_QUEST_ITEM(QUEST_SONG_TIME));
    granted = PortRgds_AutosaveSchedule(sAutoSession,slot,gSaveContext.gameMode,player!=NULL,
        gSaveContext.save.info.playerData.health,gSaveContext.save.entranceIndex,scene,blocked,exiting);
    if (!granted) return;
    if (!PortSram_AutosaveBegin(gSramSlotOffsets[slot],gSramSlotOffsets[slot+3],sizeof(SaveContext))) {
        PortRgds_AutosaveComplete(0);
        return;
    }
    flags = gSaveContext.save.info.sceneFlags[scene];
    savedScene = gSaveContext.save.info.playerData.savedSceneId;
    checksum = gSaveContext.save.info.checksum.value;
    result = PortSram_AutosaveFinish(PortRgds_AutosaveSerialize(play, (u8)slot));
    if (!result) {
        gSaveContext.save.info.sceneFlags[scene] = flags;
        gSaveContext.save.info.playerData.savedSceneId = savedScene;
        gSaveContext.save.info.checksum.value = checksum;
    }
    PortRgds_AutosaveComplete(result);
}
