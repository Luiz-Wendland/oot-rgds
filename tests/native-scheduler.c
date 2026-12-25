#include "ultra64.h"
#include "sched.h"

static Scheduler scheduler;
static OSScTask gfx, audio, other;
static CfbInfo frame;
static u16 pixels[2];
static OSMesg commands[4];
static unsigned cursor, events, initialized, invalid;

void osCreateMesgQueue(OSMesgQueue *q, OSMesg *buf, s32 count) {
    if (count != 8) invalid++;
    if (q == &scheduler.cmdQueue && buf == scheduler.cmdMsgBuf) initialized |= 1;
    if (q == &scheduler.interruptQueue && buf == scheduler.interruptMsgBuf) initialized |= 2;
}
s32 osRecvMesg(OSMesgQueue *q, OSMesg *msg, s32 mode) {
    if (q != &scheduler.cmdQueue || mode != OS_MESG_NOBLOCK) invalid++;
    if (cursor >= 4) return -1;
    *msg = commands[cursor++];
    return 0;
}
s32 osSendMesg(OSMesgQueue *q, OSMesg msg, s32 mode) {
    if (q != &scheduler.interruptQueue || mode != OS_MESG_NOBLOCK) invalid++;
    events = events * 10 + (unsigned)(uintptr_t)msg;
    return 0;
}
void PortGfx_RunTask(OSTask *task) {
    if (task != &gfx.list) invalid++;
    events = events * 10 + 1;
}
void osViSwapBuffer(void *ptr) {
    if (ptr != pixels) invalid++;
    events = events * 10 + 2;
}
void Port3ds_AudioTaskRun(void *task) {
    if (task != &audio.list) invalid++;
    events = events * 10 + 4;
}
int main(void) {
    Sched_Init(&scheduler, NULL, 0, 0, 0, NULL);
    if (initialized != 3 || invalid) return 1;
    gfx.list.t.type = M_GFXTASK;
    gfx.flags = OS_SC_SWAPBUFFER;
    frame.swapBuffer = pixels;
    gfx.framebuffer = &frame;
    audio.list.t.type = M_AUDTASK;
    gfx.msgQueue = audio.msgQueue = other.msgQueue = &scheduler.interruptQueue;
    gfx.msg = (OSMesg)3;
    audio.msg = (OSMesg)5;
    other.msg = (OSMesg)6;
    commands[0] = &gfx;
    commands[1] = NULL;
    commands[2] = &audio;
    commands[3] = &other;
    Sched_Notify(&scheduler);
    if (invalid || cursor != 4 || events != 123456) return 2;
    gfx.flags = 0;
    gfx.msgQueue = NULL;
    cursor = events = 0;
    Sched_Notify(&scheduler);
    Sched_Notify(&scheduler);
    return invalid || events != 1456 ? 3 : 0;
}
