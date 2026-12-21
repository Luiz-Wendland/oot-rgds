/* Audio loading policy extracted from src/audio/internal/load.c.
 * Native PI is synchronous: admissions are proven before state changes. */
#include "alignment.h"
#include "array_count.h"
#include "ultra64.h"
#include "audio.h"
#include "font64_cache.h"
#include "native_audio.h"

extern DmaHandler sDmaHandler;

void rgds_audio_mix_player(SequencePlayer *p) {
    extern f32 PortRgds_AudioChannelGain(s32 isSfx);
    f32 gain = 1.0f, volume;
    s32 i;
    if (p->fadeTimer) {
        p->fadeVolume += p->fadeVelocity;
        if (p->fadeVolume > 1.0f) p->fadeVolume = 1.0f;
        if (p->fadeVolume < 0.0f) p->fadeVolume = 0.0f;
        p->recalculateVolume = true;
        if (!--p->fadeTimer && p->state == 2) {
            AudioSeq_SequencePlayerDisable(p);
            return;
        }
    }
    for (i = 0; i < 4; i++) {
        if (p == &gAudioCtx.seqPlayers[i]) {
            gain = PortRgds_AudioChannelGain(i == 2);
            break;
        }
    }
    volume = p->fadeVolume * p->fadeVolumeScale * gain;
    if (volume != p->appliedFadeVolume) p->recalculateVolume = true;
    if (p->recalculateVolume) p->appliedFadeVolume = volume;
    for (i = 0; i < 16; i++) {
        if (p->channels[i]->enabled == 1)
            Audio_SequenceChannelProcessSound(p->channels[i], p->recalculateVolume, p->applyBend);
    }
    p->recalculateVolume = false;
}

/* Sequence envelopes are big endian. Soundfont envelopes are already native.
 * Resolve aliases before measuring the remaining span in the sequence. */
static u32 sequence_bytes(const EnvelopePoint *env) {
    AudioTable *table = gAudioCtx.sequenceTable;
    s32 i;
    if (!table || table->header.numEntries <= 0) return 0;
    for (i = 0; i < 4 && i < gAudioCtx.audioBufferParameters.numSequencePlayers; i++) {
        SequencePlayer *p = &gAudioCtx.seqPlayers[i];
        AudioTableEntry *entry;
        uintptr_t offset;
        if (!p->seqData || p->seqId >= table->header.numEntries) continue;
        entry = &table->entries[p->seqId];
        if (!entry->size) {
            if (entry->romAddr >= (u32)table->header.numEntries) continue;
            entry = &table->entries[entry->romAddr];
        }
        if ((uintptr_t)env < (uintptr_t)p->seqData) continue;
        offset = (uintptr_t)env - (uintptr_t)p->seqData;
        if (offset < entry->size) return entry->size - offset;
    }
    return 0;
}

f32 rgds_audio_envelope(AdsrState *a) {
    u8 state = a->action.s.state;
    EnvelopePoint *base = a->envelope, point;
    u32 bytes, hops;
    u8 index;
    if ((state != ADSR_STATE_INITIAL && state != ADSR_STATE_START_LOOP && state != ADSR_STATE_LOOP) ||
        (state == ADSR_STATE_INITIAL && a->action.s.hang)) return Audio_AdsrUpdate(a);
    bytes = sequence_bytes(base);
    if (!bytes) return Audio_AdsrUpdate(a);
    index = state == ADSR_STATE_LOOP ? a->envIndex : 0;
    /* Follow jumps in guest storage, then let the original ADSR state machine
     * consume one native point. A byte index has only 256 possible targets. */
    for (hops = 0; hops < 256 && index < bytes / sizeof(point); hops++) {
        const u8 *raw = (const u8 *)base + index * sizeof(point);
        f32 value;
        point.delay = (s16)(raw[0] * 256 + raw[1]);
        point.arg = (s16)(raw[2] * 256 + raw[3]);
        if (point.delay == ADSR_GOTO) {
            index = (u8)point.arg;
            continue;
        }
        a->envIndex = 0;
        a->envelope = &point;
        value = Audio_AdsrUpdate(a);
        a->envelope = base;
        a->envIndex += index;
        return value;
    }
    a->action.s.state = ADSR_STATE_DISABLED;
    return 0.0f;
}

