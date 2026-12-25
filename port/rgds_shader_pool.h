#ifndef RGDS_SHADER_POOL_H
#define RGDS_SHADER_POOL_H
#include "rgds_shader_program.h"
#include "rgds_shader_index.h"
#include "rgds_shader_source.h"
#include <string.h>

/* One append-only context owner. The original 96-bit donor identity
 * (including flags) is authoritative. Slots never move or get reused
 * while a replay can reference them. No GL shader equivalence aliases,
 * eviction, negative cache entries, or per-lookup allocations. */
struct RgdsShaderPool {
    struct ShaderProgram slots[RGDS_SHADER_INDEX_LIMIT];
#if RGDS_P2_SHADER_INDEX
    struct RgdsShaderIndex index;
#endif
    unsigned count;
};

static inline int rgds_shader_pool_can_create(const struct RgdsShaderPool *pool,uint32_t f){
    return pool->count<RGDS_SHADER_INDEX_LIMIT&&
        !(f&~(31u|RGDS_SHADER_OPT_KEEP_COLOR|RGDS_SHADER_OPT_FOG_PRIM|RGDS_SHADER_OPT_RGB555|RGDS_SHADER_OPT_CC8_REFERENCE|RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_COVERAGE32|RGDS_SHADER_OPT_ALPHA_DITHER|RGDS_SHADER_OPT_ALPHA_CVG_ONE|RGDS_SHADER_OPT_BLEND_FOG_WEIGHT|RGDS_SHADER_OPT_BLEND_SHADE_ALPHA|RGDS_SHADER_OPT_DECAL_COMPARE|RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_AFFINE_UV|RGDS_SHADER_OPT_BLEND_RDP5|RGDS_SHADER_OPT_MID_TEXEL|RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_ALPHA_INVERT|RGDS_SHADER_OPT_ALPHA_BAYER|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_COPY_ALPHA|RGDS_SHADER_OPT_SHADE_PATTERN|RGDS_SHADER_OPT_DEPTH_ONLY|RGDS_SHADER_OPT_PROBE_FLAT_RGB|RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED));
}
/* Mandatory shaders retain the entire existing pool. An optional
 * KEEP/depth-only creation is admitted only below the 75% watermark;
 * already-linked variants remain usable above it. */
static inline int rgds_shader_pool_optional(const struct RgdsShaderPool *pool){
    return pool->count<RGDS_SHADER_INDEX_LIMIT*3u/4u;
}
static inline struct ShaderProgram *rgds_shader_pool_lookup(struct RgdsShaderPool *pool,struct RgdsRenderStats *stats,uint64_t k,uint32_t f){
    unsigned probes=0,slot=0;
    stats->shader_lookup_requests++;
#if RGDS_P2_SHADER_INDEX
    slot=rgds_shader_index_find(&pool->index,k,f,&probes);
#else
    for(unsigned i=0;i<pool->count;i++){
        probes++;
        if(pool->slots[i].key==k&&pool->slots[i].flags==f){slot=i+1u;break;}
    }
#endif
    stats->shader_lookup_probes+=probes;
    if(!slot)return NULL;
    stats->shader_lookup_hits++;
    return &pool->slots[slot-1u];
}

 /* Publish only after successful compilation/link. The caller must
 * have looked up the exact identity before linking; GL id ownership
 * transfers on success only. Failure leaves all slots intact. */
static inline struct ShaderProgram *rgds_shader_pool_publish(struct RgdsShaderPool *pool,
    uint64_t k,uint32_t f,GLuint id){
    if(!id||!rgds_shader_pool_can_create(pool,f))return NULL;
#if RGDS_P2_SHADER_INDEX
    if(!rgds_shader_index_add(&pool->index,k,f,pool->count+1u))return NULL;
#endif
    struct ShaderProgram *p=&pool->slots[pool->count++];
    *p=(struct ShaderProgram){.key=k,.flags=f,.id=id};
    return p;
}
/* Zero means exact base, 1..3 map the existing positive-only cache
 * slots, -1 rejects unrelated flag changes. No creation side effects. */
static inline int rgds_shader_variant_slot(uint32_t base,uint32_t flags){
    unsigned added=flags^base;
    if(added&~(RGDS_SHADER_OPT_DECAL_COMPARE|RGDS_SHADER_OPT_DEPTH_ONLY))return -1;
    return (!!(added&RGDS_SHADER_OPT_DECAL_COMPARE))|((!!(added&RGDS_SHADER_OPT_DEPTH_ONLY))<<1);
}
/* Caller retires every record first. Delete exactly one linked program
 * per published slot, in the original insertion order. Clear index
 * ownership; the next context open resets the entire owner. */
static inline void rgds_shader_pool_close(struct RgdsShaderPool *pool,const struct rgds_gl_dispatch *gl){
    for(unsigned i=0;i<pool->count;i++)gl->DeleteProgram(pool->slots[i].id);
    pool->count=0;
#if RGDS_P2_SHADER_INDEX
    memset(&pool->index,0,sizeof pool->index);
#endif
}
#endif
