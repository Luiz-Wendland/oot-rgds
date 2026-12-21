/* Native START skip: inspect the script before applying gameplay effects. */
#include "native_cutscene.h"
#include "controller.h"
#include "memory_utils.h"
#include "quake.h"
#include "sequence.h"
#include "audio.h"
#include "cutscene_flags.h"
#include "save.h"
#include "message.h"
#include "player.h"
#include "camera.h"
#include "one_point_cutscene.h"

s32 Cutscene_TrySkipOnepoint(PlayState* play, CutsceneContext* csCtx) {
    extern int PortRgds_SkipCutsceneEnabled(void);
    extern void PortRgds_SettingsTrace(const char*, unsigned, unsigned, unsigned, unsigned);
    extern void PortRgds_InputTrace(const char*, unsigned, unsigned);
    Camera* activeCam;
    Player* player;

    if (!PortRgds_SkipCutsceneEnabled() || gSaveContext.gameMode != GAMEMODE_NORMAL ||
        gSaveContext.fileNum >= 3 || csCtx->state != CS_STATE_IDLE ||
        play->transitionTrigger != TRANS_TRIGGER_OFF || play->msgCtx.msgMode != MSGMODE_NONE ||
        play->activeCamId == CAM_ID_MAIN ||
        !CHECK_BTN_ALL(play->state.input[0].press.button, BTN_START)) {
        return false;
    }
    activeCam = play->cameraPtrs[play->activeCamId];
    player = GET_PLAYER(play);
    if (activeCam == NULL || activeCam->timer <= 5 || activeCam->csId == 0 ||
        activeCam->csId == 0x7FFF || player == NULL ||
        player->csAction != PLAYER_CSACTION_NONE) {
        return false;
    }
    OnePointCutscene_EndCutscene(play, play->activeCamId);
    play->state.input[0].press.button &= ~BTN_START;
    PortRgds_InputTrace("START consumed onepoint", play->sceneId, 0);
    PortRgds_SettingsTrace("START onepoint", activeCam->csId, activeCam->timer,
                           play->activeCamId, play->sceneId);
    return true;
}

s32 Cutscene_DestinationStartEligible(PlayState* play, CutsceneContext* csCtx, CsCmdDestination* cmd) {
    extern int PortRgds_SkipCutsceneEnabled(void);

    return PortRgds_SkipCutsceneEnabled() && gSaveContext.gameMode == GAMEMODE_NORMAL &&
        gSaveContext.fileNum < 3 && csCtx->state == CS_STATE_RUN && csCtx->curFrame > 20 &&
        csCtx->curFrame < cmd->startFrame && play->transitionTrigger == TRANS_TRIGGER_OFF &&
        CHECK_BTN_ALL(play->state.input[0].press.button, BTN_START);
}

/* State shared with the normal script interpreter. */
extern u16 sCurTextId, sCurOcarinaAction;
extern s16 sQuakeIndex;
extern void CutsceneCmd_Destination(PlayState *, CutsceneContext *, CsCmdDestination *);

static s32 Cutscene_CamSplineByteSize(u8* script) {
    s32 size = sizeof(CsCmdCam);
    script += sizeof(CsCmdCam);
    for (;;) {
        u8 stop = (((CutsceneCameraPoint*)script)->continueFlag == CS_CAM_STOP);
        script += sizeof(CutsceneCameraPoint);
        size += sizeof(CutsceneCameraPoint);
        if (stop) {
            break;
        }
    }
    return size;
}

