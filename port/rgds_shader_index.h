#ifndef RGDS_SHADER_INDEX_H
#define RGDS_SHADER_INDEX_H
#include <stdint.h>

#define RGDS_SHADER_INDEX_LIMIT 1024u
#define RGDS_SHADER_INDEX_BUCKETS 2048u
_Static_assert((RGDS_SHADER_INDEX_BUCKETS&(RGDS_SHADER_INDEX_BUCKETS-1u))==0,
               "power-of-two shader table");
_Static_assert(RGDS_SHADER_INDEX_LIMIT*2u<=RGDS_SHADER_INDEX_BUCKETS,
               "shader index load at most one half");

/* Append-only program pool. Zero slot means empty; stored index is
 * program index+1. Store and compare the entire 96-bit logical key:
 * hashes never establish identity. No allocation or eviction, including
 * on collisions. Clear the table on context destruction/recreation. */
struct RgdsShaderIndexEntry {uint64_t key;uint32_t flags;uint16_t slot;};
struct RgdsShaderIndex {
    struct RgdsShaderIndexEntry buckets[RGDS_SHADER_INDEX_BUCKETS];
    unsigned count;
};
static inline unsigned rgds_shader_bucket(uint64_t key,uint32_t flags){
    uint64_t x=key^((uint64_t)flags*UINT64_C(0x9e3779b97f4a7c15));
    x=(x^(x>>30))*UINT64_C(0xbf58476d1ce4e5b9);
    x=(x^(x>>27))*UINT64_C(0x94d049bb133111eb);
    return (unsigned)(x^(x>>31))&(RGDS_SHADER_INDEX_BUCKETS-1u);
}
static inline unsigned rgds_shader_index_find(const struct RgdsShaderIndex *t,
    uint64_t key,uint32_t flags,unsigned *probes){
    unsigned at=rgds_shader_bucket(key,flags);
    for(unsigned i=0;i<RGDS_SHADER_INDEX_BUCKETS;i++){
        const struct RgdsShaderIndexEntry *e=&t->buckets[at];
        if(probes)(*probes)++;
        if(!e->slot)return 0;
        if(e->key==key&&e->flags==flags)return e->slot;
        at=(at+1u)&(RGDS_SHADER_INDEX_BUCKETS-1u);
    }
    return 0;
}
/* Only publish a successfully linked program. Require consecutive slots
 * so a duplicate or invalid insertion cannot change pool ownership. */
static inline int rgds_shader_index_add(struct RgdsShaderIndex *t,
    uint64_t key,uint32_t flags,unsigned slot){
    if(t->count>=RGDS_SHADER_INDEX_LIMIT||slot!=t->count+1u)return 0;
    unsigned at=rgds_shader_bucket(key,flags);
    for(unsigned i=0;i<RGDS_SHADER_INDEX_BUCKETS;i++){
        struct RgdsShaderIndexEntry *e=&t->buckets[at];
        if(!e->slot){
            *e=(struct RgdsShaderIndexEntry){key,flags,(uint16_t)slot};
            t->count++;return 1;
        }
        if(e->key==key&&e->flags==flags)return 0;
        at=(at+1u)&(RGDS_SHADER_INDEX_BUCKETS-1u);
    }
    return 0;
}
#endif
