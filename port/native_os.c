/* Single-owner libultra services. Game threads are descriptors; retraces
 * and input run explicitly on the platform loop. Never wait on ourselves. */
#include "ultra64.h"
#include "padmgr.h"
#include "audiomgr.h"
#include "audio.h"
#include "regs.h"
#include <stdint.h>
#include <string.h>

#define RGDS_N64_BUTTON_START 0x1000u

extern uint64_t PortRgds_MonotonicNs(void);
extern u16 PortInput_GetPad(s8 *, s8 *);
extern void PadMgr_UpdateInputs(PadMgr *);
extern void AudioMgr_HandleRetrace(AudioMgr *);
extern AudioMgr sAudioMgr;
extern u8 D_80133418;
extern void PortRgds_SettingsTrace(const char *, unsigned, unsigned, unsigned, unsigned);

void osCreateMesgQueue(OSMesgQueue *q, OSMesg *storage, s32 capacity) {
    q->first = q->validCount = 0;
    q->msg = storage;
    q->msgCount = capacity;
}

static s32 enqueue(OSMesgQueue *q, OSMesg value, int front) {
    u32 pos;
    if (!q || !q->msg || q->validCount >= q->msgCount) return -1;
    if (front) {
        q->first = q->first ? q->first - 1 : q->msgCount - 1;
        pos = q->first;
    } else {
        pos = ((u32)q->first + q->validCount) % q->msgCount;
    }
    q->msg[pos] = value;
    ++q->validCount;
    return 0;
}

s32 osSendMesg(OSMesgQueue *q, OSMesg value, s32 flags) {
    (void)flags;
    return enqueue(q, value, 0);
}
s32 osJamMesg(OSMesgQueue *q, OSMesg value, s32 flags) {
    (void)flags;
    return enqueue(q, value, 1);
}
s32 osRecvMesg(OSMesgQueue *q, OSMesg *value, s32 flags) {
    (void)flags;
    if (!q || !q->msg || q->validCount <= 0) return -1;
    if (value) *value = q->msg[q->first];
    if (++q->first == q->msgCount) q->first = 0;
    --q->validCount;
    return 0;
}

static struct {
    OSMesgQueue *queue;
    OSMesg message;
} events[OS_NUM_EVENTS];

void osSetEventMesg(OSEvent id, OSMesgQueue *q, OSMesg msg) {
    if ((u32)id >= OS_NUM_EVENTS) return;
    events[id].queue = q;
    events[id].message = msg;
}
void PortShim_RaiseEvent(OSEvent id) {
    if ((u32)id < OS_NUM_EVENTS && events[id].queue)
        osSendMesg(events[id].queue, events[id].message, OS_MESG_NOBLOCK);
}

void osCreateThread(OSThread *t, OSId id, void (*entry)(void *), void *arg, void *stack, OSPri pri) {
    (void)entry; (void)arg; (void)stack;
    t->priority = pri;
    t->id = id;
}
OSId osGetThreadId(OSThread *t) { return t ? t->id : 0; }
OSPri osGetThreadPri(OSThread *t) { return t ? t->priority : 0; }
void osSetThreadPri(OSThread *t, OSPri p) { if (t) t->priority = p; }
void osStartThread(OSThread *t) { (void)t; }
void osStopThread(OSThread *t) { (void)t; }
void osDestroyThread(OSThread *t) { (void)t; }
void osYieldThread(void) {}
OSIntMask osSetIntMask(OSIntMask m) { (void)m; return OS_IM_ALL; }
u32 osGetIntMask(void) { return OS_IM_ALL; }

OSTime osGetTime(void) {
    uint64_t ns = PortRgds_MonotonicNs();
    /* 46,875,000 ticks/sec = 3/64 tick/ns, without overflowing ns*3. */
    return (ns >> 6) * 3 + ((ns & 63) * 3 >> 6);
}
u32 osGetCount(void) { return (u32)osGetTime(); }
void osSetTime(OSTime t) { (void)t; }
s32 osSetTimer(OSTimer *t, OSTime count, OSTime repeat, OSMesgQueue *q, OSMesg value) {
    (void)t; (void)count; (void)repeat; (void)q; (void)value;
    return 0;
}
s32 osStopTimer(OSTimer *t) { (void)t; return 0; }

