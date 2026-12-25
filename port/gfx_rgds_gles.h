#ifndef RGDS_GLES_H
#define RGDS_GLES_H
#include "gfx_rendering_api.h"
#include "gfx_cc.h"
#include "p2r_stall.h"
#define RGDS_W 320
#define RGDS_H 240
#define RGDS_VERTEX_FLOATS 13
/* Native-only RDP blender case: input weight zero, memory weight one.
 * Keep color and alpha unchanged, but allow alpha-tested depth writes. */
#define RGDS_SHADER_OPT_KEEP_COLOR (1u << 5)
#define RGDS_SHADER_OPT_FOG_PRIM (1u << 6)
/* RGB555 write for opaque 1/2-cycle draws to a 16-bit RGBA image. */
#define RGDS_SHADER_OPT_RGB555 (1u << 7)
/* Experimental Miyoo byte-domain combiner. Disabled in normal builds.
 * Use a separate committed A/B source revision and fresh build directory
 * to enable: native_build_stamp includes this header in its digest. */
#define RGDS_SHADER_OPT_CC8_REFERENCE (1u << 8)
#define RGDS_P1_CC8_REFERENCE_ENABLED 0
/* RDP nine-bit signed intermediate arithmetic. Keep the float legacy
 * and CC8 A/B variants independent. Candidate uses this for color cycles. */
#ifndef RGDS_P195_CC9_ENABLED
#define RGDS_P195_CC9_ENABLED 1
#endif
#define RGDS_SHADER_OPT_CC9 (1u << 17)
/* P2: source-specialized exact CC9. Compile with 0 for reference A/B. */
#ifndef RGDS_P2_CC9_SPECIALIZE
#define RGDS_P2_CC9_SPECIALIZE 1
#endif
#ifndef RGDS_P2_BYTE_TEXTURES
#define RGDS_P2_BYTE_TEXTURES 1
#endif
#ifndef RGDS_P2_BYTE_COLOR
#define RGDS_P2_BYTE_COLOR 1
#endif
#ifndef RGDS_P2_LAZY_CANONICAL
#define RGDS_P2_LAZY_CANONICAL 1
#endif
#ifndef RGDS_P2_EXPLICIT_LOD
#define RGDS_P2_EXPLICIT_LOD 1
#endif
#ifndef RGDS_P2_EFFECTIVE_STATE
#define RGDS_P2_EFFECTIVE_STATE 1
#endif
#ifndef RGDS_P2_HIDDEN_CANONICAL
#define RGDS_P2_HIDDEN_CANONICAL 1
#endif
#ifndef RGDS_P2_BYTE_ALPHA
#define RGDS_P2_BYTE_ALPHA 1
#endif
#ifndef RGDS_P2_FOG_AFTER_ALPHA
#define RGDS_P2_FOG_AFTER_ALPHA 1
#endif
#ifndef RGDS_P2_FOG_WEIGHTS
#define RGDS_P2_FOG_WEIGHTS 1
#endif
#ifndef RGDS_P2_PACKED_DITHER
#define RGDS_P2_PACKED_DITHER 1
#endif
#ifndef RGDS_P2_FILTER_BOUNDS
#define RGDS_P2_FILTER_BOUNDS 1
#endif
#ifndef RGDS_P2_SINGLE_TEXEL
#define RGDS_P2_SINGLE_TEXEL 1
#endif
#ifndef RGDS_P2_DEPTH_ONLY
#define RGDS_P2_DEPTH_ONLY 1
#endif
#ifndef RGDS_P2_EARLY_CYCLE0
#define RGDS_P2_EARLY_CYCLE0 1
#endif
#ifndef RGDS_P2_STRIP_FILTER
#define RGDS_P2_STRIP_FILTER 1
#endif
#ifndef RGDS_P2_LIVE_SAMPLERS
#define RGDS_P2_LIVE_SAMPLERS 1
#endif
#ifndef RGDS_P2_ELIDE_NO_EFFECT
#define RGDS_P2_ELIDE_NO_EFFECT 1
#endif
#ifndef RGDS_P2_COMPOSE_DISCARD
#define RGDS_P2_COMPOSE_DISCARD 1
#endif
#ifndef RGDS_P2_DECAL_ALIASES
#define RGDS_P2_DECAL_ALIASES 1
#endif
#ifndef RGDS_P2_REPLAY_FBO
#define RGDS_P2_REPLAY_FBO 1
#endif
#ifndef RGDS_P2_COMPOSE_PLAIN
#define RGDS_P2_COMPOSE_PLAIN 1
#endif
#ifndef RGDS_P2_PANEL_DIRTY
#define RGDS_P2_PANEL_DIRTY 1
#endif
#ifndef RGDS_P2_COMPOSE_STATE
#define RGDS_P2_COMPOSE_STATE 1
#endif
#ifndef RGDS_P2_SHADER_INDEX
#define RGDS_P2_SHADER_INDEX 1
#endif
#ifndef RGDS_P2_DRAW_VARIANTS
#define RGDS_P2_DRAW_VARIANTS 1
#endif
#ifndef RGDS_P2_SCOPED_REPLAY
#define RGDS_P2_SCOPED_REPLAY 1
#endif
#ifndef RGDS_P2_DEFER_ALPHA_TEXTURES
#define RGDS_P2_DEFER_ALPHA_TEXTURES 1
#endif
#ifndef RGDS_P2_ELIDE_EMPTY_SCISSOR
#define RGDS_P2_ELIDE_EMPTY_SCISSOR 1
#endif
#ifndef RGDS_P2_ELIDE_CONST_ALPHA
#define RGDS_P2_ELIDE_CONST_ALPHA 1
#endif
/* Presentation-target depth is transient; retain canonical depth. */
#ifndef RGDS_P2_DEFER_TMEM_GATHER
#define RGDS_P2_DEFER_TMEM_GATHER 1
#endif
#ifndef RGDS_P2_DISCARD_UPPER_DEPTH
#define RGDS_P2_DISCARD_UPPER_DEPTH 1
#endif
/* RDP two-cycle threshold uses cycle-0 alpha, not final combiner alpha.
 * Initially bounded to disabled alpha dither and no coverage select. */
