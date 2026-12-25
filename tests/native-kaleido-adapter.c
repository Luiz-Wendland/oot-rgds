#include "native_kaleido.h"
#include "rgds_kaleido_policy.h"
#include "play_state.h"
#include "save.h"
#include "sfx.h"
#include "sram.h"
#include "regs.h"

#define CHECK(c, n) do { if (!(c)) return (n); } while (0)

SaveContext gSaveContext;
static RegEditor sRegEditor;
RegEditor *gRegEditor = &sRegEditor;
Vec3f gSfxDefaultPos;
f32 gSfxDefaultFreqAndVolScale;
s8 gSfxDefaultReverb;

static int sFastPause;
static int sFastSave;
static int sLrFix;
static int sFlushOk;
static char sEvents[8];
static int sEventCount;
static int sSfxArgsOk = 1;
static PlayState *sFlagsPlay;
static SramContext *sWriteCtx;
static int sDestroyCount;
static PreRender *sDestroyArg;
static PlayState sPlay;

int PortRgds_FastPauseEnabled(void) { return sFastPause; }
int PortRgds_FastSaveEnabled(void) { return sFastSave; }
int PortRgds_FixPauseLREnabled(void) { return sLrFix; }

static void reset_events(void) {
    sEventCount = 0;
    sEvents[0] = 0;
}

static void record_event(char event) {
    if (sEventCount < (int)sizeof(sEvents)) {
        sEvents[sEventCount++] = event;
    }
}

static int events_are(const char *expected, int count) {
    int i;
    if (sEventCount != count) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        if (sEvents[i] != expected[i]) {
            return 0;
        }
    }
    return 1;
}

void Play_SaveSceneFlags(PlayState *play) {
    sFlagsPlay = play;
    record_event('F');
}

void Sram_WriteSave(SramContext *sramCtx) {
    sWriteCtx = sramCtx;
    record_event('W');
}

int PortSram_FlushVerified(void) {
    record_event('V');
    return sFlushOk;
}

void Audio_PlaySfxGeneral(u16 sfxId, Vec3f *pos, u8 token, f32 *freqScale, f32 *vol, s8 *reverbAdd) {
    if (pos != &gSfxDefaultPos || token != 4 ||
        freqScale != &gSfxDefaultFreqAndVolScale ||
        vol != &gSfxDefaultFreqAndVolScale || reverbAdd != &gSfxDefaultReverb) {
        sSfxArgsOk = 0;
    }
    if (sfxId == NA_SE_SY_PIECE_OF_HEART) {
        record_event('H');
    } else if (sfxId == NA_SE_SY_ERROR) {
        record_event('E');
    } else {
        record_event('?');
    }
}

void PreRender_Destroy(PreRender *preRender) {
    sDestroyCount++;
    sDestroyArg = preRender;
}

static int test_fast_pause(void) {
    sFastPause = 0;
    R_PAUSE_UI_ANIMS_DURATION = 8;
    rgds_kaleido_fast_pause_begin();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 8, 1);
    rgds_kaleido_fast_pause_end();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 8, 2);

    sFastPause = 1;
    R_PAUSE_UI_ANIMS_DURATION = 8;
    rgds_kaleido_fast_pause_begin();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 4, 3);
    rgds_kaleido_fast_pause_end();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 8, 4);

    R_PAUSE_UI_ANIMS_DURATION = 0;
    rgds_kaleido_fast_pause_begin();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 0, 5);
    rgds_kaleido_fast_pause_end();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 0, 6);

    R_PAUSE_UI_ANIMS_DURATION = 13;
    rgds_kaleido_fast_pause_begin();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 4, 7);
    rgds_kaleido_fast_pause_end();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 13, 8);

    /* The capture is consumed once; a later end leaves the live value. */
    sFastPause = 0;
    R_PAUSE_UI_ANIMS_DURATION = 7;
    rgds_kaleido_fast_pause_end();
    CHECK(R_PAUSE_UI_ANIMS_DURATION == 7, 9);
    return 0;
}

