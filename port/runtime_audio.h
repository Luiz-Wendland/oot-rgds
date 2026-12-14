#ifndef RGDS_RUNTIME_AUDIO_H
#define RGDS_RUNTIME_AUDIO_H
#include "audio_pump_clock.h"
#include "p2r_stall.h"

/* Synchronous mixer service owned by the game/runtime thread. Deadlines
 * are not PCM production counts. The runtime checks update/owner policy
 * before calling the due pump; no audio task may run inside GL or update. */
struct RgdsRuntimeAudio {
    uint64_t audio_due,audio_last_pump,audio_pump_ns,audio_pump_peak,audio_gap_peak,audio_pumps;
    struct RgdsStallSpan audio_pump_stall,audio_gap_stall;
    uint64_t audio_opportunities_skipped,audio_deadline_exits;
    uint64_t audio_boundary_pumps,audio_wait_pumps,audio_late_peak;
};
void rgds_runtime_audio_rebase(struct RgdsRuntimeAudio *a,uint64_t now);
/* Caller guarantees now >= due and a safe runtime boundary. */
void rgds_runtime_audio_pump(struct RgdsRuntimeAudio *a,uint64_t now,uint64_t until,
                             int boundary,uint64_t tick,int audio_first);
#endif