#define RGDS_SHADER_OPT_ALPHA_CYCLE0 (1u << 18)
/* RDP G_TP_NONE: interpolate both UV pairs linearly in screen space. */
#define RGDS_SHADER_OPT_AFFINE_UV (1u << 19)
/* RDP forced source-over: 5-bit weight and complementary weight/32. */
#define RGDS_SHADER_OPT_BLEND_RDP5 (1u << 20)
/* RDP mid-texel filter: four samples only when both fractions are 16. */
#define RGDS_SHADER_OPT_MID_TEXEL (1u << 21)
/* Ordered RDP alpha dither is distinct from alpha-compare dither.
 * Encoded in material key; independent of optional RGB555 filter. */
#define RGDS_SHADER_OPT_ALPHA_PATTERN (1u << 22)
#define RGDS_SHADER_OPT_ALPHA_INVERT (1u << 23)
#define RGDS_SHADER_OPT_ALPHA_BAYER (1u << 24)
#define RGDS_SHADER_OPT_FOG_RDP5 (1u << 25)
/* COPY to RGBA16 with alpha compare: source texel's one-bit alpha. */
#define RGDS_SHADER_OPT_COPY_ALPHA (1u << 26)
/* Ordered dither on shade alpha is independent of combiner alpha. */
#define RGDS_SHADER_OPT_SHADE_PATTERN (1u << 27)
/* P1.9.5 candidate: read-only DEC samples the actual D24 attachment
 * through an independent color-only FBO. No mandatory extensions.
 * Keep a source-level A/B switch until physical validation. */
#ifndef RGDS_P195_DECAL_COMPARE_ENABLED
#define RGDS_P195_DECAL_COMPARE_ENABLED 1
#endif
#define RGDS_SHADER_OPT_DECAL_COMPARE (1u << 16)
/* Independent 1/2-cycle alpha tests. Coverage32 is the Miyoo single-
 * sample approximation, not the N64's subpixel coverage accumulator. */
