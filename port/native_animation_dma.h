#ifndef RGDS_ANIMATION_DMA_H
#define RGDS_ANIMATION_DMA_H
#include "animation.h"
#include "dma.h"
#include "segment_symbols.h"
#include <string.h>

extern const void *PortRgds_MappedFileBase(uintptr_t, u32);
extern void PortRgds_SceneFault(const char *, uintptr_t, uintptr_t) __attribute__((noreturn));

/* Animation headers already contain relocated LP64 pointers. Validate the
 * complete animation, not just the requested pose, before touching output. */
static inline void rgds_frame_dma(const LinkAnimationHeader *anim, s32 frameIndex, s32 limbs,
                                  Vec3s *dest, OSMesgQueue *queue) {
    uintptr_t start = (uintptr_t)_link_animetionSegmentRomStart;
    uintptr_t end = (uintptr_t)_link_animetionSegmentRomEnd;
    uintptr_t base, data, span, stride, length;
    if (!anim || !dest || limbs < 1 || limbs > 255 || frameIndex < 0 ||
        frameIndex >= anim->common.frameCount || end <= start || end - start > 0x10000000u)
        PortRgds_SceneFault("invalid Link animation frame", frameIndex, limbs);
    stride = sizeof(*dest) * limbs + 2;
    length = stride * anim->common.frameCount;
    span = end - start;
    base = (uintptr_t)PortRgds_MappedFileBase(start, (u32)span);
    data = (uintptr_t)anim->segment;
    if (!base || (data & 1) || length > span || data < base || data - base > span - length)
        PortRgds_SceneFault("Link animation data outside linked bank", data, length);
    memcpy(dest, (const void *)(data + stride * frameIndex), stride);
    if (osSendMesg(queue, NULL, OS_MESG_NOBLOCK))
        PortRgds_SceneFault("Link animation completion queue", data, frameIndex);
}
/* Sole async request in z_skelanime: use the original header and index
 * before LINK_ANIMATION_OFFSET masks off the high pointer bits. */
#undef DMA_REQUEST_ASYNC
#define DMA_REQUEST_ASYNC(req,ram,vrom,size,unk,q,msg,file,line) \
    rgds_frame_dma(linkAnimHeader,frame,limbCount,(ram),(q))
#endif
