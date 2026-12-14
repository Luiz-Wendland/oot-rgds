#ifndef DOBRA_FRAME_H
#define DOBRA_FRAME_H
#include "dobra.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { DobraRect upper, lower; int has_lower; } DobraLayout;
/* Two equal 4:3 panels. Require whole pixels and avoid product overflow. */
static inline int dobra_stacked_4_3(int width, int height)
{
    return width > 0 && height > 0 && width % 4 == 0 &&
           height % 6 == 0 && width / 4 == height / 6;
}

/* Coordinates use the drawable's top-left origin, in physical pixels. */
int dobra_layout(int w, int h, int top_w, int top_h,
    const DobraLayer *upper, const DobraLayer *lower, DobraLayout *layout);

/* Borrowed image IDs. Caller owns storage and GPU synchronization. Zero
 * initialize; interval_ns=0 updates only on invalidation (or first use).
 * A periodic panel is due at its deadline; explicit dirty bypasses cadence. */
typedef struct {
    DobraLayer layer;
    uint64_t interval_ns, next_ns;
    int valid, dirty;
} DobraPanel;
int dobra_panel_due(const DobraPanel *panel, uint64_t now_ns);
int dobra_panel_publish(DobraPanel *panel, const DobraLayer *layer, uint64_t now_ns);
void dobra_panel_dirty(DobraPanel *panel);
void dobra_panel_clear(DobraPanel *panel);
const DobraLayer *dobra_panel_layer(const DobraPanel *panel);

/* Software deadlines, not vblank or physical flips. Caller supplies a
 * monotonic clock and sleeps only when needed. Reinitialize after suspend. */
typedef struct { uint64_t period_ns, next_ns, missed; int started; } DobraPacer;
int dobra_pacer_init(DobraPacer *pacer, unsigned hz);
uint64_t dobra_pacer_wait_ns(const DobraPacer *pacer, uint64_t now_ns);
/* Consume at most one due slot, skip expired slots; call before rendering. */
int dobra_pacer_take(DobraPacer *pacer, uint64_t now_ns);

/* Map a drawable pixel into a logical image, rejecting letterbox bars.
 * rotation is the clockwise orientation of the displayed logical image. */
int dobra_touch_map(DobraRect rect, int x, int y, int logical_w, int logical_h,
    unsigned rotation, int *logical_x, int *logical_y);
/* Map a normalized sensor coordinate to its calibrated drawable region.
 * Inclusive 1 maps to the last pixel; NaN/out-of-range is rejected. */
int dobra_touch_pixel(DobraRect sensor, double u, double v, int *x, int *y);
#ifdef __cplusplus
}
#endif
#endif
