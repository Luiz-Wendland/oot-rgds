#ifndef RGDS_AUDIO_PUMP_CLOCK_H
#define RGDS_AUDIO_PUMP_CLOCK_H
#include <stdint.h>
#define RGDS_AUDIO_PUMP_PERIOD_NS UINT64_C(16666667)
/* While a menu/suspend owner is pending, wait for the video/logic
 * deadline without advancing mixer state. Never spin on stale audio_due. */
static inline uint64_t rgds_audio_wait_wake(uint64_t deadline,uint64_t due,int blocked){
    return blocked||deadline<due?deadline:due;
}
/**** Shared by native wait_until and the integrated clock fixture.
 * Preserve audio-first ordering: a due pump may finish a video wait
 * even after its nominal deadline; the frame clock independently
 * decides whether an optional composed pose is now obsolete.
 * A blocked owner cannot pump, even when its due time is stale. */
enum RgdsAudioWaitAction {
    RGDS_AUDIO_WAIT_SLEEP,RGDS_AUDIO_WAIT_PUMP,RGDS_AUDIO_WAIT_DONE
};
static inline enum RgdsAudioWaitAction rgds_audio_wait_action(
    uint64_t now,uint64_t deadline,uint64_t due,int blocked){
    if(!blocked&&now>=due)return RGDS_AUDIO_WAIT_PUMP;
    return now>=deadline?RGDS_AUDIO_WAIT_DONE:RGDS_AUDIO_WAIT_SLEEP;
}
struct RgdsAudioPumpSchedule {uint64_t due,skipped;int deadline_reached;};
/* This plans when to next CALL the mixer, not PCM production or drops.
 * Normal work keeps the previous 60 Hz phase. If the current call
 * reaches the caller's deadline, the mixer cannot take another expired
 * opportunity in that same wait. Severe lag or a single over-period
 * pump also skips already elapsed opportunities to prevent catch-up
 * bursts. Advance to the first scheduled tick strictly after finish.
 * No busy loop and no additional threads. */
static inline struct RgdsAudioPumpSchedule rgds_audio_pump_after(
    uint64_t due,uint64_t started,uint64_t finished,uint64_t deadline){
    const uint64_t period=RGDS_AUDIO_PUMP_PERIOD_NS;
    if(finished<started)finished=started;
    uint64_t next=due>UINT64_MAX-period?UINT64_MAX:due+period;
    struct RgdsAudioPumpSchedule out={next,0,finished>=deadline};
    int severe=started>due&&started-due>UINT64_C(66666667);
    int slow=finished-started>=period;
    if(next<=finished&&(out.deadline_reached||severe||slow)){
        uint64_t skip=(finished-next)/period+1;
        out.skipped=skip;
        out.due=skip>(UINT64_MAX-next)/period?UINT64_MAX:next+skip*period;
    }
    return out;
}
/* In audio-first mode an optional video deadline ends the wait but
 * cannot by itself cancel a useful audio opportunity. A severe gap or
 * over-period pump still bounds catch-up exactly as in the reference. */
static inline struct RgdsAudioPumpSchedule rgds_audio_pump_after_video(
    uint64_t due,uint64_t started,uint64_t finished,uint64_t video_deadline){
    struct RgdsAudioPumpSchedule out=rgds_audio_pump_after(due,started,finished,UINT64_MAX);
    out.deadline_reached=(finished>=started?finished:started)>=video_deadline;
    return out;
}
#endif
