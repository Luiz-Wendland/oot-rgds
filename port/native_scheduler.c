#include "ultra64.h"
#include "sched.h"

extern void PortGfx_RunTask(OSTask *);
extern void Port3ds_AudioTaskRun(void *);

void Sched_Init(Scheduler *sc, void *stack, OSPri priority, u8 mode,
                UNK_TYPE arg, IrqMgr *irq) {
    (void)stack; (void)priority; (void)mode; (void)arg; (void)irq;
    osCreateMesgQueue(&sc->cmdQueue, sc->cmdMsgBuf, 8);
    osCreateMesgQueue(&sc->interruptQueue, sc->interruptMsgBuf, 8);
}

/* Submit the actual LP64 task, then acknowledge it in FIFO order. The
 * worker's audio completion barrier is separate from this notification. */
void Sched_Notify(Scheduler *sc) {
    OSMesg message;
    while (!osRecvMesg(&sc->cmdQueue, &message, OS_MESG_NOBLOCK)) {
        OSScTask *task = (OSScTask *)message;
        if (!task) continue;
        switch (task->list.t.type) {
            case M_GFXTASK:
                PortGfx_RunTask(&task->list);
                if (task->framebuffer && (task->flags & OS_SC_SWAPBUFFER))
                    osViSwapBuffer(task->framebuffer->swapBuffer);
                break;
            case M_AUDTASK:
                Port3ds_AudioTaskRun(&task->list);
                break;
        }
        if (task->msgQueue)
            osSendMesg(task->msgQueue, task->msg, OS_MESG_NOBLOCK);
    }
}

void Sched_FlushTaskQueue(void) {}