#define RGDS_SHADER_OPT_ALPHA_THRESHOLD (1u << 9)
#define RGDS_SHADER_OPT_COVERAGE32 (1u << 10)
#define RGDS_SHADER_OPT_ALPHA_DITHER (1u << 11)
#define RGDS_SHADER_OPT_ALPHA_CVG_ONE (1u << 12)
/* Final blend factors independent of combiner alpha. The two-cycle
 * plan is used only when its first stage can be evaluated locally. */
#define RGDS_SHADER_OPT_BLEND_FOG_ALPHA (1u << 13)
#define RGDS_SHADER_OPT_BLEND_FOG_ADD (1u << 14)
#define RGDS_SHADER_OPT_BLEND_SHADE_ALPHA (1u << 15)
#define RGDS_SHADER_OPT_BLEND_FOG_WEIGHT (RGDS_SHADER_OPT_BLEND_FOG_ALPHA | RGDS_SHADER_OPT_BLEND_FOG_ADD)
enum RgdsBlendKind {
    RGDS_BLEND_LEGACY, RGDS_BLEND_REPLACE, RGDS_BLEND_SRC_ALPHA,
    RGDS_BLEND_KEEP, RGDS_BLEND_FOG_ALPHA, RGDS_BLEND_FOG_ADD, RGDS_BLEND_SHADE_ALPHA
};
struct RgdsBlendPlan {uint8_t kind,fog;}; /* fog: 0 none, 1 shade, 2 register */
struct RgdsBlendMux {uint8_t p,a,m,b;};
static inline struct RgdsBlendMux rgds_blend_mux(uint32_t raw,int second){
    unsigned shift=second?0u:2u;
    return (struct RgdsBlendMux){(raw>>(28+shift))&3u,(raw>>(24+shift))&3u,
                               (raw>>(20+shift))&3u,(raw>>(16+shift))&3u};
}
static inline int rgds_blend_local_pass(struct RgdsBlendMux v){
    /* P=M=input, or only input can have a nonzero weight. */
    return (v.p==0&&(v.m==0||v.b==3))||
           (v.m==0&&v.a==3&&(v.b==0||v.b==2));
}
static inline struct RgdsBlendPlan rgds_gles_blend_plan(uint32_t raw,int two){
    struct RgdsBlendPlan out={RGDS_BLEND_LEGACY,0};
    struct RgdsBlendMux v=rgds_blend_mux(raw,0);
    if(two){
        if(rgds_blend_local_pass(v)){}
        else if(v.p==3&&v.m==0&&v.b==0&&(v.a==1||v.a==2))out.fog=v.a==1?2:1;
        else return out; /* memory/other source in first cycle: not fused */
        v=rgds_blend_mux(raw,1);
    }
    if(!(raw&0x4000u)){ /* FORCE_BL: without it final cycle selects P */
        if(v.p==0)out.kind=RGDS_BLEND_REPLACE;
        else if(v.p==1)out.kind=RGDS_BLEND_KEEP;
    }else if(rgds_blend_local_pass(v))out.kind=RGDS_BLEND_REPLACE;
    else if((v.p==1&&(v.m==1||v.b==3))||
            (v.m==1&&v.a==3&&(v.b==0||v.b==2)))out.kind=RGDS_BLEND_KEEP;
    else if(v.p==0&&v.m==1){
        if(v.b==0){
            if(v.a==0)out.kind=RGDS_BLEND_SRC_ALPHA;
            else if(v.a==1)out.kind=RGDS_BLEND_FOG_ALPHA;
            else if(v.a==2)out.kind=RGDS_BLEND_SHADE_ALPHA;
        }else if(v.a==1&&v.b==2)out.kind=RGDS_BLEND_FOG_ADD;
    }
    if(out.kind==RGDS_BLEND_LEGACY)out.fog=0;
    return out;
}
/* Safe subset of forced blender equation with complementary weights.
 * Exclude coverage-selected/multiplied alpha, color-on-coverage and
 * alpha dither (handled separately); no memory-dependent first cycle. */
