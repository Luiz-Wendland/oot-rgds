#ifndef RGDS_PERF_OVERLAY_H
#define RGDS_PERF_OVERLAY_H
#include <stdint.h>
#include <stddef.h>
#include "frame_clock.h"
#include "gl_dispatch.h"

/* Owner thread only. Default disabled; the settings owner persists the mode.
 * No game state, input, scheduler or lower-panel changes. */
#define RGDS_PERF_W 216
#define RGDS_PERF_H 148
#define RGDS_PERF_SIMPLE_H 20
enum RgdsPerfMode { RGDS_PERF_OFF, RGDS_PERF_SIMPLE, RGDS_PERF_DETAILED };
#define RGDS_PERF_ROWS 18
#define RGDS_PERF_COLS 35
#define RGDS_PERF_MAX_CORES 4
struct RgdsPerfValue { double value; int valid; };
struct RgdsPerfSnapshot {
    uint64_t sample_ns;
    struct RgdsPerfValue logic_hz, draw_fps, swap_hz, interp_hz;
    struct RgdsPerfValue draw_mean_ms, draw_p95_ms, swap_mean_ms, swap_p95_ms;
    struct RgdsPerfValue cpu_game_percent, cpu_system_percent, rss_mib;
    struct RgdsPerfValue cpu_core_percent[RGDS_PERF_MAX_CORES];
    struct RgdsPerfValue used_mib, total_mib, cpu_policy0_request_mhz;
    struct RgdsPerfValue gpu_fragment_percent, gpu_tiler_percent;
    struct RgdsPerfValue gpu_fragment_peak_percent, gpu_tiler_peak_percent;
    struct RgdsPerfValue gpu_clock_mhz, gpu_max_mhz;
    struct RgdsPerfValue gpu_mem_total_mib, gpu_mem_resident_mib, gpu_mem_active_mib, gpu_mem_shared_mib, gpu_mem_purgeable_mib;
    int gpu_profiling; /* -1 unavailable, 0 off, 1 on */
    uint32_t audio_underruns, audio_drops;
    int audio_valid;
    struct RgdsPerfValue cpu_temp_c, gpu_temp_c;
    char cpu_sensor[32], gpu_sensor[32];
    /* Stock BananaOS does not expose global GPU busy time. Engine figures
     * are per-client estimates, never additive. No custom kernel ABI. */
};
struct RgdsPerfStats {
    uint64_t samples, sample_cpu_ns, sample_wall_ns, sample_wall_peak_ns;
    uint64_t texture_uploads, composition_draws;
};
void rgds_perf_overlay_set_mode(int mode);
int rgds_perf_overlay_mode(void);
/* Legacy binary caller: true retains the original detailed overlay. */
void rgds_perf_overlay_set_enabled(int enabled);
int rgds_perf_overlay_enabled(void);
void rgds_perf_overlay_set_audio(uint32_t underruns, uint32_t drops);
/* Invoke after a successful existing frame-clock step, NOT for each pose.
 * now_ns uses the same CLOCK_MONOTONIC time base. No work while disabled.
 * No synchronous readback; sampling interval is >= one second. */
void rgds_perf_overlay_update(uint64_t now_ns,const struct RgdsFrameClock *clock);
const struct RgdsPerfSnapshot *rgds_perf_overlay_snapshot(void);
struct RgdsPerfStats rgds_perf_overlay_stats(void);
const uint8_t *rgds_perf_overlay_pixels(void); /* opaque RGBA, top-down */
void rgds_perf_overlay_format(const struct RgdsPerfSnapshot *s,
                             char lines[RGDS_PERF_ROWS][RGDS_PERF_COLS+1]);
/* Renderer integration, NOT a standalone GL state save/restore routine.
 * After compose_layer(upper), before compose_layer(lower), with compositor
 * program + VAO bound, default FBO active and blending/depth/scissor off.
 * flip_y belongs to the current unfiltered compositor. x/y top-left
 * in the stacked framebuffer. A successful draw leaves flip_y=1 and
 * keeps program/VAO/sampler/FBO unchanged; lower compose restores the
 * viewport and texture. Never bind the canonical game FBO.
 * Return 1 only if a draw was submitted; 0 is normal when disabled/unready.
 */
int rgds_perf_overlay_compose(const struct rgds_gl_dispatch *gl,
    int fb_height,int x,int y,int w,int h,GLint flip_y);
/* Call before destroying the context, on the owner thread. */
void rgds_perf_overlay_gl_close(const struct rgds_gl_dispatch *gl);
#endif
