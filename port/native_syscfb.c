#include "sys_cfb.h"
#include "native_lowmem.h"

extern void abort(void);
enum { FRAME_BYTES = 320 * 240 * 4 };
uintptr_t sSysCfbFbPtr[2];
uintptr_t sSysCfbEnd;

/* CPU framebuffer effects use two adjacent buffers in the Gfx address window. */
void SysCfb_Init(s32 n64dd) {
    uintptr_t start;
    (void)n64dd;
    if (sSysCfbFbPtr[0]) return;
    start = (uintptr_t)PortRgds_LowAlloc(2 * FRAME_BYTES);
    if (!start) abort();
    sSysCfbFbPtr[0] = start;
    sSysCfbFbPtr[1] = start + FRAME_BYTES;
    sSysCfbEnd = start + 2 * FRAME_BYTES;
}

void SysCfb_Reset(void) {
    if (sSysCfbFbPtr[0]) PortRgds_LowFree((void *)sSysCfbFbPtr[0]);
    sSysCfbFbPtr[0] = sSysCfbFbPtr[1] = sSysCfbEnd = 0;
}

void *SysCfb_GetFbPtr(s32 idx) { return (void *)sSysCfbFbPtr[idx & 1]; }
void *SysCfb_GetFbEnd(void) { return (void *)sSysCfbEnd; }
u32 SysCfb_GetFbSize(void) { return FRAME_BYTES; }