static int test_manual_save(void) {
    reset_events();
    sFlushOk = 1;
    sFastSave = 0;
    sFlagsPlay = 0;
    sWriteCtx = 0;
    gSaveContext.save.info.playerData.savedSceneId = 0;
    sPlay.sceneId = 42;
    CHECK(rgds_kaleido_manual_save(&sPlay) == 1, 10);
    CHECK(events_are("FWVH", 4), 11);
    CHECK(sFlagsPlay == &sPlay, 12);
    CHECK(sWriteCtx == &sPlay.sramCtx, 13);
    CHECK(gSaveContext.save.info.playerData.savedSceneId == 42, 14);
    CHECK(sSfxArgsOk, 15);
    CHECK(rgds_kaleido_save_delay() == 90, 16);

    sFastSave = 1;
    CHECK(rgds_kaleido_save_delay() == 3, 17);

    /* Failed durable flush: error sound after the write, no heart sound,
     * saved scene id still updated, caller keeps the prompt state. */
    reset_events();
    sFlushOk = 0;
    sPlay.sceneId = 44;
    gSaveContext.save.info.playerData.savedSceneId = 0;
    CHECK(rgds_kaleido_manual_save(&sPlay) == 0, 18);
    CHECK(events_are("FWVE", 4), 19);
    CHECK(gSaveContext.save.info.playerData.savedSceneId == 44, 20);
    CHECK(rgds_kaleido_save_delay() == 3, 21);

    /* Retry after failure uses the same ordering and succeeds. */
    reset_events();
    sFlushOk = 1;
    CHECK(rgds_kaleido_manual_save(&sPlay) == 1, 22);
    CHECK(events_are("FWVH", 4), 23);
    CHECK(sSfxArgsOk, 24);
    return 0;
}

static int test_lr_override(void) {
    Gfx dl[2];
    Gfx *cursor;

    dl[0].words.w0 = 0;
    dl[0].words.w1 = 0;
    dl[1].words.w0 = 0;
    dl[1].words.w1 = 0;
    cursor = dl;
    sLrFix = 0;
    rgds_kaleido_lr_override(&cursor);
    CHECK(cursor == dl, 25);
    CHECK(dl[0].words.w0 == 0 && dl[0].words.w1 == 0, 26);

    sLrFix = 1;
    cursor = dl;
    rgds_kaleido_lr_override(&cursor);
    CHECK(cursor == dl + 1, 27);
    CHECK(dl[0].words.w0 == ((unsigned int)G_SETPRIMCOLOR << 24), 28);
    CHECK(dl[0].words.w1 == ((180u << 24) | (210u << 16) | (255u << 8) | 220u), 29);
    CHECK(dl[1].words.w0 == 0 && dl[1].words.w1 == 0, 30);
    return 0;
}

static int test_prerender_process(void) {
    PreRender preRender;

    sDestroyCount = 0;
    sDestroyArg = 0;
    rgds_kaleido_process_player_prerender(&preRender);
    CHECK(sDestroyCount == 1, 31);
    CHECK(sDestroyArg == &preRender, 32);
    return 0;
}

/* Mirrors the donor PAUSE_SAVE_PROMPT_STATE_WAIT_CHOICE hook contract:
 * on failure the caller breaks out before touching prompt state or timer. */
static int donor_save_choice_hook(PlayState *play, s16 *delayTimer) {
    if (!rgds_kaleido_manual_save(play)) {
        return 0;
    }
    play->pauseCtx.savePromptState = PAUSE_SAVE_PROMPT_STATE_SAVED;
    *delayTimer = rgds_kaleido_save_delay();
    return 1;
}

static int test_donor_save_contract(void) {
    s16 delayTimer = 7;

    sPlay.pauseCtx.savePromptState = PAUSE_SAVE_PROMPT_STATE_WAIT_CHOICE;
    sPlay.sceneId = 51;
    sFastSave = 0;
    sFlushOk = 0;
    reset_events();
    CHECK(donor_save_choice_hook(&sPlay, &delayTimer) == 0, 33);
    CHECK(sPlay.pauseCtx.savePromptState == PAUSE_SAVE_PROMPT_STATE_WAIT_CHOICE, 34);
    CHECK(delayTimer == 7, 35);
    CHECK(events_are("FWVE", 4), 36);

    sFlushOk = 1;
    reset_events();
    CHECK(donor_save_choice_hook(&sPlay, &delayTimer) == 1, 37);
    CHECK(sPlay.pauseCtx.savePromptState == PAUSE_SAVE_PROMPT_STATE_SAVED, 38);
    CHECK(delayTimer == 90, 39);
    CHECK(events_are("FWVH", 4), 40);

    sPlay.pauseCtx.savePromptState = PAUSE_SAVE_PROMPT_STATE_WAIT_CHOICE;
    delayTimer = 7;
    sFastSave = 1;
    reset_events();
    CHECK(donor_save_choice_hook(&sPlay, &delayTimer) == 1, 41);
    CHECK(sPlay.pauseCtx.savePromptState == PAUSE_SAVE_PROMPT_STATE_SAVED, 42);
    CHECK(delayTimer == 3, 43);
    CHECK(events_are("FWVH", 4), 44);
    return 0;
}

int main(void) {
    int result;

    result = test_fast_pause();
    if (result) {
        return result;
    }
    result = test_manual_save();
    if (result) {
        return result;
    }
    result = test_lr_override();
    if (result) {
        return result;
    }
    result = test_prerender_process();
    if (result) {
        return result;
    }
    result = test_donor_save_contract();
    if (result) {
        return result;
    }
    return 0;
}