void* rgds_audio_dma_sample_data(u32 devAddr, u32 size, s32 arg2, u8* dmaIndexRef, s32 medium) {
    SampleDma* dma;
    s32 hasDma = false;
    u32 dmaDevAddr;
    u32 dmaIndex = 0;
    u32 transfer;
    s32 bufferPos;
    u32 i;
    s32 dmaSaturated = gAudioCtx.curAudioFrameDmaCount < 0 ||
        gAudioCtx.curAudioFrameDmaCount >= ARRAY_COUNT(gAudioCtx.curAudioFrameDmaIoMsgBuf) ||
        gAudioCtx.curAudioFrameDmaCount >= ARRAY_COUNT(gAudioCtx.curAudioFrameDmaMsgBuf);
    if (!size || !dmaIndexRef || !gAudioCtx.sampleDmas || !gAudioCtx.sampleDmaCount ||
        gAudioCtx.sampleDmaListSize1 > gAudioCtx.sampleDmaCount) return NULL;

    if (arg2 != 0 || *dmaIndexRef >= gAudioCtx.sampleDmaListSize1) {
        for (i = gAudioCtx.sampleDmaListSize1; i < gAudioCtx.sampleDmaCount; i++) {
            dma = &gAudioCtx.sampleDmas[i];
            bufferPos = devAddr - dma->devAddr;
            /* sizeUnused is zero until a complete PI transfer fills the slot. */
            if (dma->ramAddr && dma->sizeUnused == dma->size &&
                size <= dma->size && 0 <= bufferPos && (u32)bufferPos <= dma->size - size) {
                if (dma->ttl == 0 && gAudioCtx.sampleDmaReuseQueue2RdPos != gAudioCtx.sampleDmaReuseQueue2WrPos) {
                    if (dma->reuseIndex != gAudioCtx.sampleDmaReuseQueue2RdPos) {
                        gAudioCtx.sampleDmaReuseQueue2[dma->reuseIndex] =
                            gAudioCtx.sampleDmaReuseQueue2[gAudioCtx.sampleDmaReuseQueue2RdPos];
                        gAudioCtx.sampleDmas[gAudioCtx.sampleDmaReuseQueue2[gAudioCtx.sampleDmaReuseQueue2RdPos]]
                            .reuseIndex = dma->reuseIndex;
                    }
                    gAudioCtx.sampleDmaReuseQueue2RdPos++;
                }
                dma->ttl = 32;
                *dmaIndexRef = (u8)i;
                return &dma->ramAddr[devAddr - dma->devAddr];
            }
        }

        if (gAudioCtx.sampleDmaReuseQueue2RdPos != gAudioCtx.sampleDmaReuseQueue2WrPos && arg2 != 0) {
            dmaIndex = gAudioCtx.sampleDmaReuseQueue2[gAudioCtx.sampleDmaReuseQueue2RdPos];
            if (dmaSaturated) return NULL;
            if (dmaIndex < gAudioCtx.sampleDmaListSize1 || dmaIndex >= gAudioCtx.sampleDmaCount)
                PortRgds_AudioDmaFault("SUPERDMA", devAddr, size, "invalid long-lived DMA index");
            dma = gAudioCtx.sampleDmas + dmaIndex;
            if (size > dma->size || (devAddr & 15u) > dma->size - size) return NULL;
            gAudioCtx.sampleDmaReuseQueue2RdPos++;
            hasDma = true;
        }
        if (arg2 == 0 && !hasDma) goto search_short_lived;
    } else {
    search_short_lived:
        if (!gAudioCtx.sampleDmaListSize1) goto allocate_dma;
        dma = gAudioCtx.sampleDmas + (*dmaIndexRef < gAudioCtx.sampleDmaListSize1 ? *dmaIndexRef : 0);
        i = 0;
    again:
        bufferPos = devAddr - dma->devAddr;
        if (dma->ramAddr && dma->sizeUnused == dma->size &&
            size <= dma->size && 0 <= bufferPos && (u32)bufferPos <= dma->size - size) {
            if (dma->ttl == 0) {
                if (dma->reuseIndex != gAudioCtx.sampleDmaReuseQueue1RdPos) {
                    gAudioCtx.sampleDmaReuseQueue1[dma->reuseIndex] =
                        gAudioCtx.sampleDmaReuseQueue1[gAudioCtx.sampleDmaReuseQueue1RdPos];
                    gAudioCtx.sampleDmas[gAudioCtx.sampleDmaReuseQueue1[gAudioCtx.sampleDmaReuseQueue1RdPos]]
                        .reuseIndex = dma->reuseIndex;
                }
                gAudioCtx.sampleDmaReuseQueue1RdPos++;
            }
            dma->ttl = 2;
            return dma->ramAddr + (devAddr - dma->devAddr);
        }
        dma = gAudioCtx.sampleDmas + i++;
        if (i <= gAudioCtx.sampleDmaListSize1) goto again;
    }

allocate_dma:
    if (!hasDma && dmaSaturated) return NULL;
    if (!hasDma) {
        if (gAudioCtx.sampleDmaReuseQueue1RdPos == gAudioCtx.sampleDmaReuseQueue1WrPos) return NULL;
        dmaIndex = gAudioCtx.sampleDmaReuseQueue1[gAudioCtx.sampleDmaReuseQueue1RdPos];
        if (dmaIndex >= gAudioCtx.sampleDmaListSize1)
            PortRgds_AudioDmaFault("SUPERDMA", devAddr, size, "invalid short-lived DMA index");
        dma = gAudioCtx.sampleDmas + dmaIndex;
        if (size > dma->size || (devAddr & 15u) > dma->size - size) return NULL;
        gAudioCtx.sampleDmaReuseQueue1RdPos++;
        hasDma = true;
    }

    transfer = dma->size;
    dmaDevAddr = devAddr & ~0xF;
    dma->ttl = 3;
    dma->devAddr = dmaDevAddr;
    dma->sizeUnused = transfer;
    rgds_audio_dma(&gAudioCtx.curAudioFrameDmaIoMsgBuf[gAudioCtx.curAudioFrameDmaCount], OS_MESG_PRI_NORMAL, OS_READ,
                   dmaDevAddr, dma->ramAddr, transfer, &gAudioCtx.curAudioFrameDmaQueue, medium, "SUPERDMA");
    gAudioCtx.curAudioFrameDmaCount++; /* accepted PI request owns exactly one completion */
    *dmaIndexRef = dmaIndex;
    return (devAddr - dmaDevAddr) + dma->ramAddr;
}

