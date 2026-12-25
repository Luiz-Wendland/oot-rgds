#include "native_arena.h"
#include <limits.h>
#include <string.h>

#define ALIGN RGDS_ARENA_ALIGN
typedef struct RgdsArenaBlock {
    struct RgdsArenaBlock *prev,*next;
    size_t size;
    unsigned int used,reserved;
} Block;
_Static_assert(sizeof(Block) % ALIGN == 0,"arena header alignment");
/* The header and split threshold are unchanged for the native LP64 ABI. */
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(Block)==32,"native arena header size");
#endif
static size_t aligned(unsigned int n){
    size_t v=n?n:1;
    if(v>SIZE_MAX-(ALIGN-1))return 0;
    return (v+ALIGN-1)&~(size_t)(ALIGN-1);
}
int rgds_arena_init(struct RgdsArena *a,void *storage,size_t capacity,
                    const struct RgdsArenaHooks *hooks){
    if(!a||a->first||!storage||((uintptr_t)storage&(ALIGN-1))||
       capacity<sizeof(Block)+ALIGN||capacity>UINT_MAX||capacity%ALIGN||
       (uintptr_t)storage>UINTPTR_MAX-capacity)return 0;
    struct RgdsArenaHooks selected=hooks?*hooks:(struct RgdsArenaHooks){0};
    a->first=storage;a->capacity=capacity;a->hooks=selected;
    *a->first=(Block){.size=capacity-sizeof(Block)};
    return 1;
}
void rgds_arena_reset(struct RgdsArena *a){*a=(struct RgdsArena){0};}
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
static Block *find(const struct RgdsArena *a,void *p) {
    for (Block *b = a->first; b; b = b->next)
        if ((void *)(b+1) == p && b->used) return b;
    return NULL;
}
void *rgds_arena_alloc(struct RgdsArena *a,unsigned int n) {
    if (!a->first) return NULL;
    size_t size = aligned(n);
    if (!size) return NULL;
    for (Block *b = a->first; b; b=b->next) {
        if (b->used || b->size < size) continue;
        split(b,size);
        b->used=1;
        return b+1;
    }
    return NULL;
}
void rgds_arena_free(struct RgdsArena *a,void *p) {
    if (!p) return;
    Block *b=find(a,p);
    if (!b) return;
    if (a->hooks.retire) a->hooks.retire(a->hooks.ctx,p,b->size);
    b->used=0;
    merge_next(b);
    if (b->prev && !b->prev->used) merge_next(b->prev);
}
void *rgds_arena_realloc(struct RgdsArena *a,void *p,unsigned int n) {
    if (!p) return rgds_arena_alloc(a,n);
    Block *b=find(a,p);
    if (!b) return NULL;
    size_t size=aligned(n);
    if (!size) return NULL;
    if (size<=b->size) {
        if (a->hooks.retire && b->size>size)
            a->hooks.retire(a->hooks.ctx,(unsigned char*)p+size,b->size-size);
        split(b,size); return p;
    }
    if (b->next && !b->next->used && b->size+sizeof(Block)+b->next->size>=size) {
        merge_next(b); split(b,size); return p;
    }
    void *q=rgds_arena_alloc(a,n);
    if (!q) return NULL;
    if (a->hooks.track_copy) a->hooks.track_copy(a->hooks.ctx,q,p,b->size);
    memcpy(q,p,b->size);
    rgds_arena_free(a,p);
    return q;
}
void rgds_arena_stats(const struct RgdsArena *a,unsigned int *largest,unsigned int *available,unsigned int *allocated) {
    size_t max=0, freebytes=0, used=0;
    for (Block *b=a->first;b;b=b->next) {
        if (b->used) used+=b->size;
        else { freebytes+=b->size; if (b->size>max) max=b->size; }
    }
    if (largest) *largest=(unsigned int)max;
    if (available) *available=(unsigned int)freebytes;
    if (allocated) *allocated=(unsigned int)used;
}
