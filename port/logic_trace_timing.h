#ifndef RGDS_LOGIC_TRACE_TIMING_H
#define RGDS_LOGIC_TRACE_TIMING_H

#include <stdint.h>

/* Trace-only timing values for disjoint logic_record intervals. */
struct RgdsLogicTracePhases {
    uint64_t pause_ns;
    uint64_t reconfigure_ns;
    uint64_t pad_ns;
    uint64_t null_audio_ns;
    uint64_t sram_ns;
};

static inline uint64_t rgds_logic_trace_elapsed(uint64_t start,uint64_t end){
    return start&&end>=start?end-start:0;
}

static inline uint64_t rgds_logic_trace_residual(uint64_t total,uint64_t input,
                                                  uint64_t update){
    uint64_t accounted=input+update;
    return total>accounted?total-accounted:0;
}

static inline uint64_t rgds_logic_trace_unclassified(
        uint64_t residual,const struct RgdsLogicTracePhases *p){
    uint64_t classified=p->pause_ns+p->reconfigure_ns+p->pad_ns+
        p->null_audio_ns+p->sram_ns;
    return residual>classified?residual-classified:0;
}

#endif