s32 rgds_audio_dma(OSIoMesg* mesg, u32 priority, s32 direction, u32 devAddr, void* ramAddr, u32 size,
                   OSMesgQueue* reqQueue, s32 medium, const char* dmaFuncType) {
    OSPiHandle* handle = gAudioCtx.cartHandle;
    /* The PI shim is synchronous. A rejected request must never create a
     * phantom completion or leave the donor waiting for nonexistent bytes. */
    if (medium != MEDIUM_CART || direction != OS_READ || !handle || !mesg ||
        !reqQueue || !reqQueue->msg || reqQueue->msgCount <= 0 ||
        reqQueue->validCount < 0 || reqQueue->validCount >= reqQueue->msgCount ||
        !ramAddr || !size || size > 0xfffffff0u || !sDmaHandler)
        PortRgds_AudioDmaFault(dmaFuncType, devAddr, size, "invalid or saturated PI request");

    if ((size % 0x10) != 0) size = ALIGN16(size);
    if (size > 0xffffffffu - devAddr)
        PortRgds_AudioDmaFault(dmaFuncType, devAddr, size, "cartridge address overflow");

    mesg->hdr.pri = priority;
    mesg->hdr.retQueue = reqQueue;
    mesg->dramAddr = ramAddr;
    mesg->devAddr = devAddr;
    mesg->size = size;
    handle->transferInfo.cmdType = 2;
    if (sDmaHandler(handle, mesg, direction) != 0)
        PortRgds_AudioDmaFault(dmaFuncType, devAddr, size, "PI request rejected");
    return 0;
}

