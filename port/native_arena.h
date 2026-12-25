#ifndef RGDS_NATIVE_ARENA_H
#define RGDS_NATIVE_ARENA_H
#include <stddef.h>
#include <stdint.h>

#define RGDS_ARENA_ALIGN 16u
struct RgdsArenaBlock;
/* The arena borrows aligned storage for its lifetime. No system calls,
 * GL, game globals or heap allocations: block metadata is in that storage.
 * Hooks belong to the adapter and run before the corresponding memory
 * is recycled or copied. NULL hooks are valid. One owner thread only. */
struct RgdsArenaHooks {
    void (*retire)(void *ctx,void *p,size_t bytes);
    void (*track_copy)(void *ctx,void *dst,const void *src,size_t bytes);
    void *ctx;
};
struct RgdsArena {
    struct RgdsArenaBlock *first;
    size_t capacity;
    struct RgdsArenaHooks hooks;
};
int rgds_arena_init(struct RgdsArena *a,void *storage,size_t capacity,
                    const struct RgdsArenaHooks *hooks);
/* Does not release or clear storage; the adapter owns the mapping. */
void rgds_arena_reset(struct RgdsArena *a);
void *rgds_arena_alloc(struct RgdsArena *a,unsigned int bytes);
void *rgds_arena_realloc(struct RgdsArena *a,void *p,unsigned int bytes);
void rgds_arena_free(struct RgdsArena *a,void *p);
void rgds_arena_stats(const struct RgdsArena *a,unsigned int *largest,
                     unsigned int *available,unsigned int *allocated);
#endif
