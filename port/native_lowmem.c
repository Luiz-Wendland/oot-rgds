#define _GNU_SOURCE
#include "native_lowmem.h"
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
static void retire_texture_memory(void *p,size_t bytes){
    if(!bytes)return;
    PortRgds_ForgetTextureRange(p,bytes);
    gfx_texture_cache_invalidate_range(p,(uint32_t)bytes);
}
#endif

#define CAPACITY (64u * 1024u * 1024u)
#define ALIGN 16u
typedef struct Block {
    struct Block *prev, *next;
    size_t size;
    unsigned int used, reserved;
} Block;
_Static_assert(sizeof(Block) % ALIGN == 0, "arena header alignment");
static Block *first;
static size_t aligned(unsigned int n) {
    size_t v = n ? n : 1;
    return (v + ALIGN - 1) & ~(size_t)(ALIGN - 1);
}
int PortRgds_LowInit(void) {
    if (first) return 1;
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
        first = p;
        *first = (Block){.size=CAPACITY-sizeof(Block)};
        return 1;
    }
    return 0;
}
void PortRgds_LowShutdown(void) {
    if (first) munmap(first, CAPACITY);
    first = NULL;
}
static void merge_next(Block *b) {
    Block *n = b->next;
    if (!n || n->used) return;
    b->size += sizeof(Block) + n->size;
    b->next = n->next;
    if (b->next) b->next->prev = b;
}
static void split(Block *b, size_t size) {
    if (b->size - size < sizeof(Block) + ALIGN) return;
    Block *n = (Block *)((unsigned char *)(b+1) + size);
    *n = (Block){.prev=b,.next=b->next,.size=b->size-size-sizeof(Block)};
    if (n->next) n->next->prev = n;
    b->next = n;
    b->size = size;
    merge_next(n);
}
static Block *find(void *p) {
    for (Block *b = first; b; b = b->next)
        if ((void *)(b+1) == p && b->used) return b;
    return NULL;
}
void *PortRgds_LowAlloc(unsigned int n) {
    if (!PortRgds_LowInit()) return NULL;
    size_t size = aligned(n);
    for (Block *b = first; b; b=b->next) {
        if (b->used || b->size < size) continue;
        split(b,size);
        b->used=1;
        return b+1;
    }
    return NULL;
}
void PortRgds_LowFree(void *p) {
    if (!p) return;
    Block *b=find(p);
    if (!b) return;
#ifdef PORT_RGDS_REPACKED_ASSETS
    retire_texture_memory(p,b->size);
#endif
    b->used=0;
    merge_next(b);
    if (b->prev && !b->prev->used) merge_next(b->prev);
}
void *PortRgds_LowRealloc(void *p, unsigned int n) {
    if (!p) return PortRgds_LowAlloc(n);
    Block *b=find(p);
    if (!b) return NULL;
    size_t size=aligned(n);
    if (size<=b->size) {
#ifdef PORT_RGDS_REPACKED_ASSETS
        retire_texture_memory((unsigned char*)p+size,b->size-size);
#endif
        split(b,size); return p;
    }
    if (b->next && !b->next->used && b->size+sizeof(Block)+b->next->size>=size) {
        merge_next(b); split(b,size); return p;
    }
    void *q=PortRgds_LowAlloc(n);
    if (!q) return NULL;
#ifdef PORT_RGDS_REPACKED_ASSETS
    PortRgds_TrackTextureCopy(q,p,b->size);
#endif
    memcpy(q,p,b->size);
    PortRgds_LowFree(p);
    return q;
}
void PortRgds_LowStats(unsigned int *largest, unsigned int *available, unsigned int *allocated) {
    size_t max=0, freebytes=0, used=0;
    for (Block *b=first;b;b=b->next) {
        if (b->used) used+=b->size;
        else { freebytes+=b->size; if (b->size>max) max=b->size; }
    }
    if (largest) *largest=(unsigned int)max;
    if (available) *available=(unsigned int)freebytes;
    if (allocated) *allocated=(unsigned int)used;
}
