/* Game-side lower panel bridge. Only the game thread mutates inventory. */
#include "native_play_hud.h"
#include "sfx.h"
#include "audio.h"
#include "play_state.h"
#include "player.h"
#include "save.h"
#include "inventory.h"

extern int gPortMenuInput, gPortInCutscene;
extern int gPortTouchSafe, gPortAgonyActive, gPortTargetActive;
extern short gPortTargetHp, gPortTargetMaxHp;
extern volatile int gPortTouchAssignC, gPortTouchAssignSlot, gPortTouchEquip;
extern unsigned gPortPlaySerial;
extern void PortRgds_HudSessionEnd(void);

static void update_target(Player *portPlayer) {
    static Actor* sPortLastTarget = NULL;
    static short sPortLastTargetMaxHp = 0;
    if (portPlayer != NULL && portPlayer->focusActor != NULL &&
        (portPlayer->focusActor->category == ACTORCAT_ENEMY ||
         portPlayer->focusActor->category == ACTORCAT_BOSS) &&
        portPlayer->focusActor->colChkInfo.health > 0) {
        if (portPlayer->focusActor != sPortLastTarget ||
            portPlayer->focusActor->colChkInfo.health > sPortLastTargetMaxHp) {
            sPortLastTarget = portPlayer->focusActor;
            sPortLastTargetMaxHp = portPlayer->focusActor->colChkInfo.health;
        }
        gPortTargetActive = 1;
        gPortTargetHp = portPlayer->focusActor->colChkInfo.health;
        gPortTargetMaxHp = sPortLastTargetMaxHp;
    } else {
        sPortLastTarget = NULL;
        sPortLastTargetMaxHp = 0;
        gPortTargetActive = 0;
        gPortTargetHp = 0;
        gPortTargetMaxHp = 0;
    }
}

static void assign_item(PlayState *this) {
    if (gPortTouchAssignC >= 0 && gPortTouchAssignC < 3 &&
        gPortTouchAssignSlot >= 0 && gPortTouchAssignSlot < 24) {
        s32 c = gPortTouchAssignC;
        s32 slot = gPortTouchAssignSlot;
        u8 item = gSaveContext.save.info.inventory.items[slot];
        s32 ageOk = 1;
        if (slot == 0 || slot == 6 || slot == 12 || slot == 14 || slot == 23) {
            ageOk = (gSaveContext.save.linkAge == 1);
        } else if (slot == 3 || slot == 4 || slot == 9 || slot == 10 || slot == 15 || slot == 16 || slot == 22) {
            ageOk = (gSaveContext.save.linkAge == 0);
        }
        if (item != ITEM_NONE && ageOk) {
            s32 k;
            for (k = 0; k < 3; k++) {
                if (k != c && gSaveContext.save.info.equips.cButtonSlots[k] == slot) {
                    gSaveContext.save.info.equips.buttonItems[k + 1] = gSaveContext.save.info.equips.buttonItems[c + 1];
                    gSaveContext.save.info.equips.cButtonSlots[k] = gSaveContext.save.info.equips.cButtonSlots[c];
                    if (gSaveContext.save.info.equips.buttonItems[k + 1] != ITEM_NONE) {
                        Interface_LoadItemIcon1(this, k + 1);
                    }
                }
            }
            gSaveContext.save.info.equips.buttonItems[c + 1] = item;
            gSaveContext.save.info.equips.cButtonSlots[c] = (u8)slot;
            Interface_LoadItemIcon1(this, c + 1);
            SFX_PLAY_CENTERED(NA_SE_SY_DECIDE);
        }
        gPortTouchAssignC = -1;
        gPortTouchAssignSlot = -1;
    }
}