static inline int rgds_gles_blend_rdp5(uint32_t raw,struct RgdsBlendPlan p,int alpha_weights_supported){
    return alpha_weights_supported && (raw&0x4000u) &&
        !(raw&(0x0080u|0x1000u|0x2000u)) && !p.fog &&
        (p.kind==RGDS_BLEND_SRC_ALPHA||p.kind==RGDS_BLEND_FOG_ALPHA||p.kind==RGDS_BLEND_SHADE_ALPHA);
}
static inline uint32_t rgds_gles_blend_flags(struct RgdsBlendPlan p){
    switch(p.kind){
    case RGDS_BLEND_KEEP:return RGDS_SHADER_OPT_KEEP_COLOR;
    case RGDS_BLEND_FOG_ALPHA:return RGDS_SHADER_OPT_BLEND_FOG_ALPHA;
    case RGDS_BLEND_FOG_ADD:return RGDS_SHADER_OPT_BLEND_FOG_ADD;
    case RGDS_BLEND_SHADE_ALPHA:return RGDS_SHADER_OPT_BLEND_SHADE_ALPHA;
    default:return 0;
    }
}
/* alpha_mode: raw RDP alpha compare bits (0 none, 1 threshold, 3
 * dither). Coverage-selected alpha is substituted only after the test. */
static inline uint32_t rgds_gles_alpha_flags_full(int color_cycle,int blend,int edge,int alpha_mode,int coverage_select){
    int threshold=alpha_mode==1;
    if(!color_cycle)
        return ((blend||edge)?SHADER_OPT_ALPHA:0) |
            ((edge||(threshold&&blend))?SHADER_OPT_TEXTURE_EDGE:0);
    int dither=alpha_mode==3;
    int force_one=coverage_select&&!edge;
    int live=edge||threshold||dither||(blend&&!force_one);
    return (live?SHADER_OPT_ALPHA:0) |
        (edge?RGDS_SHADER_OPT_COVERAGE32:0) |
        (threshold?RGDS_SHADER_OPT_ALPHA_THRESHOLD:0) |
        (dither?RGDS_SHADER_OPT_ALPHA_DITHER:0) |
        (live&&force_one?RGDS_SHADER_OPT_ALPHA_CVG_ONE:0);
}
static inline uint32_t rgds_gles_alpha_flags(int color_cycle,int blend,int edge,int threshold){
    return rgds_gles_alpha_flags_full(color_cycle,blend,edge,threshold?1:0,0);
}
/* CPU-side RDP mode (0 magic, 1 Bayer, 2 noise, 3 truncate). Flush
 * the preceding interpreter batch before changing this state. */
void rgds_gles_set_rdp_dither(unsigned mode);
void rgds_gles_set_dither_enabled(int enabled);
/* Optional slope-only decal tolerance. Set on the owner at a tick boundary;
 * sealed records retain the selection at record creation. */
void rgds_gles_set_vanishing_paths(int enabled);
void rgds_gles_set_presentation_filter(int mode,int intensity_pct);
/* Prepare only one of the four supported exact dimensions. The
 * selection is separate and refuses unprepared/out-of-range targets;
 * the last completed presentation texture remains selected for compose
 * until the next completed draw. */
int rgds_gles_prepare_resolution(int preset,int width,int height);
void rgds_gles_select_resolution(int preset);
void rgds_gles_set_menu_visible(int visible);
/* Invalid donor texture descriptors must reject the frame, not expose stale pixels. */
void rgds_gles_reject_texture(unsigned fmt,unsigned siz,unsigned bytes,unsigned line);
/* Actual donor cache lookups, not draws, texel samples or bus traffic. */
void rgds_gles_note_texture_cache(unsigned fmt,unsigned siz,unsigned unit,unsigned cms,unsigned cmt,
    unsigned shadow_bytes,unsigned source_bytes,unsigned hit,unsigned avoided_bytes);
/* Single owning render thread, current GLES 3 context supplied by platform. */
typedef void *(*RgdsGetProc)(const char *name);
extern struct GfxRenderingAPI gfx_rgds_gles_api;
/* Submitted GLES work, not GPU execution time or raster visibility.
 * Targets/classes partition geometry. Shader traits overlap. Payload
 * bytes exclude driver padding; FBO counts are calls, not tile jobs. */
