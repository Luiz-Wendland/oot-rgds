/* Freestanding LP64 DMA bridge. Use the game ABI for requests and queues;
 * hosted cartridge, VROM and SRAM modules own storage and relocation. */
#include "ultra64.h"
#include "dma.h"
#include "native_cartridge.h"
#include "native_sram.h"

extern void exit(int);
extern void *memcpy(void *, const void *, size_t);
extern void *memset(void *, int, size_t);
extern void *stderr;
extern int fprintf(void *, const char *, ...);
extern void gfx_texture_cache_invalidate_range(const void *, u32);
extern void PortRgds_ForgetTextureRange(void *, size_t);
extern int PortRgds_CopyMappedVrom(void *, uintptr_t, u32);
static u8 *sRomImage;
static u32 sRomSize;

void PortDma_Init(const char *path) {
    if (!rgds_cartridge_load(path, &sRomImage, &sRomSize)) exit(1);
}
void DmaMgr_Init(void) {}
void DmaMgr_Stop(void) {}

static int queue_ready(const OSMesgQueue *q) {
    return !q || (q->msg && q->validCount >= 0 && q->validCount < q->msgCount);
}

static void ReadRom(void *dst, uintptr_t offset, u32 size) {
    if (!size) return;
    if (!dst || offset > sRomSize || size > sRomSize - offset) {
        fprintf(stderr, "[dma] raw ROM range outside verified file\n");
        exit(1);
    }
    PortRgds_ForgetTextureRange(dst, size);
    memcpy(dst, sRomImage + offset, size);
}

void PortDma_ReadRomRaw(void *dst, u32 offset, u32 size) {
    if (sRomImage) ReadRom(dst, offset, size);
    else if (size) memset(dst, 0, size);
}

static void Dma_Copy(void *ram, uintptr_t vrom, u32 size) {
    int mapped = PortRgds_CopyMappedVrom(ram, vrom, size);
    if (mapped < 0) {
        fprintf(stderr, "[dma] rejected stale/partial/invalid native VROM %08x size %08x\n", (u32)vrom, size);
        exit(1);
    }
    if (!mapped) ReadRom(ram, vrom, size);
    gfx_texture_cache_invalidate_range(ram, size);
}

s32 DmaMgr_DmaRomToRam(uintptr_t rom, void* ram, size_t size) {
    if (!sRomImage || (size && !ram) || rom > sRomSize || size > sRomSize-rom) {
        fprintf(stderr, "[dma] rejected raw cartridge request\n");
        return -1;
    }
    if (size) {
        ReadRom(ram, rom, (u32)size);
        gfx_texture_cache_invalidate_range(ram, (u32)size);
    }
    return 0;
}

static s32 NativeDma_Admit(void* ram, size_t size, OSMesgQueue* queue) {
    if (!sRomImage || size > 0xffffffffu || (size && !ram)) return -1;
    if (!queue_ready(queue)) return -1;
    return 0;
}

s32 DmaMgr_RequestAsync(DmaRequest* req, void* ram, uintptr_t vrom, size_t size,
                        u32 unk, OSMesgQueue* queue, OSMesg msg) {
    if (NativeDma_Admit(ram, size, queue) != 0) return -1;
    if (size) Dma_Copy(ram, vrom, (u32)size);
    if (req) {
        req->vromAddr = vrom;
        req->dramAddr = ram;
        req->size = size;
        req->unk_14 = (s32)unk;
        req->notifyQueue = queue;
        req->notifyMsg = msg;
    }
    /* The native game scheduler is synchronous, but completion delivery
     * still must obey the real queue contract. */
    if (queue && osSendMesg(queue, msg, OS_MESG_NOBLOCK) != 0) return -1;
    return 0;
}

s32 DmaMgr_RequestSync(void* ram, uintptr_t vrom, size_t size) {
    if (NativeDma_Admit(ram, size, NULL) != 0) return -1;
    if (size) Dma_Copy(ram, vrom, (u32)size);
    return 0;
}

s32 DmaMgr_AudioDmaHandler(OSPiHandle *handle, OSIoMesg *mb, s32 direction) {
    (void)handle;
    (void)direction;
    if (!mb || !mb->size || NativeDma_Admit(mb->dramAddr, mb->size, mb->hdr.retQueue)) return -1;
    Dma_Copy(mb->dramAddr, (uintptr_t)mb->devAddr, mb->size);
    if (mb->hdr.retQueue && osSendMesg(mb->hdr.retQueue, NULL, OS_MESG_NOBLOCK)) return -1;
    return 0;
}

s32 PortSram_Dma(OSIoMesg *mb, s32 direction) {
    u32 offset;
    if (!mb || !queue_ready(mb->hdr.retQueue)) return -1;
    offset = (u32)mb->devAddr - 0x08000000u;
    if (!rgds_sram_transfer(offset, mb->dramAddr, mb->size, direction == OS_WRITE)) exit(1);
    if (mb->hdr.retQueue && osSendMesg(mb->hdr.retQueue, NULL, OS_MESG_NOBLOCK)) return -1;
    return 0;
}
