#include "native_cutscene.h"
#include "controller.h"
#include "save.h"
#include "message.h"

SaveContext gSaveContext;
union Color_RGBA8_u32 gVisMonoColor;
u8 gWeatherMode;
u16 sCurTextId, sCurOcarinaAction;
s16 sQuakeIndex;
static PlayState play;
static CutsceneContext ctx;
static int enabled, destinations, traces;

int PortRgds_SkipCutsceneEnabled(void) { return enabled; }
void PortRgds_SettingsTrace(const char *s, unsigned a, unsigned b, unsigned c, unsigned d) { traces++; }
void *MemCpy(void *out, const void *in, s32 n) { return __builtin_memcpy(out,in,n); }
void CutsceneCmd_Destination(PlayState *p, CutsceneContext *c, CsCmdDestination *d) {
    if (p == &play && c == &ctx && c->curFrame == 60 && d->destination == 5) destinations++;
}
void Audio_SetNatureAmbienceChannelIO(u8 a, u8 b, u8 c) { __builtin_trap(); }
void CutsceneFlags_Set(PlayState *p, s16 n) { __builtin_trap(); }
void Message_CloseTextbox(PlayState *p) { __builtin_trap(); }
u32 Quake_RemoveRequest(s16 n) { __builtin_trap(); }

int main(void) {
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
