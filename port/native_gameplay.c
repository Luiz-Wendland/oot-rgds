/* These entry points replace individual engine calls only in their owning
 * actor or HUD translation unit. Other actors retain the stock services. */
#include "actor.h"
#include "animation.h"
#include "sfx.h"
#include "z_lib.h"
#include "overlays/actors/ovl_En_Kz/z_en_kz.h"
#include "rgds_settings.h"

void rgds_health_sound(u16 id) {
    if (id != NA_SE_SY_HITPOINT_ALARM || PortRgds_LowHealthAlarmEnabled())
        Sfx_PlaySfxCentered(id);
}

void rgds_switch_focus(Actor *actor, f32 offset) {
    /* Both parameter values encode floor switches. Correct the placement
     * before the engine computes the focus from world position. */
    if ((actor->params == 0x1200 || actor->params == 0x3A00) &&
        PortRgds_FixFloorSwitchesEnabled())
        actor->world.pos.y = actor->home.pos.y;
    Actor_SetFocus(actor, offset);
}

void rgds_dance_animation(SkelAnime *skel, AnimationInfo *table, s32 index) {
    AnimationInfo local;
    if (PortRgds_FixDaruniaDanceEnabled()) {
        switch (index) {
            case 7: case 9: case 13:
            case 8: case 10:
                local = table[index];
                local.playSpeed = (index == 8 || index == 10) ? 0.77f : 0.78f;
                Animation_ChangeByInfo(skel, &local, 0);
                return;
        }
    }
    Animation_ChangeByInfo(skel, table, index);
}

extern void EnKz_Mweep(EnKz *, struct PlayState *);

void rgds_king_move(Actor *actor) {
    EnKz *king = (EnKz *)actor;
    /* Consume the previous frame's speed first. The action still owns
     * path completion, stopping movement and consuming the letter. */
    Actor_MoveXZGravity(actor);
    if (king->actionFunc == EnKz_Mweep)
        actor->speed = PortRgds_FastKingZoraEnabled() ? 0.5f : 0.1f;
}

/* Identity for an unclaimed gravedigging prize. Run normal item physics
 * and pickup logic even when the option changes after the dig. */
extern void EnItem00_Update(Actor *, struct PlayState *);
void rgds_dampe_update(Actor *actor, struct PlayState *play) {
    EnItem00_Update(actor,play);
}

#include "audio.h"
#include "play_state.h"
#include "overlays/actors/ovl_En_G_Switch/z_en_g_switch.h"
extern s16 rgds_silver_count(void);

void EnGSwitch_SilverRupeeTracker(EnGSwitch *tracker, PlayState *play) {
    static const s8 intervals[]={0,2,4,5,7,9,11,13,15,17};
    s16 count=rgds_silver_count(), note=tracker->noteIndex;
    if (note>=0 && note<count && count<=(s16)sizeof(intervals)) {
        Audio_PlaySfxTransposed(&gSfxDefaultPos,NA_SE_EV_FIVE_COUNT_LUPY,intervals[note]);
        tracker->noteIndex=count;
    }
    if (count<tracker->silverCount) return;
    if (play->sceneId==SCENE_GERUDO_TRAINING_GROUND && tracker->actor.room==2) {
        Flags_SetTempClear(play,2);
    } else {
        Sfx_PlaySfxCentered(NA_SE_SY_CORRECT_CHIME);
        Flags_SetSwitch(play,tracker->switchFlag);
    }
    Sfx_PlaySfxCentered(NA_SE_SY_GET_RUPY);
    Actor_Kill(&tracker->actor);
}
