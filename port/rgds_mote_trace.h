#ifndef RGDS_MOTE_TRACE_H
#define RGDS_MOTE_TRACE_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* P1.10.4: first-triangle material-state diagnostic for the 0124
 * dust-mote child tags. Opt-in only, no ROM bytes, addresses, pixels,
 * readbacks or per-pose traversal. At most 256 lines per process. */
struct RgdsMoteTrace {
    int enabled,depth;
    unsigned slot,printed,lines,tick,frames;
};
static inline void rgds_mote_begin(struct RgdsMoteTrace *trace) {
    if (trace->enabled < 0) {
        const char* e = getenv("RGDS_P110_TRACE");
        trace->enabled = e && strcmp(e, "1") == 0;
        if (trace->enabled) {
            fprintf(stderr, "[p110-trace] enabled=1 cap=256\n");
        }
    }
    trace->depth = -1;
}

static inline void rgds_mote_push(struct RgdsMoteTrace *trace, int depth, int limit, uint32_t tag) {
    if (trace->enabled == 1 && depth > 1 && depth <= limit &&
        trace->depth < 0 && tag >= 0xD0570000u && tag < 0xD0570040u) {
        trace->depth = depth;
        trace->slot = tag - 0xD0570000u;
        trace->printed = 0;
    }
}
static inline void rgds_mote_pop(struct RgdsMoteTrace *trace, int depth) {
    if (trace->depth == depth) trace->depth = -1;
}
static inline int rgds_mote_sample(struct RgdsMoteTrace *trace, int depth, unsigned tick) {
    if (trace->depth < 1 || trace->depth > depth ||
        trace->printed || trace->lines >= 256) {
        return 0;
    }
    trace->printed = 1;
    if (!trace->frames || tick != trace->tick) {
        if (trace->frames >= 4 ||
            (trace->frames && tick - trace->tick < 20)) {
            return 0;
        }
        trace->tick = tick;
        trace->frames++;
    }
    trace->lines++;
    return 1;
}
#endif
