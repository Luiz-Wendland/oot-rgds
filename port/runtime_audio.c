#include "runtime_audio.h"
#include "banana_platform.h"
#include "native_diag.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void Port3ds_PumpAudio(void);
extern uint64_t PortRgds_MonotonicNs(void);

/* Resume drops stale timing anchors, never diagnostic window totals. */
void rgds_runtime_audio_rebase(struct RgdsRuntimeAudio *a,uint64_t now){
    a->audio_due=now;a->audio_last_pump=0;
}
/* Single-threaded, bounded service. This is only invoked outside a
 * donor update, audio task, GL draw or swap. The existing mixer and AI
 * buffer ownership are unchanged. */
void rgds_runtime_audio_pump(struct RgdsRuntimeAudio *a,uint64_t now,uint64_t until,int boundary,uint64_t tick,int audio_first){
    static int trace_checked,trace_enabled;
    uint64_t previous=a->audio_last_pump;
    int gap_anchored=previous&&now>=previous;
    uint64_t late=now-a->audio_due;
    if(late>a->audio_late_peak)a->audio_late_peak=late;
    if(a->audio_last_pump){
        rgds_stall_note(&a->audio_gap_stall,a->audio_last_pump,now,tick,0,0);
        if(now>=a->audio_last_pump&&now-a->audio_last_pump>a->audio_gap_peak)
            a->audio_gap_peak=now-a->audio_last_pump;
    }
    a->audio_last_pump=now;
    int queue_empty=rgds_audio_observe_queue();
    if(!trace_checked){
        const char *trace=getenv("RGDS_INPUT_TRACE");
        trace_enabled=trace&&!strcmp(trace,"1");
        trace_checked=1;
    }
    if(trace_enabled&&queue_empty)
        fprintf(stderr,"[native-audio-empty] tick=%llu gap_ms=%.3f start_ns=%llu end_ns=%llu anchored=%d\n",
                (unsigned long long)tick,
                gap_anchored?(now-previous)/1e6:0.0,
                (unsigned long long)(gap_anchored?previous:now),
                (unsigned long long)now,gap_anchored);
    rgds_diag_stage(DIAG_AUDIO_TASK);Port3ds_PumpAudio();rgds_diag_stage(DIAG_WAIT);
    uint64_t end=PortRgds_MonotonicNs(),cost=end>=now?end-now:0;
    rgds_stall_note(&a->audio_pump_stall,now,end,tick,0,0);
    a->audio_pump_ns+=cost;a->audio_pumps++;
    if(boundary)a->audio_boundary_pumps++;else a->audio_wait_pumps++;
    if(cost>a->audio_pump_peak)a->audio_pump_peak=cost;
    struct RgdsAudioPumpSchedule schedule=audio_first?
        rgds_audio_pump_after_video(a->audio_due,now,end,until):
        rgds_audio_pump_after(a->audio_due,now,end,until);
    a->audio_due=schedule.due;a->audio_opportunities_skipped+=schedule.skipped;
    if(!boundary&&schedule.deadline_reached)a->audio_deadline_exits++;
}
