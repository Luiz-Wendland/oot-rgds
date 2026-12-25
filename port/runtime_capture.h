#ifndef RGDS_RUNTIME_CAPTURE_H
#define RGDS_RUNTIME_CAPTURE_H
#include <stdint.h>

/* Owned by the synchronous runtime. frame_dst is borrowed game memory
 * only from logic assembly through its mandatory canonical completion.
 * No SDL events, swaps, or extra logic updates occur in this module. */
struct RgdsCaptureState {
    void *frame_dst;
    unsigned ticks[64],count,next;
};
int rgds_capture_add_tick(struct RgdsCaptureState *c,unsigned tick);
int rgds_capture_request_frame(struct RgdsCaptureState *c,int in_update,int recorded,void *dst);
int rgds_capture_request_preview(struct RgdsCaptureState *c,int in_update,int recorded,
                                 void *dst,unsigned w,unsigned h);
/* Game-owned side effects suppress interpolated poses. Diagnostic
 * captures require visible canonical but do not suppress interpolation. */
int rgds_capture_pending(const struct RgdsCaptureState *c);
int rgds_capture_needs_visible(const struct RgdsCaptureState *c,uint64_t tick);
/* Call exactly once after a successful composed canonical draw, before
 * presentation or record retirement. Failure is fatal to the owner. */
int rgds_capture_complete(struct RgdsCaptureState *c,uint64_t tick);
#endif
