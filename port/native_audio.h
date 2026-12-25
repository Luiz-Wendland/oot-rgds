#ifndef RGDS_NATIVE_AUDIO_H
#define RGDS_NATIVE_AUDIO_H
#include "audio.h"
#include <stdint.h>
void rgds_audio_mix_player(SequencePlayer *player);
f32 rgds_audio_envelope(AdsrState *adsr);
void *rgds_audio_dma_sample_data(u32 devAddr, u32 size, s32 arg2, u8 *dmaIndexRef, s32 medium);
s32 rgds_audio_dma(OSIoMesg *mesg, u32 priority, s32 direction, u32 devAddr, void *ramAddr,
    u32 size, OSMesgQueue *reqQueue, s32 medium, const char *dmaFuncType);
void rgds_audio_sync_dma(u32 devAddr, u8 *ramAddr, u32 size, s32 medium);
void rgds_audio_table_init(AudioTable *table, u32 romAddr, u16 unkMediumParam);
u32 rgds_audio_alloc_size(s32 tableType, u32 id, u32 size);
void rgds_audio_async_fail(OSMesgQueue *retQueue);
void rgds_audio_queue_cmd(AudioCmd *cmd, u8 *writePos, u8 *readPos,
    u32 opArgs, const void *data, s32 scalar);

/* OSMesg is pointer-sized while audio queue payloads are 32-bit scalars. */
static inline u32 rgds_audio_load_message(OSMesg message, u32 *out) {
    u32 payload = (u32)(uintptr_t)message;
    *out = payload & 0xFFFFFFu;
    return payload >> 24;
}
static inline s32 rgds_audio_reset_message(OSMesg message, s32 specId) {
    return (s32)(u32)(uintptr_t)message != specId ? -1 : 1;
}
#endif
