#ifndef RGDS_P2R_STALL_H
#define RGDS_P2R_STALL_H
#include <stdint.h>
/* Constant-size, owner-thread-only diagnostic for an ordinary 100-tick
 * report window. No allocation, per-event logging, new clock reads,
 * synchronization, or timing-policy input. Peaks keep first equal
 * sample; durations are host time, not GPU execution or scanout. */
#define RGDS_STALL_SLOT_NS UINT64_C(16666667)
#define RGDS_STALL_UPDATE_NS UINT64_C(50000000)
#define RGDS_STALL_LONG_NS UINT64_C(100000000)
struct RgdsStallSpan {
    uint64_t calls,invalid,total_ns,peak_ns,peak_tick;
    uint64_t ge_slot,ge_update,ge_long;
    unsigned peak_pose,peak_hidden;
};
static inline void rgds_stall_note(struct RgdsStallSpan *s,uint64_t before,uint64_t after,
                                  uint64_t tick,unsigned pose,unsigned hidden){
    s->calls++;
    if(after<before){s->invalid++;return;}
    uint64_t ns=after-before;
    s->total_ns+=ns;
    if(s->calls-s->invalid==1||ns>s->peak_ns){
        s->peak_ns=ns;s->peak_tick=tick;s->peak_pose=pose;s->peak_hidden=hidden;
    }
    s->ge_slot+=ns>=RGDS_STALL_SLOT_NS;
    s->ge_update+=ns>=RGDS_STALL_UPDATE_NS;
    s->ge_long+=ns>=RGDS_STALL_LONG_NS;
}
#endif
