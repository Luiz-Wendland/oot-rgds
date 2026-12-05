#ifndef RGDS_FRAME_CLOCK_H
#define RGDS_FRAME_CLOCK_H
#include <stdint.h>
#include <stddef.h>
#include "p2r_stall.h"
/* Timing is intentionally separate from physical panel scanout. The caller
 * produces a single immutable donor draw record per game update. Its replay
 * callback must actually draw each requested pose, not copy the previous image. */
struct RgdsFrameTiming {
    uint64_t record_ns,draw_ns,wait_ns,swap_ns;
    uint64_t audio_boundary_ns; /* disjoint from the four spans above */
    uint64_t owner_boundary_ns; /* non-draw canonical restore, may wait for resume */
    uint64_t draw_deadline_misses,swap_deadline_misses,swap_late_ns,overrun_updates,overrun_ns;
};
struct RgdsFrameClock {
    uint64_t next_update_ns,last_draw_ns;
    uint64_t logic_updates, canonical_draws, interpolated_draws, swap_requests;
    uint64_t dropped_intermediates, late_updates, failed_canonical;
    uint64_t suppressed_intermediates, late_intermediates, rejected_intermediates, budget_intermediates;
    /* Rendered work remains in interpolated_draws. These completed
     * poses expired before swap; they are NOT pre-draw omissions. */
    uint64_t expired_drawn_before_wait, expired_drawn_after_wait;
    /* Owner skips are a subset of pre-draw suppressed_intermediates.
     * Owner-interrupted draws have completed but were not swapped. */
    uint64_t owner_skips,owner_interrupted_intermediates,owner_interrupted_canonical;
    uint64_t intervals_ns[4096];
    size_t interval_count,interval_cursor;
    struct RgdsFrameTiming timing;
    /* Report-window spans: never used for scheduling. */
    struct RgdsStallSpan record_stall,draw_stall,swap_stall;
    /* Estimated host blocking time, not a physical flip measurement. */
    uint64_t swap_lead_ns;
    int swap_lead_valid;
    uint64_t last_swap_ns,swap_intervals_ns[4096];
    size_t swap_interval_count,swap_interval_cursor;
    uint64_t hidden_canonical, resume_at_ns;
    uint64_t visible_canonical_fallbacks; /* 30 Hz cycle with no presented intermediate */
    unsigned present_hz, half_cadence;
    uint64_t presentation_epoch; /* invalidates cross-resume/rate sampling windows */
    uint64_t visible_draw_cost_ns,visible_swap_cost_ns,hidden_draw_cost_ns;
    unsigned draw_cost_valid,swap_cost_valid,hidden_cost_valid;
};
struct RgdsFrameOps {
    uint64_t (*now_ns)(void *);
    int (*wait_until)(void *,uint64_t);
    int (*logic_and_record)(void *); /* advance exactly one 20 Hz game update */
    int (*draw_pose)(void *,unsigned numerator,unsigned denominator); /* actual geometry draw */
    int (*present)(void *); /* accepted swap request, not a panel flip */
    int (*canonical_only)(void *); /* optional: known capture/update requiring canonical pose only */
    void (*discard)(void *); /* consume a pending composed frame without requesting a swap */
    int (*draw_hidden_canonical)(void *); /* optional: render real canonical target, no composition */
};
/* Separate optional runtime policy: existing exact reference callers retain
 * the original scheduler. No mixer callback is ever nested in game logic
 * or a renderer call. Boundary callbacks may service at most one due pump. */
enum RgdsFrameBoundary { RGDS_BEFORE_LOGIC, RGDS_BEFORE_POSE };
struct RgdsFrameRuntimeOps {
    int (*service_audio)(void *,enum RgdsFrameBoundary);
    int budget_admission;
    /* Nonblocking event/state check only. It may request the menu or
     * mark a pending suspend/resume, but must not compose or swap. */
    int (*presentation_blocked)(void *);
    /* Before the obligatory canonical draw: restore graphics if needed.
     * Must not enter the settings menu or advance another game update.
     * May publish a fresh clock resume anchor, with no direct swap.
     * Return 0 on failure, 1 when ready, 2 when ready but the menu
     * owns presentation. No event pump runs between this and drawing. */
    int (*prepare_canonical)(void *);
};
void rgds_frame_clock_init(struct RgdsFrameClock *c,uint64_t start);
void rgds_frame_clock_resolution_changed(struct RgdsFrameClock *c);
int rgds_frame_clock_step_runtime(struct RgdsFrameClock *c,const struct RgdsFrameOps *ops,
    const struct RgdsFrameRuntimeOps *runtime,void *ctx);
void rgds_frame_clock_configure(struct RgdsFrameClock *c,unsigned present_hz);
void rgds_frame_clock_resume(struct RgdsFrameClock *c,uint64_t now);
int rgds_frame_clock_step(struct RgdsFrameClock *c,const struct RgdsFrameOps *ops,void *ctx);
/* Nearest rank percentiles of distinct completed draw intervals. */
int rgds_frame_clock_percentiles(const struct RgdsFrameClock *c,double *p95_ms,double *p99_ms);
/* Host completion intervals of successful swap requests, not panel flips. */
int rgds_frame_clock_swap_percentiles(const struct RgdsFrameClock *c,double *p95_ms,double *p99_ms);
#endif
