/* Exercise the actual game-side services with synthetic state and no saves. */
#include "ultra64.h"
#include "padmgr.h"
#include "audiomgr.h"
#include "audio.h"
#include "regs.h"
#include "inventory.h"
#include "save.h"
#include "port_minimap.h"
#include "interface.h"
#include "segment_symbols.h"
#include <stdint.h>

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)
extern void Port3ds_PumpInput(void);
extern void Port3ds_PumpAudio(void);
extern const u8 *Port_GetItemIcon(int);
extern int gPortTouchSafe, gPortTargetActive;
extern short gPortTargetHp, gPortTargetMaxHp;
static uint64_t now;
static RegEditor editor;
RegEditor *gRegEditor = &editor;
AudioContext gAudioCtx;
AudioMgr sAudioMgr;
PadMgr gPadMgr;
u8 D_80133418;
static int pads, audio, requests, reject;
static u16 input_buttons, pad_samples[3];
static uintptr_t lastRom;
SaveContext gSaveContext;
u16 gEquipMasks[EQUIP_TYPE_MAX], gUpgradeCapacities[UPG_MAX][4];
u8 gEquipShifts[EQUIP_TYPE_MAX], gUpgradeShifts[UPG_MAX], gItemSlots[56];
u32 gUpgradeMasks[UPG_MAX];

uint64_t PortRgds_MonotonicNs(void) { return now; }
void PortRgds_SettingsTrace(const char *event,unsigned a,unsigned b,unsigned c,unsigned d) {
    (void)event;(void)a;(void)b;(void)c;(void)d;
}
void PortRgds_InputTrace(const char *event,unsigned a,unsigned b) {
    (void)event;(void)a;(void)b;
}
u16 PortInput_GetPad(s8 *x, s8 *y) { *x = -42; *y = 63; return input_buttons; }
void PadMgr_UpdateInputs(PadMgr *mgr) {
    if (mgr == &gPadMgr && pads < (int)(sizeof pad_samples / sizeof pad_samples[0]))
        pad_samples[pads] = mgr->pads[0].button;
    pads += mgr == &gPadMgr;
}
void AudioMgr_HandleRetrace(AudioMgr *mgr) { audio += mgr == &sAudioMgr; }
s32 DmaMgr_RequestSync(void *dest, uintptr_t rom, size_t n) {
    requests++;
    lastRom = rom;
    if (reject || n != ITEM_ICON_SIZE || ((uintptr_t)dest & 7)) return -1;
    *(u8 *)dest = requests;
    return 0;
}

int main(void) {
    OSMesgQueue q;
    OSMesg storage[3], msg;
    PortHudInfo hud;
    const u8 *icon;
    int i;
    osCreateMesgQueue(&q, storage, 3);
    CHECK(osRecvMesg(&q, NULL, OS_MESG_BLOCK) == -1);
    for (i = 0; i < 64; i++) {
        CHECK(!osSendMesg(&q, (OSMesg)1, 0));
        CHECK(!osSendMesg(&q, (OSMesg)2, 0));
        CHECK(!osJamMesg(&q, (OSMesg)3, 0));
        CHECK(osSendMesg(&q, NULL, OS_MESG_BLOCK) == -1);
        CHECK(!osRecvMesg(&q, &msg, 0) && msg == (OSMesg)3);
        CHECK(!osRecvMesg(&q, &msg, 0) && msg == (OSMesg)1);
        CHECK(!osRecvMesg(&q, &msg, 0) && msg == (OSMesg)2);
    }
    osSetEventMesg(OS_EVENT_SI, &q, (OSMesg)5);
    CHECK(!osContStartReadData(&q) && !osRecvMesg(&q, &msg, 0) && msg == (OSMesg)5);
    input_buttons = 0x8000;
    Port3ds_PumpInput();
    CHECK(pads == 1 && gPadMgr.pads[0].button == 0x8000 && !gPadMgr.pads[1].button);
    CHECK(gPadMgr.pads[0].stick_x == -42 && gPadMgr.pads[0].stick_y == 63);
    input_buttons = 0x1000;
    Port3ds_PumpInput();
    CHECK(pads == 2 && pad_samples[1] == 0x1000);
    input_buttons = 0;
    Port3ds_PumpInput();
    CHECK(pads == 3 && pad_samples[2] == 0);
    gAudioCtx.audioResetQueueP = &q;
    gAudioCtx.specId = 7;
    Port3ds_PumpAudio();
    CHECK(!q.validCount && audio == 1);
    D_80133418 = 1;
    Port3ds_PumpAudio();
    CHECK(audio == 2 && R_AUDIOMGR_ACTIVITY_LEVEL == AUDIOMGR_ACTIVITY_LEVEL_ALL);
    CHECK(!osRecvMesg(&q, &msg, 0) && msg == (OSMesg)7 && !q.validCount);
    now = 1000000064;
    CHECK(osGetTime() == 46875003 && osGetCount() == 46875003);
    osViSwapBuffer(storage);
    CHECK(osViGetNextFramebuffer() == storage && osViGetCurrentFramebuffer() == storage);
    CHECK(gPortHudTop == 2 && gPortTouchPage == -1 && gPortTouchAssignC == -1);
    Port_GetHudInfo(&hud);
    CHECK(!hud.valid && hud.keys == -1 && hud.cItem[0] == ITEM_NONE);
    gSaveContext.gameMode = GAMEMODE_NORMAL;
    gSaveContext.save.info.playerData.healthCapacity = 48;
    gSaveContext.save.info.equips.buttonItems[1] = ITEM_BOW_FIRE;
    gItemSlots[ITEM_BOW] = 3;
    gSaveContext.save.info.inventory.ammo[3] = 13;
    gSaveContext.mapIndex = 20;
    gPortTouchSafe = gPortTargetActive = 1;
    gPortTargetHp = 3;
    gPortTargetMaxHp = 7;
    Port_GetHudInfo(&hud);
    CHECK(hud.valid && hud.touchSafe && hud.targetActive && hud.targetHp == 3 && hud.targetMaxHp == 7);
    CHECK(hud.cAmmo[0] == 13 && !hud.dungeonItems);
    CHECK(!Port_GetItemIcon(-1) && !requests);
    icon = Port_GetItemIcon(0);
    CHECK(icon && *icon == 1 && lastRom == GET_ITEM_ICON_VROM(0));
    CHECK(Port_GetItemIcon(0) == icon && requests == 1);
    reject = 1;
    CHECK(!Port_GetItemIcon(ITEM_GIANTS_KNIFE));
    reject = 0;
    CHECK(Port_GetItemIcon(ITEM_GIANTS_KNIFE) && requests == 3);
    return 0;
}
