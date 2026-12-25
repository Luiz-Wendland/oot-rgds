/* Force-include only for the pristine audio thread translation unit. */
#ifndef RGDS_NATIVE_AUDIO_THREAD_H
#define RGDS_NATIVE_AUDIO_THREAD_H
#ifdef PORT_RGDS_NATIVE
#include "ultra64.h"

#pragma weak AudioThread_QueueCmd
#pragma weak AudioThread_QueueCmdF32
#pragma weak AudioThread_QueueCmdS32
#pragma weak AudioThread_QueueCmdS8
#pragma weak AudioThread_QueueCmdU16

s32 rgds_audio_recv_mesg(OSMesgQueue *queue, OSMesg *msg, s32 flags, size_t size);

/* Type-1 object size respects a scalar subobject, including one followed
 * by another member. Unknown size is rejected by the implementation:
 * guessing pointer width could overwrite an adjacent guest scalar. */
#define osRecvMesg(queue, msg, flags) \
    rgds_audio_recv_mesg((queue), (msg), (flags), __builtin_object_size((msg), 1))
#endif
#endif
