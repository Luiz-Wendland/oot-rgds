#define _GNU_SOURCE
#include "native_lowmem.h"
#include "native_arena.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>
#include <errno.h>
#ifdef PORT_RGDS_REPACKED_ASSETS
#include "native_texture_order.h"
extern void gfx_texture_cache_invalidate_range(const void*,uint32_t);
/* The arena is bounded to 64 MiB; invalidate overlapping uploaded
 * textures as well as the CPU-side u32/u64 byte-order provenance.
 * A freed address can be reused for a different generated texture
 * without going through cartridge DMA. */
static void retire_texture_memory(void *ctx,void *p,size_t bytes){
    (void)ctx;
    if(!bytes)return;
    PortRgds_ForgetTextureRange(p,bytes);
    gfx_texture_cache_invalidate_range(p,(uint32_t)bytes);
}
static void track_texture_copy(void *ctx,void *dst,const void *src,size_t bytes){
    (void)ctx;PortRgds_TrackTextureCopy(dst,src,bytes);
}
static const struct RgdsArenaHooks hooks={retire_texture_memory,track_texture_copy,NULL};
#else
static const struct RgdsArenaHooks hooks={0};
#endif

/* The platform adapter alone owns the low virtual address reservation.
 * Keep the public donor ABI and candidate address window unchanged. */
#define CAPACITY (64u * 1024u * 1024u)
static struct RgdsArena arena;
int PortRgds_LowInit(void) {
    if (arena.first) return 1;
    for (uintptr_t addr = 0x40000000u; addr < 0x60000000u; addr += 0x04000000u) {
        void *base = (void *)addr;
        void *p = MAP_FAILED;
#ifdef MAP_FIXED_NOREPLACE
        p = mmap(base, CAPACITY, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE, -1, 0);
        if (p == MAP_FAILED && errno != EINVAL) continue;
#endif
        if (p == MAP_FAILED)
            p = mmap(base, CAPACITY, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) continue;
        if (p != base) { munmap(p, CAPACITY); continue; }
        if (!rgds_arena_init(&arena,p,CAPACITY,&hooks)) { munmap(p,CAPACITY); return 0; }
        return 1;
    }
    return 0;
}
void PortRgds_LowShutdown(void) {
    if (arena.first) munmap(arena.first,arena.capacity);
    rgds_arena_reset(&arena);
}

void *PortRgds_LowAlloc(unsigned int n){
    if(!PortRgds_LowInit())return NULL;
    return rgds_arena_alloc(&arena,n);
}
void *PortRgds_LowRealloc(void *p,unsigned int n){
    if(!p)return PortRgds_LowAlloc(n);
    return rgds_arena_realloc(&arena,p,n);
}
void PortRgds_LowFree(void *p){rgds_arena_free(&arena,p);}
void PortRgds_LowStats(unsigned int *largest,unsigned int *available,unsigned int *allocated){
    rgds_arena_stats(&arena,largest,available,allocated);
}
