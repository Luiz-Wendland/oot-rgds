#ifndef RGDS_P3_PASS_CENSUS_H
#define RGDS_P3_PASS_CENSUS_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

/* Phase III opt-in GLES render-pass/target census.
 *
 * RGDS_P3_PASS_CENSUS=1 enables CPU-side accounting of FBO transitions,
 * clears/invalidates, DEC alias entries/exits, lazy canonical materialization,
 * compose/scanout passes, bottom uploads, draw/batch counts and attachment
 * byte models. Default is off; hot-path hooks check one global integer.
 *
 * This module never inserts GL queries, timer queries, fences, flushes,
 * readbacks, copies, or synchronization. Counters are observed call counts.
 * All *_model_bytes_d4 fields are uncompressed attachment-size models
 * (4 bytes/texel), explicitly D4 and NOT hardware traffic measurements;
 * AFBC/CRC/compression/valid-data recycling are not modeled.
 */
#define RGDS_P3_PASS_CENSUS_SCHEMA 1
#define RGDS_P3_PASS_CENSUS_MAX_PASSES 64u

#if defined(__GNUC__)
#define RGDS_P3_PASS_CENSUS_WEAK __attribute__((weak))
#else
#define RGDS_P3_PASS_CENSUS_WEAK
#endif

#if defined(RGDS_P3_PASS_CENSUS_IMPL)
#define RGDS_P3_PASS_CENSUS_API
#else
#define RGDS_P3_PASS_CENSUS_API RGDS_P3_PASS_CENSUS_WEAK
#endif

/* A single load/branch when disabled; weak fallback definition keeps host
 * fixtures that link an owner module without p3_pass_census.c link-compatible. */
#ifndef RGDS_P3_PASS_CENSUS_GLOBAL_DEFINED
#define RGDS_P3_PASS_CENSUS_GLOBAL_DEFINED 1
#if defined(RGDS_P3_PASS_CENSUS_IMPL)
int gRgdsP3PassCensusEnabled = 0;
#else
int gRgdsP3PassCensusEnabled RGDS_P3_PASS_CENSUS_WEAK = 0;
#endif
#endif
static inline int rgds_p3_pass_census_enabled(void){return gRgdsP3PassCensusEnabled!=0;}

enum RgdsP3TargetRole {
    RGDS_P3_TGT_NONE = 0,
    RGDS_P3_TGT_DEFAULT_FBO,
    RGDS_P3_TGT_CANONICAL,
    RGDS_P3_TGT_UPPER,
    RGDS_P3_TGT_PREVIEW,
    RGDS_P3_TGT_DECAL_ALIAS,
    RGDS_P3_TGT_DECAL_COLOR_ONLY,
    RGDS_P3_TGT_SCANOUT_UPPER,
    RGDS_P3_TGT_SCANOUT_LOWER,
    RGDS_P3_TGT_DEPTH_FBO,
    RGDS_P3_TGT_OTHER,
    RGDS_P3_TGT_CLASSES
};

enum RgdsP3PassKind {
    RGDS_P3_PASS_POSE_1 = 1,
    RGDS_P3_PASS_POSE_2,
    RGDS_P3_PASS_POSE_3_CANONICAL,
    RGDS_P3_PASS_POSE_3_UPPER_EAGER,
    RGDS_P3_PASS_POSE_3_UPPER_LAZY,
    RGDS_P3_PASS_HIDDEN_CANONICAL,
    RGDS_P3_PASS_LAZY_CANONICAL,
    RGDS_P3_PASS_PREVIEW,
    RGDS_P3_PASS_IMMEDIATE,
    RGDS_P3_PASS_COMPOSE_STACKED,
    RGDS_P3_PASS_COMPOSE_SCANOUT_UPPER,
    RGDS_P3_PASS_COMPOSE_SCANOUT_LOWER,
    RGDS_P3_PASS_KINDS
};

enum RgdsP3ComposeKind {
    RGDS_P3_COMPOSE_STACKED = 0,
    RGDS_P3_COMPOSE_SCANOUT_UPPER = 1,
    RGDS_P3_COMPOSE_SCANOUT_LOWER = 2
};

enum RgdsP3LazyEvent {
    RGDS_P3_LAZY_DEFERRED = 1,
    RGDS_P3_LAZY_MATERIALIZED = 2,
    RGDS_P3_LAZY_UNNEEDED = 3
};

struct RgdsP3PoseCensus {
    uint64_t calls;          /* visible draw_recorded pose calls */
    uint64_t passes;         /* main geometry passes for this pose */
    uint64_t draws, batches, triangles;
    uint64_t clears, depth_discards;
    uint64_t decal_entries, decal_exits;
    uint64_t lazy_deferred, lazy_materialized;
    uint64_t fbo_transitions, fbo_redundant_binds;
};

struct RgdsP3PassRecord {
    uint64_t seq;
    unsigned kind, pose, hidden, role, lazy;
    unsigned width, height;
    uint64_t draws, batches, immediate_draws, triangles;
    uint64_t elided_batches, elided_triangles;
    uint64_t clears, clear_color_depth;
    uint64_t depth_discards;
    uint64_t decal_requests, decal_entries, decal_exits;
    uint64_t fbo_binds, fbo_transitions, fbo_redundant_binds;
    uint64_t layers, plain_layers, effect_layers, overlay_draws;
    uint64_t reads, read_bytes;
    uint64_t model_attachment_bytes_d4, model_clear_bytes_d4, model_layer_bytes_d4;
};

