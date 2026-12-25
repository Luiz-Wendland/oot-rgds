#include "native_kaleido.h"

#include "rgds_kaleido_policy.h"
#include "rgds_settings.h"
#include "native_sram.h"

#include "play_state.h"
#include "save.h"
#include "sfx.h"
#include "sram.h"
#include "regs.h"

static RgdsKaleidoAnimSession sAnimSession;

void rgds_kaleido_fast_pause_begin(void) {
    R_PAUSE_UI_ANIMS_DURATION =
        rgds_kaleido_anim_session_begin(&sAnimSession, R_PAUSE_UI_ANIMS_DURATION,
                                        PortRgds_FastPauseEnabled());
}

void rgds_kaleido_fast_pause_end(void) {
    R_PAUSE_UI_ANIMS_DURATION =
        rgds_kaleido_anim_session_end(&sAnimSession, R_PAUSE_UI_ANIMS_DURATION);
}

int rgds_kaleido_manual_save(PlayState *play) {
    Play_SaveSceneFlags(play);
    gSaveContext.save.info.playerData.savedSceneId = play->sceneId;
    Sram_WriteSave(&play->sramCtx);
    if (!PortSram_FlushVerified()) {
        SFX_PLAY_CENTERED(NA_SE_SY_ERROR);
        return 0;
    }
    SFX_PLAY_CENTERED(NA_SE_SY_PIECE_OF_HEART);
    return 1;
}

s16 rgds_kaleido_save_delay(void) {
    return rgds_kaleido_save_delay_value(PortRgds_FastSaveEnabled());
}

void rgds_kaleido_lr_override(Gfx **dlp) {
    RgdsKaleidoRgba color;

    if (!PortRgds_FixPauseLREnabled()) {
        return;
    }
    color = rgds_kaleido_lr_default_color(1, 0);
    gDPSetPrimColor(*dlp, 0, 0, color.r, color.g, color.b, color.a);
    (*dlp)++;
}

void rgds_kaleido_process_player_prerender(PreRender *preRender) {
    /* Direct preview texture owns the image on native; no CPU wait/filter. */
    PreRender_Destroy(preRender);
}
