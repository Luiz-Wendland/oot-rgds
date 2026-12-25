#ifndef RGDS_REPLAY_STATE_H
#define RGDS_REPLAY_STATE_H
#include "rgds_draw_state.h"
#include "rgds_replay_record.h"
#include "rgds_shader_index.h"

/* A replay scope spans one actual target pass only. All batches and
 * textures are immutable for this interval; DEC aliases use unit 2
 * exclusively. No draw changes other program uniforms, nor units 0/1.
 * Reset before preview/upper target changes, on every pose and lazy
 * canonical reconstruction. Never persist a cached binding across
 * composition, resource updates, readbacks, or resume. */
struct ReplayScope {
    const struct ReplayBatch *by_program[RGDS_SHADER_INDEX_LIMIT];
    const struct Tex *tex[2];
    unsigned active_texture;
    int active_texture_known;
};
static inline void rgds_replay_invalidate_active_texture(struct ReplayScope *scope){
    scope->active_texture_known=0;
}

/* Borrowed state for exactly one target pass. No copy of context/programs
 * or record. The owner resets ReplayScope at every existing pass boundary. */
struct RgdsReplayContext {
    const struct rgds_gl_dispatch *gl;
    const struct RgdsTextureResources *textures;
    const struct ShaderProgram *programs;
    struct RgdsRenderStats *stats;
    unsigned dither_epoch;
    int dither_disabled,vanishing_paths,raw_registers;
};
void rgds_replay_apply(const struct RgdsReplayContext *ctx,
                       const struct ReplayBatch *b,const struct ReplayBatch *prev,
                       unsigned pose,const struct UpperTarget *upper,struct ReplayScope *scope,
                       const struct ShaderProgram *p,enum GpuProbe mode);
#endif
