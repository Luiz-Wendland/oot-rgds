#ifndef PANEL_FRAME_H
#define PANEL_FRAME_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Dual-panel layout, retained per-panel images, software cadence and touch
 * mapping for the RG DS two-screen presentation.
 *
 * Origin: derived from the author's Dobra dual-panel layer (dobra-rgds
 * 8dc8194, dobra.h/dobra_frame.c). Behaviour is unchanged; only the unused
 * presentation backend API (dobra_present/DobraOutput/DobraBackend/
 * DobraMetrics/DobraResult) was dropped, because this port owns its own
 * display backend. The code is first-party here: nothing is linked or
 * fetched from another repository. */

typedef struct { int x, y, w, h; } PanelRect;
typedef struct { uint32_t image; int aspect_w, aspect_h, linear; } PanelLayer;
typedef struct { PanelRect upper, lower; int has_lower; } PanelLayout;

/* Two equal 4:3 panels. Require whole pixels and avoid product overflow. */
static inline int panel_stacked_4_3(int width, int height)
{
    return width > 0 && height > 0 && width % 4 == 0 &&
           height % 6 == 0 && width / 4 == height / 6;
}

/* Coordinates use the drawable's top-left origin, in physical pixels. */
int panel_layout(int w, int h, int top_w, int top_h,
    const PanelLayer *upper, const PanelLayer *lower, PanelLayout *layout);

/* Borrowed image IDs. Caller owns storage and GPU synchronization. Zero
 * initialize; interval_ns=0 updates only on invalidation (or first use).
 * A periodic panel is due at its deadline; explicit dirty bypasses cadence. */
typedef struct {
    PanelLayer layer;
    uint64_t interval_ns, next_ns;
    int valid, dirty;
} PanelFrame;
int panel_frame_due(const PanelFrame *frame, uint64_t now_ns);
int panel_frame_publish(PanelFrame *frame, const PanelLayer *layer, uint64_t now_ns);
void panel_frame_mark_dirty(PanelFrame *frame);
void panel_frame_clear(PanelFrame *frame);
const PanelLayer *panel_frame_layer(const PanelFrame *frame);

/* Software deadlines, not vblank or physical flips. Caller supplies a
 * monotonic clock and sleeps only when needed. Reinitialize after suspend. */
typedef struct { uint64_t period_ns, next_ns, missed; int started; } PanelPacer;
int panel_pacer_init(PanelPacer *pacer, unsigned hz);
uint64_t panel_pacer_wait_ns(const PanelPacer *pacer, uint64_t now_ns);
/* Consume at most one due slot, skip expired slots; call before rendering. */
int panel_pacer_take(PanelPacer *pacer, uint64_t now_ns);

/* Map a drawable pixel into a logical image, rejecting letterbox bars.
 * rotation is the clockwise orientation of the displayed logical image. */
int panel_touch_map(PanelRect rect, int x, int y, int logical_w, int logical_h,
    unsigned rotation, int *logical_x, int *logical_y);
/* Map a normalized sensor coordinate to its calibrated drawable region.
 * Inclusive 1 maps to the last pixel; NaN/out-of-range is rejected. */
int panel_touch_pixel(PanelRect sensor, double u, double v, int *x, int *y);

#ifdef __cplusplus
}
#endif
#endif