/* Shared Linux mappings have no guest TLB or separate RSP cache. */
void osInvalDCache(void *p, s32 n) { (void)p; (void)n; }
void osInvalICache(void *p, s32 n) { (void)p; (void)n; }
void osWritebackDCache(void *p, s32 n) { (void)p; (void)n; }
void osWritebackDCacheAll(void) {}
u32 osVirtualToPhysical(void *p) { return RGDS_PHYSICAL(p); }
void osMapTLBRdb(void) {}
void osUnmapTLBAll(void) {}
s32 osAfterPreNMI(void) { return 0; }
void osInitialize(void) {}
u32 osGetMemSize(void) { return 8u << 20; }

static void *framebuffer;
void osViSwapBuffer(void *buffer) { framebuffer = buffer; }
void *osViGetNextFramebuffer(void) { return framebuffer; }
void *osViGetCurrentFramebuffer(void) { return framebuffer; }
void osViSetEvent(OSMesgQueue *q, OSMesg msg, u32 count) {
    (void)count;
    osSetEventMesg(OS_EVENT_VI, q, msg);
}
void osCreateViManager(OSPri p) { (void)p; }
void osViSetMode(OSViMode *m) { (void)m; }
void osViSetSpecialFeatures(u32 f) { (void)f; }
void osViSetXScale(f32 x) { (void)x; }
void osViSetYScale(f32 y) { (void)y; }
void osViExtendVStart(u32 n) { (void)n; }
void osViBlack(u8 black) { (void)black; }

s32 osContInit(OSMesgQueue *q, u8 *mask, OSContStatus *status) {
    (void)q;
    *mask = 1;
    memset(status, 0, 4 * sizeof(*status));
    status->type = CONT_TYPE_NORMAL;
    return 0;
}
s32 osContStartReadData(OSMesgQueue *q) {
    (void)q;
    PortShim_RaiseEvent(OS_EVENT_SI);
    return 0;
}
void osContGetReadData(OSContPad *pads) {
    static u16 previous_buttons;
    u16 buttons;
    memset(pads, 0, 4 * sizeof(*pads));
    buttons = PortInput_GetPad(&pads->stick_x, &pads->stick_y);
    pads->button = buttons;
    if (buttons != previous_buttons)
        PortRgds_SettingsTrace("N64 pad", buttons,
                               (buttons & RGDS_N64_BUTTON_START) != 0, 0, 0);
    previous_buttons = buttons;
}
s32 osContStartQuery(OSMesgQueue *q) { (void)q; return 0; }
void osContGetQuery(OSContStatus *s) { memset(s, 0, 4 * sizeof(*s)); }
s32 osContSetCh(u8 ch) { (void)ch; return 0; }
s32 osMotorInit(OSMesgQueue *q, OSPfs *p, s32 ch) { (void)q; (void)p; (void)ch; return 1; }
s32 __osMotorAccess(OSPfs *p, s32 flag) { (void)p; (void)flag; return 1; }

void Port3ds_PumpInput(void) {
    osContGetReadData(gPadMgr.pads);
    PadMgr_UpdateInputs(&gPadMgr);
}
void Port3ds_PumpAudio(void) {
    R_AUDIOMGR_ACTIVITY_LEVEL = AUDIOMGR_ACTIVITY_LEVEL_ALL;
    /* Synchronous spec resets still require a matching acknowledgement.
     * Audio_Update is the sole owner of command flushing. */
    if (D_80133418)
        osSendMesg(gAudioCtx.audioResetQueueP, (OSMesg)(uintptr_t)gAudioCtx.specId, OS_MESG_NOBLOCK);
    AudioMgr_HandleRetrace(&sAudioMgr);
}
