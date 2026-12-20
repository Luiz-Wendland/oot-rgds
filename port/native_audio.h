#ifndef RGDS_NATIVE_AUDIO_H
#define RGDS_NATIVE_AUDIO_H
#include "audio.h"
void *rgds_audio_dma_sample_data(u32 devAddr, u32 size, s32 arg2, u8 *dmaIndexRef, s32 medium);
s32 rgds_audio_dma(OSIoMesg *mesg, u32 priority, s32 direction, u32 devAddr, void *ramAddr,
    u32 size, OSMesgQueue *reqQueue, s32 medium, const char *dmaFuncType);
void rgds_audio_sync_dma(u32 devAddr, u8 *ramAddr, u32 size, s32 medium);
void rgds_audio_table_init(AudioTable *table, u32 romAddr, u16 unkMediumParam);
u32 rgds_audio_alloc_size(s32 tableType, u32 id, u32 size);
void rgds_audio_async_fail(OSMesgQueue *retQueue);
#endif