s32 Cutscene_TrySkipScripted(PlayState* play, CutsceneContext* csCtx, u8* csScriptStart,
                                    u8* scriptBody, s32 totalEntries, s32 csFrameCount) {
    extern int PortRgds_SkipCutsceneEnabled(void);
    extern void PortRgds_SettingsTrace(const char*, unsigned, unsigned, unsigned, unsigned);
    extern void PortRgds_InputTrace(const char*, unsigned, unsigned);
    u16 origFrame = csCtx->curFrame;
    s32 pass;
    s32 hasDest = false;
    s32 hasUnreachedOcarina = false;
    CsCmdDestination* destCmd = NULL;

    if (!PortRgds_SkipCutsceneEnabled() || gSaveContext.gameMode != GAMEMODE_NORMAL ||
        gSaveContext.fileNum >= 3 || csCtx->state != CS_STATE_RUN || origFrame <= 20 ||
        play->transitionTrigger != TRANS_TRIGGER_OFF ||
        !CHECK_BTN_ALL(play->state.input[0].press.button, BTN_START)) {
        return false;
    }

    if (sCurOcarinaAction != 0) {
        return false;
    }

    /* Pass 0: inspect script for destination / unreached ocarina action before mutating state.
     * Pass 1: fast-forward remaining non-visual commands (flags, time, lighting, destination). */
    for (pass = 0; pass < 2; pass++) {
        u8* p = scriptBody;
        s16 i;
        s32 cmdType;
        s32 cmdEntries;
        s16 j;

        if (pass == 1) {
            if (!hasDest && hasUnreachedOcarina) {
                return false;
            }
            play->state.input[0].press.button &= ~BTN_START;
            PortRgds_InputTrace("START consumed scripted", play->sceneId, 0);
        }

        for (i = 0; i < totalEntries; i++) {
            if (p < csScriptStart || (p - csScriptStart) > 0x40000) {
                break;
            }
            MemCpy(&cmdType, p, sizeof(cmdType));
            p += sizeof(cmdType);
            if (cmdType == CS_CMD_END_OF_SCRIPT) {
                break;
            }

            switch (cmdType) {
                case CS_CMD_MISC:
                    MemCpy(&cmdEntries, p, sizeof(cmdEntries));
                    p += sizeof(cmdEntries);
                    for (j = 0; j < cmdEntries; j++) {
                        CsCmdMisc* m = (CsCmdMisc*)p;
                        if (pass == 1 && (m->endFrame > origFrame || m->startFrame >= origFrame)) {
                            switch (m->type) {
                                case CS_MISC_SET_CSFLAG_0:
                                    CutsceneFlags_Set(play, 0);
                                    if (gSaveContext.save.entranceIndex == ENTR_TEMPLE_OF_TIME_0) {
                                        CutsceneFlags_Set(play, 2);
                                    }
                                    break;
                                case CS_MISC_SET_CSFLAG_1:
                                    CutsceneFlags_Set(play, 1);
                                    break;
                                case CS_MISC_SET_CSFLAG_3:
                                    CutsceneFlags_Set(play, 3);
                                    break;
                                case CS_MISC_SET_CSFLAG_4:
                                    CutsceneFlags_Set(play, 4);
                                    break;
                                case CS_MISC_SET_FLAG_FAST_WINDMILL:
                                    SET_EVENTCHKINF(EVENTCHKINF_65);
                                    break;
                                case CS_MISC_SET_FLAG_DRAINED_WELL:
                                    SET_EVENTCHKINF(EVENTCHKINF_DRAINED_WELL);
                                    break;
                                case CS_MISC_SET_FLAG_RESTORED_LAKE_HYLIA:
                                    SET_EVENTCHKINF(EVENTCHKINF_RESTORED_LAKE_HYLIA);
                                    break;
                                case CS_MISC_STOP_STORM_AND_ADVANCE_TO_DAY:
                                    play->envCtx.precipitation[PRECIP_RAIN_MAX] = 0;
                                    play->envCtx.stormRequest = STORM_REQUEST_STOP;
                                    if (gSaveContext.save.dayTime < CLOCK_TIME(7, 0)) {
                                        gSaveContext.save.dayTime = CLOCK_TIME(7, 0);
                                    }
                                    gWeatherMode = WEATHER_MODE_CLEAR;
                                    Audio_SetNatureAmbienceChannelIO(NATURE_CHANNEL_RAIN, CHANNEL_IO_PORT_1, 0);
                                    break;
                                case CS_MISC_TIME_ADVANCE_TO_NIGHT:
                                    if (gSaveContext.save.dayTime < CLOCK_TIME(19, 0) - 1) {
                                        gSaveContext.save.dayTime = CLOCK_TIME(19, 0) - 1;
                                    }
                                    break;
                                case CS_MISC_RESUME_ALL_ACTORS:
                                    play->haltAllActors = false;
                                    break;
                                case CS_MISC_QUAKE_STOP:
                                    Quake_RemoveRequest(sQuakeIndex);
                                    break;
                                case CS_MISC_SUNSSONG_START:
                                    gSaveContext.sunsSongState = SUNSSONG_START;
                                    break;
                                default:
                                    break;
                            }
                        }
                        p += sizeof(CsCmdMisc);
                    }
                    break;

                case CS_CMD_LIGHT_SETTING:
                    MemCpy(&cmdEntries, p, sizeof(cmdEntries));
                    p += sizeof(cmdEntries);
                    for (j = 0; j < cmdEntries; j++) {
                        CsCmdLightSetting* ls = (CsCmdLightSetting*)p;
                        if (pass == 1 && ls->startFrame >= origFrame) {
                            play->envCtx.lightSettingOverride = ls->settingPlusOne - 1;
                            play->envCtx.lightBlend = 1.0f;
                        }
                        p += sizeof(CsCmdLightSetting);
                    }
                    break;

                case CS_CMD_START_SEQ:
                    MemCpy(&cmdEntries, p, sizeof(cmdEntries));
                    p += sizeof(cmdEntries) + cmdEntries * (s32)sizeof(CsCmdStartSeq);
                    break;

                case CS_CMD_STOP_SEQ:
                    MemCpy(&cmdEntries, p, sizeof(cmdEntries));
                    p += sizeof(cmdEntries) + cmdEntries * (s32)sizeof(CsCmdStopSeq);
                    break;

                case CS_CMD_FADE_OUT_SEQ:
                    MemCpy(&cmdEntries, p, sizeof(cmdEntries));
                    p += sizeof(cmdEntries) + cmdEntries * (s32)sizeof(CsCmdFadeOutSeq);
                    break;

                case CS_CMD_RUMBLE_CONTROLLER:
                    MemCpy(&cmdEntries, p, sizeof(cmdEntries));
                    p += sizeof(cmdEntries) + cmdEntries * (s32)sizeof(CsCmdRumble);
                    break;

                case CS_CMD_TIME:
                    MemCpy(&cmdEntries, p, sizeof(cmdEntries));
                    p += sizeof(cmdEntries);
                    for (j = 0; j < cmdEntries; j++) {
                        CsCmdTime* t = (CsCmdTime*)p;
                        if (pass == 1 && t->startFrame >= origFrame) {
                            s16 hours = (t->hour * 60.0f) / (24.0f * 60.0f / 0x10000);
                            s16 minutes = (t->minute + 1) / (24.0f * 60.0f / 0x10000);
                            gSaveContext.save.dayTime = hours + minutes;
                            gSaveContext.skyboxTime = hours + minutes;
                        }
                        p += sizeof(CsCmdTime);
                    }
                    break;

                case CS_CMD_CAM_EYE_SPLINE:
                case CS_CMD_CAM_EYE_SPLINE_REL_TO_PLAYER:
                case CS_CMD_CAM_AT_SPLINE:
                case CS_CMD_CAM_AT_SPLINE_REL_TO_PLAYER:
                    p += Cutscene_CamSplineByteSize(p);
                    break;

                case CS_CMD_CAM_EYE:
                case CS_CMD_CAM_AT:
                    p += sizeof(CsCmdCam) + sizeof(CutsceneCameraPoint);
                    break;

                case CS_CMD_DESTINATION:
                    p += sizeof(cmdEntries);
                    if (((CsCmdDestination*)p)->startFrame > origFrame) {
                        hasDest = true;
                        if (pass == 1 && destCmd == NULL) {
                            destCmd = (CsCmdDestination*)p;
                        }
                    }
                    p += sizeof(CsCmdDestination);
                    break;

                case CS_CMD_TEXT:
                    MemCpy(&cmdEntries, p, sizeof(cmdEntries));
                    p += sizeof(cmdEntries);
                    for (j = 0; j < cmdEntries; j++) {
                        CsCmdText* tc = (CsCmdText*)p;
                        if (pass == 0 && tc->textId != CS_TEXT_ID_NONE &&
                            tc->type == CS_TEXT_OCARINA_ACTION && tc->endFrame > origFrame) {
                            hasUnreachedOcarina = true;
                        }
                        p += sizeof(CsCmdText);
                    }
                    break;

                case CS_CMD_TRANSITION:
                    p += sizeof(cmdEntries) + sizeof(CsCmdTransition);
                    break;

                default:
                    MemCpy(&cmdEntries, p, 4);
                    p += sizeof(cmdEntries);
                    if (cmdEntries < 0 || cmdEntries > 1000) {
                        i = totalEntries;
                        break;
                    }
                    p += cmdEntries * 0x30;
                    break;
            }
        }
    }

    if (destCmd != NULL && play->transitionTrigger == TRANS_TRIGGER_OFF) {
        csCtx->curFrame = destCmd->startFrame;
        CutsceneCmd_Destination(play, csCtx, destCmd);
        PortRgds_SettingsTrace("START skip dest", destCmd->destination, origFrame,
                               destCmd->startFrame, gSaveContext.fileNum);
        return true;
    }

    play->haltAllActors = false;
    gVisMonoColor.a = 0;
    play->envCtx.fillScreen = false;
    sCurTextId = 0;
    sCurOcarinaAction = 0;
    if (play->msgCtx.msgMode != MSGMODE_NONE) {
        Message_CloseTextbox(play);
    }
    csCtx->curFrame = csFrameCount + 1;
    if (csCtx->state != CS_STATE_RUN_UNSTOPPABLE) {
        csCtx->state = CS_STATE_STOP;
    }
    PortRgds_SettingsTrace("START skip script", play->sceneId, origFrame,
                           csFrameCount, gSaveContext.save.cutsceneIndex);
    return true;
}