void rgds_audio_sync_dma(u32 devAddr, u8* ramAddr, u32 size, s32 medium) {
    OSMesgQueue* msgQueue = &gAudioCtx.syncDmaQueue;
    OSIoMesg* ioMesg = &gAudioCtx.syncDmaIoMesg;
    size = ALIGN16(size);
    Audio_InvalDCache(ramAddr, size);
    while (size >= 0x400) {
        rgds_audio_dma(ioMesg, OS_MESG_PRI_HIGH, OS_READ, devAddr, ramAddr, 0x400, msgQueue, medium, "FastCopy");
        if (osRecvMesg(msgQueue, NULL, OS_MESG_BLOCK) != 0)
            PortRgds_AudioDmaFault("FastCopy", devAddr, size, "missing synchronous PI completion");
        size -= 0x400;
        devAddr += 0x400;
        ramAddr += 0x400;
    }
    if (size != 0) {
        rgds_audio_dma(ioMesg, OS_MESG_PRI_HIGH, OS_READ, devAddr, ramAddr, size, msgQueue, medium, "FastCopy");
        if (osRecvMesg(msgQueue, NULL, OS_MESG_BLOCK) != 0)
            PortRgds_AudioDmaFault("FastCopy", devAddr, size, "missing synchronous PI completion");
    }
}

void rgds_audio_table_init(AudioTable* table, u32 romAddr, u16 unkMediumParam) {
    s32 i;
    /* A full AudioLoad_Init may occur again; never rebase static offsets
     * twice. The pinned retail base cannot change during one process. */
    if (!table || table->header.numEntries <= 0)
        font64_fatal(0, "invalid native audio table header");
    if (table->header.romAddr) {
        if (table->header.romAddr != romAddr)
            font64_fatal(0, "audio table ROM base changed after initialization");
        table->header.unkMediumParam = unkMediumParam;
        return;
    }
    for (i = 0; i < table->header.numEntries; i++) {
        AudioTableEntry* entry = &table->entries[i];
        if (!entry->size) {
            if (entry->romAddr >= (u32)table->header.numEntries ||
                !table->entries[entry->romAddr].size)
                font64_fatal(i, "invalid native audio table alias");
        } else if (entry->medium == MEDIUM_CART &&
                   (entry->romAddr > 0xffffffffu - romAddr ||
                    entry->size > 0xffffffffu - romAddr - entry->romAddr)) {
            font64_fatal(i, "native audio ROM range overflow");
        }
    }
    table->header.unkMediumParam = unkMediumParam;
    table->header.romAddr = romAddr;
    for (i = 0; i < table->header.numEntries; i++) {
        if (table->entries[i].size != 0 && table->entries[i].medium == MEDIUM_CART)
            table->entries[i].romAddr += romAddr;
    }
}

u32 rgds_audio_alloc_size(s32 tableType, u32 id, u32 size) {
    u32 allocSize = tableType == FONT_TABLE ? font64_cache_size(size) : size;
    if (!allocSize) font64_fatal(id, "invalid audio cache allocation size");
    return allocSize;
}

void rgds_audio_async_fail(OSMesgQueue* retQueue) {
    if (osSendMesg(retQueue, (OSMesg)(uintptr_t)0xFFFFFFFFu, OS_MESG_NOBLOCK) != 0)
        PortRgds_AudioDmaFault("LOADFAIL", 0, 0, "async result queue full");
}

/* AudioCmd carries either a pointer or a 32-bit scalar. Scalar callers
 * pass a 4-byte value; never dereference it as a void** on LP64.
 * opArgs holds a big-endian packed command word in memory. */
void rgds_audio_queue_cmd(AudioCmd *cmd, u8 *writePos, u8 *readPos,
                          u32 opArgs, const void *data, s32 scalar) {
    opArgs = __builtin_bswap32(opArgs);
    cmd->opArgs = opArgs;
    if (scalar) {
        cmd->data = NULL;
        __builtin_memcpy(&cmd->asUInt, data, sizeof(cmd->asUInt));
    } else {
        __builtin_memcpy(&cmd->data, data, sizeof(cmd->data));
    }
    (*writePos)++;
    if (*writePos == *readPos) (*writePos)--;
}

