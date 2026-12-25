#ifndef RGDS_TEXTURE_RESOURCES_H
#define RGDS_TEXTURE_RESOURCES_H
#include "gfx_rgds_gles.h"
#include "gl_dispatch.h"

#define TEX_LIMIT 4096
#define REC_RETIRED_LIMIT 4096u
/* Experimental: completed record generations, exact RGBA8 dimensions,
 * bounded payload. Disabled unless explicitly requested. Ordered GLES
 * commands preserve old submitted draws; reuse may nevertheless stall. */
#define RETIRED_POOL_LIMIT 16u
#define RETIRED_POOL_BYTES (256u*1024u)
struct RetiredStorage { GLuint id; uint16_t w,h; };
struct Tex { GLuint id; int w,h,filter,cms,cmt; uint8_t constant; };
struct TileSampler { int filter,cms,cmt; };

/* One context owns all cache slots and the texture generations retained
 * by its current immutable record. The renderer controls record phases.
 * Only the resource owner creates or destroys these GL object names. */
struct RgdsTextureResources {
    struct Tex tex[TEX_LIMIT];
    struct TileSampler tile_sampler[2];
    GLuint samplers[9];
    unsigned nt,selected[2];
    int last_tile;
    GLuint pinned[TEX_LIMIT],retired[REC_RETIRED_LIMIT];
    uint16_t retired_w[REC_RETIRED_LIMIT],retired_h[REC_RETIRED_LIMIT];
    struct RetiredStorage pool[RETIRED_POOL_LIMIT];
    unsigned nr,pool_count;
    size_t pool_bytes;
    int pool_enabled;
    /* P3 opt-in: detect decoded RGBA8 content constant at upload time and
     * allow the exact filter=0 bypass. Fixed for a context lifetime. */
    int constant_bypass_enabled;
    uint64_t constant_uploads,constant_filter_bypasses;
};
/* Existing context-wide sticky error and accounting policy. No copied
 * dispatch table or allocation. The owner thread supplies these services. */
struct RgdsTextureServices {
    const struct rgds_gl_dispatch *gl;
    struct RgdsRenderStats *stats;
    int (*fail)(const char *,...);
    int (*check)(const char *);
};
void rgds_textures_reset_selection(struct RgdsTextureResources *t);
int rgds_textures_open_samplers(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc);
void rgds_textures_close_samplers(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc);
void rgds_textures_close_slots(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc);
void rgds_textures_drain_pool(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc);
void rgds_textures_retire_record(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc,int retain);
uint32_t rgds_textures_new(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc);
void rgds_textures_select(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc,int tile,uint32_t id,int recording);
void rgds_textures_upload(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc,uint8_t *rgba,int w,int h,int record_active);
void rgds_textures_sampler(struct RgdsTextureResources *t,const struct RgdsTextureServices *svc,int unit,bool linear,uint32_t cms,uint32_t cmt);

/* A batch borrows the actual immutable name, not the mutable slot.
 * Caller has validated the slot and the linked sampler's liveness. */
static inline struct Tex rgds_textures_pin(struct RgdsTextureResources *t,unsigned slot){
    t->pinned[slot]=t->tex[slot].id;
    return t->tex[slot];
}
static inline GLint rgds_texture_wrap(unsigned x){return (x&2)?GL_CLAMP_TO_EDGE:(x&1)?GL_MIRRORED_REPEAT:GL_REPEAT;}
static inline unsigned rgds_texture_wrap_index(unsigned x){return (x&2)?2u:(x&1)?1u:0u;}
static inline void rgds_texture_bind_sampler(const struct RgdsTextureResources *t,const struct rgds_gl_dispatch *gl,unsigned unit,unsigned cms,unsigned cmt){
    gl->BindSampler(unit,t->samplers[rgds_texture_wrap_index(cms)*3+rgds_texture_wrap_index(cmt)]);
}
/* Constant RGBA8 textures produce the same byte through point, strip,
 * 3-tap and mid filter paths. Only the CC9 byte sampler path may force
 * filter=0; normalized/legacy shaders keep their original filter because
 * b/255 versus b*(1/255) can differ by one ULP. */
static inline int rgds_texture_constant_filter_bypass(int enabled,uint32_t flags,unsigned unit,const struct Tex *t,int filter){
    return enabled&&RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_TEXTURES&&
        (flags&RGDS_SHADER_OPT_CC9)&&(flags&(SHADER_OPT_TEX0<<unit))&&
        filter&&t&&t->constant;
}
#endif
