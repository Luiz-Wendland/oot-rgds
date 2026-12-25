#ifndef BUFFERS_H
#define BUFFERS_H

#include "gfx.h"
#include "ultra64.h"

/* Engine-visible storage, including the larger LP64 soundfont reserve.
 * All consumers (notably session_init and load) use sizeof(gAudioHeap). */
extern u8 gAudioHeap[2 * 1024 * 1024];
extern u16 gZBuffer[SCREEN_HEIGHT][SCREEN_WIDTH];
/* FID-16 (E): pause/transition RGBA5551 capture image (320x240, 153600 B).
 * Kept separate from gZBuffer so captured colors cannot poison CPU depth reads. */
extern u16 gPauseBgFrameBuffer[SCREEN_HEIGHT][SCREEN_WIDTH];
extern GfxPool gGfxPools[2];
extern u64 gGfxSPTaskOutputBuffer[0x3000];
extern u64 gGfxSPTaskYieldBuffer[OS_YIELD_DATA_SIZE / sizeof(u64)];
extern u64 gGfxSPTaskStack[SP_DRAM_STACK_SIZE64];

#endif