/* Native audio-thread transport. The donor's src/audio/internal/thread.c
 * stays pristine: port/native_audio_thread.h is force-included there,
 * demotes its packers to weak symbols and routes receives through
 * rgds_audio_recv_mesg below. Prototypes mirror the donor definitions. */
void AudioThread_QueueCmd(u32 opArgs, void **data);
void AudioThread_QueueCmdF32(u32 opArgs, f32 data);
void AudioThread_QueueCmdS32(u32 opArgs, s32 data);
void AudioThread_QueueCmdS8(u32 opArgs, s8 data);
void AudioThread_QueueCmdU16(u32 opArgs, u16 data);

/* The guest AudioCmd packs a 32-bit payload where the donor API hands a
 * pointer-sized slot. Scalar callers pass a 4-byte value; never copy it
 * as a void** on LP64. Ring admission stays the donor's. */
static void rgds_audio_queue_cmd_slot(u32 opArgs, const void *data, s32 scalar) {
    rgds_audio_queue_cmd(&gAudioCtx.threadCmdBuf[gAudioCtx.threadCmdWritePos & 0xFF],
                         &gAudioCtx.threadCmdWritePos, &gAudioCtx.threadCmdReadPos,
                         opArgs, data, scalar);
}

void AudioThread_QueueCmd(u32 opArgs, void **data) {
    rgds_audio_queue_cmd_slot(opArgs, data, 0);
}

void AudioThread_QueueCmdF32(u32 opArgs, f32 data) {
    rgds_audio_queue_cmd_slot(opArgs, &data, 1);
}

void AudioThread_QueueCmdS32(u32 opArgs, s32 data) {
    rgds_audio_queue_cmd_slot(opArgs, &data, 1);
}

void AudioThread_QueueCmdS8(u32 opArgs, s8 data) {
    /* asSbyte reads the union's first byte: the little-endian low byte,
     * not the guest's big-endian << 0x18 placement. */
    u32 uData = (u8)data;
    rgds_audio_queue_cmd_slot(opArgs, &uData, 1);
}

void AudioThread_QueueCmdU16(u32 opArgs, u16 data) {
    /* asUShort reads the union's first two bytes. */
    u32 uData = data;
    rgds_audio_queue_cmd_slot(opArgs, &uData, 1);
}

/* The pristine donor receives into both 32-bit guest scalars and native
 * OSMesg objects. Receive into a temporary and copy the destination width.
 * A blocking frame drain with no completion left means an accepted PI
 * request never completed: fault instead of waiting. */
s32 rgds_audio_recv_mesg(OSMesgQueue *queue, OSMesg *msg, s32 flags, size_t size) {
    static u32 frame;
    static s32 drained;
    static s32 haveFrame;
    s32 frameQueue = queue == &gAudioCtx.curAudioFrameDmaQueue;
    OSMesg value;
    s32 ret;
    if (frameQueue && (!haveFrame || frame != gAudioCtx.totalTaskCount)) {
        frame = gAudioCtx.totalTaskCount;
        drained = 0;
        haveFrame = 1;
    }
    if (msg && size != sizeof(u32) && size != sizeof(OSMesg))
        PortRgds_AudioDmaFault("RECV", 0, 0, "unknown audio receive destination size");
    ret = osRecvMesg(queue, &value, flags);
    if (ret != 0) {
        if (frameQueue && flags == OS_MESG_BLOCK) {
            s32 missing = gAudioCtx.curAudioFrameDmaCount - drained;
            PortRgds_AudioDmaFault("FRAME", 0, missing > 0 ? (u32)missing : 0,
                                   "missing frame PI completions");
        }
        return ret;
    }
    if (frameQueue && flags == OS_MESG_NOBLOCK) drained++;
    if (msg) {
        if (size == sizeof(u32)) {
            u32 payload = (u32)(uintptr_t)value;
            __builtin_memcpy(msg, &payload, sizeof(payload));
        } else {
            __builtin_memcpy(msg, &value, sizeof(value));
        }
    }
    return 0;
}
