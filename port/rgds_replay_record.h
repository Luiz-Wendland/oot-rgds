#ifndef RGDS_REPLAY_RECORD_H
#define RGDS_REPLAY_RECORD_H
#include "rgds_texture_resources.h"
#include "rgds_shader_source.h"
#include "rgds_shader_program.h"
#include <string.h>

/* Immutable draw record. Canonical attributes and the two donor-derived
 * clip positions share one GPU upload for the entire update. Retain the
 * precise texture generation when a cache slot is uploaded again. */
#define REC_VERTEX_LIMIT 262144u
#define REC_BATCH_LIMIT 8192u
/* The donor's thirteenth float is its stereo flag. Native GLES consumes
 * only position, two UVs and shade; retain all 12 floats and both poses
 * bit-for-bit, without uploading the unused 3DS stereo attribute. */
struct ReplayVertex { float v[12],alt[2][4]; };
_Static_assert(sizeof(struct ReplayVertex)==80,"native replay vertex layout");
struct ReplayBatch {
    struct ShaderProgram *program;
    struct GfxCombineConsts cc;
    struct Tex tex[2];
    unsigned tex_slot[2];
    int vp[4],sc[4],sc_on,blend,depthtest,depthmask,decal;
    unsigned first,count,dither_mode;
    int preview;
    unsigned skip_reason;
};
struct RgdsReplayRecord {
    struct ReplayVertex *vertices;
    struct ReplayBatch *batches;
    size_t nv,nb,cv,cb;
    GLuint vao,vbo;
    int recording,sealed,target,preview_batches,vanishing_paths;
    int logo_open,logo_done;
    size_t logo_first,logo_end;
};

enum { SKIP_EMPTY_SCISSOR=1, SKIP_CONST_ALPHA=2 };

/* All buffers and vertex layout belong to this record. The GLES owner
 * retires texture generations before resetting, then submits sealed
 * batches in their original order. No state sort or per-pose copies. */
void rgds_record_reset(struct RgdsReplayRecord *r);
void rgds_record_begin(struct RgdsReplayRecord *r,int vanishing_paths);
int rgds_record_prepare_vertices(struct RgdsReplayRecord *r,size_t n,int (*fail)(const char *,...));
void rgds_record_logo_mark(struct RgdsReplayRecord *r,int end);
int rgds_record_append(struct RgdsReplayRecord *r,struct ReplayBatch *b,
                       const float *v,const float *alt,size_t n,int preview_pending,
                       int raw_registers,struct RgdsRenderStats *stats,int (*fail)(const char *,...));
/* Caller checks the GL result and aborts before publishing sealed state. */
void rgds_record_upload(struct RgdsReplayRecord *r,const struct rgds_gl_dispatch *gl,
                        struct RgdsRenderStats *stats);
void rgds_record_publish_sealed(struct RgdsReplayRecord *r,struct RgdsRenderStats *stats);
void rgds_record_destroy(struct RgdsReplayRecord *r,const struct rgds_gl_dispatch *gl);

/* The recorder and ordered replay use the same quantized-register
 * comparisons. Inline avoids extra per-batch calls on the hot path. */
/* The first passing rounded byte is max(blend alpha, 32) when
 * coverage-times-alpha is also active. A zero reference accepts zero. */
/* One integer normalization for both uploaded state and comparison.
 * Never clamp the independent cycle-0 threshold. */
static inline uint8_t rgds_effective_alpha_ref(uint32_t flags,uint8_t ref){
    return (flags&RGDS_SHADER_OPT_COVERAGE32)&&!(flags&RGDS_SHADER_OPT_ALPHA_CYCLE0)&&ref<32?32:ref;
}

/* Linked GLSL uniform locations describe the actual register inputs of
 * this program. Keep every live register, including independent blend
 * weight and alpha threshold. Only ignore registers optimized out by
 * the linker. Texture generations and fixed-function state are still
 * compared strictly, and only adjacent batches may coalesce. */
/* Exactly the values uniform_fog_color and alpha_cutoff upload.
 * Fog RGB is never rounded here. Independent blend weight below
 * still compares raw fog alpha, including on a merged batch. */
static inline int rgds_effective_fog_equal(const struct ShaderProgram *p,const uint8_t *a,const uint8_t *b,int raw_registers){
    if(!memcmp(a,b,4))return 1;
    return RGDS_P2_EFFECTIVE_STATE&&!raw_registers&&rgds_shader_fog_register_weight(p->flags)&&
           !memcmp(a,b,3)&&(a[3]>>3)==(b[3]>>3);
}
static inline int rgds_effective_ref_equal(const struct ShaderProgram *p,uint8_t a,uint8_t b,int raw_registers){
    return a==b||(RGDS_P2_EFFECTIVE_STATE&&!raw_registers&&
           rgds_effective_alpha_ref(p->flags,a)==rgds_effective_alpha_ref(p->flags,b));
}

#endif
