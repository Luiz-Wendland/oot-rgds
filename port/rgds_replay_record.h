#ifndef RGDS_REPLAY_RECORD_H
#define RGDS_REPLAY_RECORD_H
#include "rgds_texture_resources.h"
#include "rgds_shader_source.h"
#include "rgds_shader_program.h"
#include "rgds_register_state.h"
#include "rgds_replay_vertices.h"
#include "rgds_batch_census.h"
#include <string.h>

/* Immutable draw record. Canonical attributes and the two donor-derived
 * clip positions share one GPU upload for the entire update. Retain the
 * precise texture generation when a cache slot is uploaded again. */
#define REC_VERTEX_LIMIT 262144u
#define REC_BATCH_LIMIT 8192u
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
    int census_enabled;
    struct RgdsBatchCensus census_pending,census_total;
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


#endif
