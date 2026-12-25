#ifndef RGDS_RECORD_TRACE_TIMING_H
#define RGDS_RECORD_TRACE_TIMING_H

#include <stdint.h>

#define RGDS_RECORD_TRACE_MIN_NS UINT64_C(32000000)

struct RgdsRecordTraceTiming {
    uint64_t begin_ns;
    uint64_t mixed_ns;
    uint64_t seal_ns;
    uint64_t total_ns;
};

/* Pure timestamp validation and phase arithmetic; no clock or runtime state. */
static inline int rgds_record_trace_timing(uint64_t start_ns,
                                           uint64_t begin_end_ns,
                                           uint64_t seal_start_ns,
                                           uint64_t end_ns,
                                           struct RgdsRecordTraceTiming *out) {
    if (out) *out = (struct RgdsRecordTraceTiming){0,0,0,0};
    if (!out || !start_ns || !begin_end_ns || !seal_start_ns || !end_ns ||
        begin_end_ns < start_ns || seal_start_ns < begin_end_ns ||
        end_ns < seal_start_ns)
        return 0;

    out->begin_ns = begin_end_ns - start_ns;
    out->mixed_ns = seal_start_ns - begin_end_ns;
    out->seal_ns = end_ns - seal_start_ns;
    out->total_ns = end_ns - start_ns;
    return out->total_ns >= RGDS_RECORD_TRACE_MIN_NS;
}

#endif