enum RgdsWorkTarget { RGDS_WORK_CANONICAL, RGDS_WORK_UPPER, RGDS_WORK_PREVIEW, RGDS_WORK_TARGETS };
enum RgdsWorkClass { RGDS_WORK_OPAQUE, RGDS_WORK_CUTOUT, RGDS_WORK_BLEND, RGDS_WORK_DECAL, RGDS_WORK_KEEP, RGDS_WORK_CLASSES };
struct RgdsWorkStats {
    uint64_t target_draws[RGDS_WORK_TARGETS], target_triangles[RGDS_WORK_TARGETS], pass_clears[RGDS_WORK_TARGETS];
    uint64_t material_draws[RGDS_WORK_CLASSES], material_triangles[RGDS_WORK_CLASSES];
    uint64_t dual_sampler_draws, fog_draws, discard_draws;
    uint64_t dual_sampler_blend_draws, coverage_draws, depth_write_draws, early_depth_candidate_draws;
    uint64_t empty_scissor_draws_elided, empty_scissor_triangles_elided;
    uint64_t const_alpha_draws_elided, const_alpha_triangles_elided;
    uint64_t fbo_binds, fbo_read_binds, fbo_attachments, fbo_checks;
    uint64_t read_calls, read_rgba_bytes, texture_uploads, texture_bytes;
    uint64_t texture_images, texture_subimages, texture_renames;
    uint64_t texture_small_uploads, texture_small_bytes, texture_npot_uploads, texture_npot_bytes;
    uint64_t texture_same_size_renames, texture_pool_retained, texture_pool_reuses, texture_pool_reuse_bytes;
    uint64_t texture_cache_hits, texture_cache_misses, texture_shadow_hits, texture_shadow_misses;
    uint64_t texture_lookup_source_bytes, texture_shadow_bytes_avoided;
    uint64_t texture_lookup_fmt[6], texture_lookup_siz[5], texture_lookup_unit[3], texture_lookup_wrap[3];
    uint64_t dual_record_batches, same_generation_batches, same_sampler_batches, same_uv_batches;
    uint64_t dual_record_triangles, same_generation_triangles, same_sampler_triangles, same_uv_triangles;
    uint64_t draw_variant_requests, draw_variant_hits, shader_create_ns, shader_create_timed, shader_create_clock_invalid;
    uint64_t alpha_pass_examined,alpha_pass_candidates,alpha_pass_candidate_triangles;
    uint64_t quantized_register_merges,quantized_fog_uniform_skips,quantized_alpha_uniform_skips;
};
struct RgdsRenderStats { struct RgdsWorkStats work; uint64_t draws, triangles, streamed_bytes, top_frames, compositions, replay_records, replay_upload_bytes, replay_pose_draws, depth_readbacks, color_readbacks, preview_readbacks, replay_batch_state_calls, replay_texture_restores, replay_input_batches, replay_merged_batches, replay_layout_setups, top_clears, record_deferred_calls, decal_target_entries, upper_depth_discards, canonical_deferred, canonical_materialized, canonical_unneeded, hidden_canonical_only, single_texel_filter_bypasses, depth_only_draws, depth_only_triangles, strip_filter_batches, dead_sampler_batches, elided_no_effect_draws, elided_no_effect_triangles, compose_clears, compose_full_overwrites, decal_alias_creates, decal_attachment_updates, decal_completeness_checks, decal_target_exits, replay_canonical_bind_skips, bottom_uploads, bottom_upload_bytes, bottom_unchanged, bottom_partial_uploads, compose_plain_layers, compose_effect_layers, compose_program_binds, compose_uniform_calls, compose_flip_skips, compose_viewport_skips, shader_lookup_requests, shader_lookup_probes, shader_lookup_hits, shader_program_creates, replay_uniform_revisits, replay_texture_bind_skips, replay_sampler_bind_skips; };
int rgds_gles_open(RgdsGetProc get_proc);
void rgds_gles_close(void);
int rgds_gles_verify_state(void);
const char *rgds_gles_error(void);
const char *rgds_gles_renderer(void);
struct RgdsRenderStats rgds_gles_stats(void);
/* Optional diagnostic snapshot, independent of the legacy stats ABI. */
struct RgdsBatchCensus;
int rgds_gles_batch_census(struct RgdsBatchCensus *out);
/* Shader construction is nested in host record/draw time. The peak
 * does not carry a logic tick and must not be added to those spans. */
