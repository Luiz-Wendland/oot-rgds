/* Game-thread producer of the lower panel's snapshot and icon cache. */
#include "save.h"
#include "inventory.h"
#include "interface.h"
#include "dma.h"
#include "segment_symbols.h"
#include "port_minimap.h"
#include <string.h>

PortMinimap gPortMinimap;
int gPortMinimapOnBottom = 1;
const unsigned char *gPortHudIconSeg;
unsigned int gPortHudSerial;
int gPortHudKeys = -1, gPortHudNavi, gPortHudTop = 2;
volatile int gPortTouchOcarina, gPortTouchBoots, gPortTouchPage = -1;
volatile int gPortTouchAssignC = -1, gPortTouchAssignSlot = -1, gPortTouchEquip = -1;
int gPortTouchSafe, gPortAgonyActive, gPortTargetActive;
short gPortTargetHp, gPortTargetMaxHp;

static short ammo(int id) {
    switch (id) {
        case ITEM_BOW_FIRE: case ITEM_BOW_ICE: case ITEM_BOW_LIGHT:
            return AMMO(ITEM_BOW);
        case ITEM_DEKU_STICK: case ITEM_DEKU_NUT: case ITEM_BOW:
        case ITEM_BOMB: case ITEM_SLINGSHOT: case ITEM_BOMBCHU: case ITEM_MAGIC_BEAN:
            return AMMO(id);
        default: return -1;
    }
}

void Port_GetHudInfo(PortHudInfo *out) {
    SaveContext *ctx = &gSaveContext;
    SaveInfo *info = &ctx->save.info;
    int i;
    memset(out, 0, sizeof(*out));
    out->keys = out->rupees = -1;
    out->ocarina = ITEM_NONE;
    for (i = 0; i < 3; i++) {
        out->cItem[i] = ITEM_NONE;
        out->cDisabled[i] = 1;
        out->cAmmo[i] = -1;
    }
    if (ctx->gameMode != GAMEMODE_NORMAL || !info->playerData.healthCapacity) return;
    out->valid = 1;
    out->linkAge = ctx->save.linkAge;
    out->rupees = info->playerData.rupees;
    out->keys = gPortHudKeys;
    out->health = info->playerData.health;
    out->healthCapacity = info->playerData.healthCapacity;
    out->magic = info->playerData.magic;
    out->magicCapacity = info->playerData.magicLevel ? ctx->magicCapacity : 0;
    out->boots = CUR_EQUIP_VALUE(EQUIP_TYPE_BOOTS);
    out->ocarina = INV_CONTENT(ITEM_OCARINA_FAIRY);
    out->walletCapacity = CUR_CAPACITY(UPG_WALLET);
    out->bItem = info->equips.buttonItems[0];
    out->bDisabled = ctx->buttonStatus[0] == BTN_DISABLED;
    for (i = 0; i < 3; i++) {
        out->cSlots[i] = info->equips.cButtonSlots[i];
        out->cItem[i] = info->equips.buttonItems[i+1];
        out->cDisabled[i] = ctx->buttonStatus[i+1] == BTN_DISABLED;
        out->cAmmo[i] = ammo(out->cItem[i]);
    }
    for (i = 0; i < PORT_INV_SLOTS; i++) {
        out->invItems[i] = info->inventory.items[i];
        out->invAmmo[i] = ammo(out->invItems[i]);
    }
    for (i = 0; i < PORT_EQUIP_TYPES; i++) out->equipVal[i] = CUR_EQUIP_VALUE(i);
    out->equipOwned = info->inventory.equipment;
    out->bgsFlag = info->playerData.bgsFlag;
    out->questItems = info->inventory.questItems;
    out->gsTokens = info->inventory.gsTokens;
    if ((unsigned)ctx->mapIndex < 20) out->dungeonItems = info->inventory.dungeonItems[ctx->mapIndex];
    out->agonyActive = gPortAgonyActive;
    out->targetActive = gPortTargetActive;
    out->targetHp = gPortTargetHp;
    out->targetMaxHp = gPortTargetMaxHp;
    out->touchSafe = gPortTouchSafe;
}

const unsigned char *Port_GetItemIcon(int id) {
    enum { COUNT = 48 };
    static u64 icons[COUNT][ITEM_ICON_SIZE / sizeof(u64)];
    static int tags[COUNT], next;
    int i;
    if ((unsigned)id > ITEM_BOOTS_HOVER && id != ITEM_GIANTS_KNIFE) return NULL;
    /* Zero denotes an empty slot; item zero is a valid inventory entry. */
    for (i = 0; i < COUNT; i++)
        if (tags[i] == id + 1) return (const u8 *)icons[i];
    i = next;
    tags[i] = 0;
    if (DmaMgr_RequestSync(icons[i], GET_ITEM_ICON_VROM(id), ITEM_ICON_SIZE)) return NULL;
    tags[i] = id + 1;
    next = (i + 1) % COUNT;
    return (const u8 *)icons[i];
}
