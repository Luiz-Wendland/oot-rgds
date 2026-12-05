#ifndef RGDS_NATIVE_LOWMEM_H
#define RGDS_NATIVE_LOWMEM_H
/* Game-thread only. All allocations fit the native Gfx/Acmd address window.
 * Renderer/SDL/host allocations continue using libc normally. */
int PortRgds_LowInit(void);
void PortRgds_LowShutdown(void);
void *PortRgds_LowAlloc(unsigned int size);
void *PortRgds_LowRealloc(void *ptr, unsigned int size);
void PortRgds_LowFree(void *ptr);
void PortRgds_LowStats(unsigned int *largest, unsigned int *available, unsigned int *allocated);
#endif