struct RgdsStallSpan rgds_gles_take_shader_stall_window(void);
/* Explicit completion of a distinct top render, not a physical flip. */
int rgds_gles_finish_top(void);
/* Donor's processed-vertex replay. Each alt entry is two native clip vec4s.
 * One upload per record, each pose draws geometry; no image repetition. */
int rgds_gles_record_begin(void);
int rgds_gles_record_batch(const float *vertices,const float *alt,size_t count);
int rgds_gles_record_seal(void);
void rgds_gles_record_abort(void);
/* Replay owns the DRAW/READ binding until its next operation. Consumers
 * must use the explicit capture/read APIs or compose, not assume an
 * ambient canonical framebuffer after a higher-resolution replay. */
int rgds_gles_draw_recorded(unsigned pose);
/* 30 Hz hidden pose: actual canonical geometry, no upper replay. */
int rgds_gles_draw_hidden_canonical(void);
/* Explicit capture/preview updates retain eager canonical rendering. */
void rgds_gles_require_canonical(void);
/* One canonical console-logo frame: count pixels before/after its actual DL. */
void rgds_gles_record_logo_mark(int end);
/* Equipment preview: one explicitly registered game-owned 64x112 target.
 * The interpreter tags batches while recording; only canonical replay
 * writes it back. The owner consumes/invalidate the result before next tick. */
int rgds_gles_request_preview(void *dst,unsigned w,unsigned h);
int rgds_gles_preview_pending(void);
int rgds_gles_record_target(const void *addr,unsigned width);
void *rgds_gles_take_preview(size_t *bytes);
/* RGBA8888 bottom data in row-major top-down order. Exact dirty row
 * span when enabled; first publication and resume upload full data. */
int rgds_gles_bottom(const uint8_t rgba[RGDS_W*RGDS_H*4]);
/* Phase 3 opt-in KMS scanout hooks. Scanout targets borrow EGLImage-backed
 * color textures owned by p3_kms; lower slots are color-only. */
int rgds_gles_open_scanout_upper(const unsigned *colors,int count,int width,int height);
int rgds_gles_open_scanout_lower(const unsigned *colors,int count,int width,int height);
int rgds_gles_select_scanout_upper(int slot);
int rgds_gles_bind_scanout_fbo(int panel,int slot);
int rgds_gles_can_direct_upper(int width,int height);
int rgds_gles_presentation_epoch(void);
int rgds_gles_present_top_scanout_slot(void);
void rgds_gles_restore_present_top(int slot);
/* Compose one layer to a scanout slot FBO after a draw or menu change. */
int rgds_gles_compose_scanout_upper(int slot,int width,int height,int with_overlay);
int rgds_gles_draw_lower_scanout(int slot,int width,int height);
/* KMS stacked capture: lower rows first, then upper, both bottom-up like
 * the SDL default-framebuffer capture. Uses only slot FBOs already drawn. */
int rgds_gles_debug_capture_kms(int upper_slot,int lower_slot,int w,int h,
                                uint8_t *rgba,size_t bytes);
/* Compose top/bottom into the current default framebuffer; no swap. */
int rgds_gles_compose(int width,int height);
int rgds_gles_probe_top(void);
/* Test-only readback of the native 320x240 render target. */
int rgds_gles_read_top(int x,int y,uint8_t rgba[4]);
/* Private desktop inspection: completed canonical frame only, bottom-up RGBA8888. */
int rgds_gles_debug_capture_top(uint8_t *rgba,size_t bytes);
int rgds_gles_debug_capture_stacked(int w,int h,uint8_t *rgba,size_t bytes);
/* Donor CPU depth-query contract. Snapshot the previous completed canonical
 * 320x240 target lazily on the context owner; bottom-up D24 in low bits. */
/* Explicit canonical color capture for the donor pause/transition texture.
 * Destination must be 8-byte aligned and exactly 320*240*2 bytes. */
int rgds_gles_capture_top5551(void *dst,size_t bytes);
void Port3ds_RequestDepth(void);
const uint32_t *Port3ds_GetDepth(int *width,int *height);
#endif
