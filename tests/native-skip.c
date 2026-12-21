#include "native_cutscene.h"
#include "controller.h"
#include "save.h"
#include "message.h"
#include "camera.h"
#include "player.h"

SaveContext gSaveContext;
union Color_RGBA8_u32 gVisMonoColor;
u8 gWeatherMode;
u16 sCurTextId, sCurOcarinaAction;
s16 sQuakeIndex;
static PlayState play;
static CutsceneContext ctx;
static int enabled, destinations, traces, ended;
static Camera cam;
static Player player;

int PortRgds_SkipCutsceneEnabled(void) { return enabled; }
void PortRgds_SettingsTrace(const char *s, unsigned a, unsigned b, unsigned c, unsigned d) { traces++; }
void PortRgds_InputTrace(const char *s, unsigned a, unsigned b) { (void)s; (void)a; (void)b; }
void *MemCpy(void *out, const void *in, s32 n) { return __builtin_memcpy(out,in,n); }
void CutsceneCmd_Destination(PlayState *p, CutsceneContext *c, CsCmdDestination *d) {
    if (p == &play && c == &ctx && c->curFrame == 60 && d->destination == 5) destinations++;
}
s16 OnePointCutscene_EndCutscene(PlayState *p, s16 camId) {
    if (p != &play || camId != play.activeCamId) __builtin_trap();
    ended++;
    return 1;
}
void Audio_SetNatureAmbienceChannelIO(u8 a, u8 b, u8 c) { __builtin_trap(); }
void CutsceneFlags_Set(PlayState *p, s16 n) { __builtin_trap(); }
void Message_CloseTextbox(PlayState *p) { __builtin_trap(); }
u32 Quake_RemoveRequest(s16 n) { __builtin_trap(); }

static void reset_onepoint(void) {
    ctx.state = CS_STATE_IDLE;
    play.transitionTrigger = TRANS_TRIGGER_OFF;
    play.msgCtx.msgMode = MSGMODE_NONE;
    play.activeCamId = 1;
    play.cameraPtrs[1] = &cam;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].head = (Actor *)&player;
    play.state.input[0].press.button = BTN_START;
    gSaveContext.gameMode = GAMEMODE_NORMAL;
    gSaveContext.fileNum = 0;
    cam.timer = 10;
    cam.csId = 5;
    player.csAction = PLAYER_CSACTION_NONE;
    enabled = 1;
    traces = 0;
    ended = 0;
}
static int check_onepoint(void) {
    reset_onepoint();
    if (!Cutscene_TrySkipOnepoint(&play, &ctx)) return 1;
    if (ended != 1 || traces != 1 || play.state.input[0].press.button) return 2;
    reset_onepoint(); enabled = 0;
    if (Cutscene_TrySkipOnepoint(&play, &ctx) || ended || traces) return 3;
    reset_onepoint(); gSaveContext.fileNum = 3;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 4;
    reset_onepoint(); gSaveContext.gameMode = GAMEMODE_TITLE_SCREEN;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 5;
    reset_onepoint(); ctx.state = CS_STATE_RUN;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 6;
    reset_onepoint(); play.transitionTrigger = TRANS_TRIGGER_START;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 7;
    reset_onepoint(); play.msgCtx.msgMode = MSGMODE_TEXT_DISPLAYING;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 8;
    reset_onepoint(); play.activeCamId = CAM_ID_MAIN;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 9;
    reset_onepoint(); play.state.input[0].press.button = 0;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 10;
    reset_onepoint(); cam.timer = 5;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 11;
    reset_onepoint(); cam.csId = 0;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 12;
    reset_onepoint(); cam.csId = 0x7FFF;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 13;
    reset_onepoint(); play.actorCtx.actorLists[ACTORCAT_PLAYER].head = NULL;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 14;
    reset_onepoint(); player.csAction = 1;
    if (Cutscene_TrySkipOnepoint(&play, &ctx)) return 15;
    if (ended || traces) return 16;
    return 0;
}
static int check_destination(void) {
    CsCmdDestination dest = {0};
    dest.startFrame = 60;
    reset_onepoint();
    ctx.state = CS_STATE_RUN;
    ctx.curFrame = 30;
    if (!Cutscene_DestinationStartEligible(&play, &ctx, &dest)) return 1;
    enabled = 0;
    if (Cutscene_DestinationStartEligible(&play, &ctx, &dest)) return 2;
    enabled = 1; ctx.curFrame = 20;
    if (Cutscene_DestinationStartEligible(&play, &ctx, &dest)) return 3;
    ctx.curFrame = 60;
    if (Cutscene_DestinationStartEligible(&play, &ctx, &dest)) return 4;
    ctx.curFrame = 30; ctx.state = CS_STATE_STOP;
    if (Cutscene_DestinationStartEligible(&play, &ctx, &dest)) return 5;
    ctx.state = CS_STATE_RUN;
    play.transitionTrigger = TRANS_TRIGGER_START;
    if (Cutscene_DestinationStartEligible(&play, &ctx, &dest)) return 6;
    reset_onepoint(); ctx.state = CS_STATE_RUN; ctx.curFrame = 30;
    play.state.input[0].press.button = 0;
    if (Cutscene_DestinationStartEligible(&play, &ctx, &dest)) return 7;
    reset_onepoint(); ctx.state = CS_STATE_RUN; ctx.curFrame = 30;
    gSaveContext.fileNum = 3;
    if (Cutscene_DestinationStartEligible(&play, &ctx, &dest)) return 8;
    if (ended || traces || play.state.input[0].press.button != BTN_START) return 9;
    return 0;
}
int main(void) {
    int rc;
    if ((rc = check_onepoint())) return 20 + rc;
    if ((rc = check_destination())) return 40 + rc;
    gSaveContext.gameMode = GAMEMODE_NORMAL;
    gSaveContext.fileNum = 0;
    traces = destinations = ended = 0;
    enabled = 0;
    struct {
        s32 text, count;
        CsCmdText command;
        s32 dest, count2;
        CsCmdDestination target;
    } script = {0};
    u8 *body = (u8 *)&script;
    script.text = CS_CMD_TEXT;
    script.count = script.count2 = 1;
    script.command.textId = 1;
    script.command.type = CS_TEXT_OCARINA_ACTION;
    script.command.endFrame = 50;
    script.dest = CS_CMD_DESTINATION;
    script.target.startFrame = 60;
    script.target.destination = 5;
    ctx.state = CS_STATE_RUN;
    ctx.curFrame = 30;
    play.transitionTrigger = TRANS_TRIGGER_OFF;
    play.state.input[0].press.button = BTN_START;
#define SKIP(n) Cutscene_TrySkipScripted(&play,&ctx,body,body,n,100)
    if (SKIP(2)) return 1;
    enabled = 1;
    sCurOcarinaAction = 1;
    if (SKIP(2)) return 2;
    sCurOcarinaAction = 0;
    if (SKIP(1) || traces || destinations || ctx.curFrame != 30 ||
        play.state.input[0].press.button != BTN_START) return 3;
    if (!SKIP(2) || destinations != 1 || traces != 1 || play.state.input[0].press.button) return 4;
    play.state.input[0].press.button = BTN_START;
    play.msgCtx.msgMode = MSGMODE_NONE;
    if (!SKIP(1) || ctx.state != CS_STATE_STOP || ctx.curFrame != 101 || traces != 2) return 5;
    return 0;
}