static void equip(PlayState *this, Player *portPlayer) {
    if (gPortTouchEquip >= 0) {
        s32 eqType = (gPortTouchEquip >> 4) & 3;
        s32 eqVal = gPortTouchEquip & 3;
        s32 owned = 0;
        s32 ageOk = 0;
        gPortTouchEquip = -1;
        if (eqVal >= 1 && eqVal <= 3) {
            if (eqType == EQUIP_TYPE_SWORD && eqVal == EQUIP_VALUE_SWORD_BIGGORON) {
                owned = CHECK_OWNED_EQUIP(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_BIGGORON) ||
                        CHECK_OWNED_EQUIP(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_BROKENGIANTKNIFE);
            } else {
                owned = CHECK_OWNED_EQUIP(eqType, eqVal - 1) != 0;
            }
            if (eqType == EQUIP_TYPE_SWORD) {
                ageOk = (eqVal == 1) ? (gSaveContext.save.linkAge == 1) : (gSaveContext.save.linkAge == 0);
            } else if (eqType == EQUIP_TYPE_SHIELD) {
                ageOk = (eqVal == 1) ? (gSaveContext.save.linkAge == 1) : (eqVal == 3) ? (gSaveContext.save.linkAge == 0) : 1;
            } else {
                ageOk = (eqVal == 1) ? 1 : (gSaveContext.save.linkAge == 0);
            }
        }
        if (owned && ageOk) {
            Inventory_ChangeEquipment(eqType, eqVal);
            if (eqType == EQUIP_TYPE_SWORD) {
                gSaveContext.save.info.infTable[INFTABLE_INDEX_1DX] = 0;
                if (eqVal == 1) {
                    gSaveContext.save.info.equips.buttonItems[0] = ITEM_SWORD_KOKIRI;
                } else if (eqVal == 2) {
                    gSaveContext.save.info.equips.buttonItems[0] = ITEM_SWORD_MASTER;
                } else if (gSaveContext.save.info.playerData.bgsFlag) {
                    gSaveContext.save.info.equips.buttonItems[0] = ITEM_SWORD_BIGGORON;
                    gSaveContext.save.info.playerData.swordHealth = 8;
                } else if (CHECK_OWNED_EQUIP_ALT(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_BROKENGIANTKNIFE)) {
                    gSaveContext.save.info.equips.buttonItems[0] = ITEM_GIANTS_KNIFE;
                } else {
                    gSaveContext.save.info.equips.buttonItems[0] = ITEM_SWORD_BIGGORON;
                }
                Interface_LoadItemIcon1(this, 0);
            }
            Player_SetEquipmentData(this, portPlayer);
            SFX_PLAY_CENTERED(NA_SE_SY_DECIDE);
        }
    }
}

void rgds_play_hud_update(PlayState *this) {
    Player* portPlayer = GET_PLAYER(this);
    if (IS_PAUSED(&this->pauseCtx)) {
        gPortMenuInput = 2;
    }
    gPortInCutscene = gSaveContext.gameMode != GAMEMODE_NORMAL || portPlayer == NULL || Play_InCsMode(this);
    gPortTouchSafe = (gSaveContext.gameMode == GAMEMODE_NORMAL && portPlayer != NULL &&
                      !Play_InCsMode(this) && this->msgCtx.msgMode == MSGMODE_NONE &&
                      !IS_PAUSED(&this->pauseCtx) &&
                      gSaveContext.save.info.playerData.health > 0 &&
                      !(portPlayer->stateFlags1 & PLAYER_STATE1_DEAD) &&
                      this->transitionTrigger == TRANS_TRIGGER_OFF &&
                      this->transitionMode == TRANS_MODE_OFF);
    gPortAgonyActive = (gPortTouchSafe && CHECK_QUEST_ITEM(QUEST_STONE_OF_AGONY) &&
                        portPlayer->closestSecretDistSq < 40000.0f) ? 1 : 0;
    update_target(portPlayer);
    if (gPortTouchSafe) {
        assign_item(this);
        equip(this, portPlayer);
    }
    if (gSaveContext.gameMode == GAMEMODE_NORMAL) {
        gPortPlaySerial++;
    }
    if (gSaveContext.gameMode != GAMEMODE_NORMAL ||
        (!this->state.running && GameState_GetInit(&this->state) != Play_Init)) {
        PortRgds_HudSessionEnd();
    }
}
