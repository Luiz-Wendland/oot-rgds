#ifndef DOBRA_H
#define DOBRA_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { int x, y, w, h; } DobraRect;
typedef struct { uint32_t image; int aspect_w, aspect_h, linear; } DobraLayer;
typedef enum {
    DOBRA_OK, /* Backend accepted submission; not a confirmed physical flip. */
    DOBRA_BAD_FRAME, DOBRA_COMPOSE_FAILED, DOBRA_SWAP_FAILED, DOBRA_OUTPUT_BLOCKED
} DobraResult;
typedef struct {
    uint64_t results[DOBRA_OUTPUT_BLOCKED+1];
    uint64_t last_draw_ns, last_swap_ns, clock_errors;
} DobraMetrics;
/* Zero initialize; only the display-owner thread may use this object.
 * Optional monotonic clock reports CPU-side durations, not GPU/flip times. */
typedef struct {
    uint64_t submitted;
    int swap_failed;
    DobraMetrics metrics;
    uint64_t (*clock_ns)(void *);
    void *clock_user;
} DobraOutput;
typedef struct {
    /* Draw into the pending display image. clear=1 clears the entire drawable
     * to black first; clear=0 preserves pixels outside the destination. */
    int (*draw)(void *, const DobraLayer *, DobraRect, int clear);
    int (*swap)(void *);
} DobraBackend;
/* A backend supplies image resolution and synchronization. Dobra never
 * claims scanout ownership. Failed swap latches the output; initialize a
 * new output only after the backend safely recovers its display. */
DobraResult dobra_present(DobraOutput *out, int w, int h, int top_w, int top_h,
    const DobraLayer *upper, const DobraLayer *lower,
    const DobraBackend *backend, void *user);
#ifdef __cplusplus
}
#endif
#endif