struct RgdsP3PassCensus {
    unsigned schema;
    uint64_t passes_total, completed_passes, top_frames_finished;
    uint64_t pose_calls[3], hidden_pose_calls;
    struct RgdsP3PoseCensus pose[3];
    struct RgdsP3PoseCensus hidden;
    uint64_t canonical_passes, upper_passes, upper_eager_passes, upper_lazy_passes;
    uint64_t preview_passes, lazy_canonical_passes, immediate_passes;
    uint64_t geometry_clears, canonical_clears, upper_clears, preview_clears;
    uint64_t lazy_canonical_clears, immediate_clears;
    uint64_t depth_discards, invalidate_color_calls, invalidate_depth_calls;
    uint64_t decal_requests, decal_entries, decal_exits;
    uint64_t decal_alias_entries, decal_noalias_entries;
    uint64_t lazy_deferred, lazy_materialized, lazy_unneeded;
    uint64_t hidden_canonical_passes;
    uint64_t fbo_binds, fbo_read_binds, fbo_redundant_binds, fbo_transitions;
    uint64_t fbo_read_transitions;
    uint64_t target_binds[RGDS_P3_TGT_CLASSES];
    uint64_t target_entries[RGDS_P3_TGT_CLASSES];
    uint64_t transition_matrix[RGDS_P3_TGT_CLASSES][RGDS_P3_TGT_CLASSES];
    uint64_t draws, batches, immediate_draws, triangles;
    uint64_t draws_by_target[3], draws_by_material[5];
    uint64_t triangles_by_target[3], triangles_by_material[5];
    uint64_t elided_empty_scissor, elided_const_alpha, elided_no_effect;
    uint64_t elided_empty_scissor_triangles, elided_const_alpha_triangles,
             elided_no_effect_triangles;
    uint64_t record_seals, record_batches, record_vertices;
    uint64_t compose_passes, compose_scanout_upper_passes, compose_scanout_lower_passes;
    uint64_t compose_layers, compose_plain_layers, compose_effect_layers;
    uint64_t compose_overlay_draws;
    uint64_t compose_clears, compose_full_overwrites;
    uint64_t compose_stacked_invalidates, scanout_invalidates;
    uint64_t bottom_uploads, bottom_partial_uploads, bottom_unchanged;
    uint64_t bottom_upload_bytes;
    uint64_t canonical_targets_opened, upper_targets_prepared,
             preview_targets_opened, scanout_upper_targets_opened,
             scanout_lower_targets_opened;
    uint64_t read_calls, read_bytes, preview_captures;
    /* D4 uncompressed attachment model; not measured hardware traffic. */
    uint64_t model_pass_color_attachment_bytes_d4;
    uint64_t model_pass_depth_attachment_bytes_d4;
    uint64_t model_geometry_clear_bytes_d4;
    uint64_t model_depth_discard_avoided_bytes_d4;
    uint64_t model_compose_layer_write_bytes_d4;
    uint64_t model_compose_clear_bytes_d4;
    uint64_t model_upper_target_prepare_bytes_d4;
    struct RgdsP3PassRecord ring[RGDS_P3_PASS_CENSUS_MAX_PASSES];
    unsigned ring_count, ring_next;
};

/* Lifecycle: init reads RGDS_P3_PASS_CENSUS (exact "1") and
 * RGDS_P3_PASS_CENSUS_OUT, resets accounting and returns 1 when enabled.
 * shutdown writes the requested JSON/JSONL export when enabled. */
int rgds_p3_pass_census_init(void) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_shutdown(void) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_reset(void) RGDS_P3_PASS_CENSUS_API;
int rgds_p3_pass_census_snapshot(struct RgdsP3PassCensus *out) RGDS_P3_PASS_CENSUS_API;
int rgds_p3_pass_census_write_json(FILE *f) RGDS_P3_PASS_CENSUS_API;
int rgds_p3_pass_census_write_jsonl(FILE *f) RGDS_P3_PASS_CENSUS_API;
int rgds_p3_pass_census_write_json_file(const char *path) RGDS_P3_PASS_CENSUS_API;
int rgds_p3_pass_census_write_jsonl_file(const char *path) RGDS_P3_PASS_CENSUS_API;

/* Hooks. All are no-ops when the global flag is zero. Numeric arguments avoid
 * new includes in extracted owner modules that cannot import this header. */
void rgds_p3_pass_census_note_pose(unsigned pose,unsigned hidden) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_pass_begin(unsigned kind,unsigned pose,unsigned hidden,
    unsigned role,unsigned width,unsigned height,unsigned lazy) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_pass_end(void) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_bind(unsigned target,unsigned fbo) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_clear(unsigned work_target) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_draw(unsigned work_target,unsigned material_class,
    unsigned triangles,unsigned replay) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_elide(unsigned reason,unsigned triangles) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_decal_request(void) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_decal_enter(int alias,int target_kind,
    unsigned original_fbo,unsigned bound_fbo,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_decal_exit(void) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_depth_discard(unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_lazy(unsigned event) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_record_sealed(unsigned batches,unsigned vertices) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_compose_begin(unsigned kind,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_compose_clear(int clear_path,int full_overwrite,
    unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_compose_layer(int plain,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_compose_overlay(unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_compose_end(void) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_bottom_upload(unsigned bytes,unsigned partial,
    unsigned unchanged) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_read(unsigned bytes) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_preview_capture(unsigned bytes) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_canonical_opened(unsigned fbo,unsigned depth_fbo) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_upper_prepared(unsigned fbo,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_preview_opened(unsigned fbo) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_scanout_upper_opened(unsigned fbo,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_scanout_lower_opened(unsigned fbo,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_note_frame_finished(void) RGDS_P3_PASS_CENSUS_API;
void rgds_p3_pass_census_register_target(unsigned role,unsigned fbo) RGDS_P3_PASS_CENSUS_API;
#endif
