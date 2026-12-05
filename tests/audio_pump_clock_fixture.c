#include "audio_pump_clock.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    const uint64_t p=RGDS_AUDIO_PUMP_PERIOD_NS,b=1000000;
    struct RgdsAudioPumpSchedule s=rgds_audio_pump_after(b,b,b+1000000,b+p);
    assert(s.due==b+p&&!s.skipped&&!s.deadline_reached);
    s=rgds_audio_pump_after(b,b+2*p,b+2*p+1000000,b+4*p);
    assert(s.due==b+p&&!s.skipped&&!s.deadline_reached); /* small catch-up with budget */
    s=rgds_audio_pump_after(b,b+2*p,b+2*p+1000000,b+p);
    assert(s.due==b+3*p&&s.skipped==2&&s.deadline_reached);
    s=rgds_audio_pump_after(b,b,b+3*p,b+2*p);
    assert(s.due==b+4*p&&s.skipped==3&&s.deadline_reached);
    s=rgds_audio_pump_after(b,b,b+p,b+4*p);
    assert(s.due==b+2*p&&s.skipped==1&&!s.deadline_reached);
    s=rgds_audio_pump_after(b,b+8*p,b+8*p+1,b+12*p);
    assert(s.due==b+9*p&&s.skipped==8&&!s.deadline_reached);
    s=rgds_audio_pump_after(b,b+p,b+p-1,b+p);
    assert(s.due==b+2*p&&s.skipped==1&&s.deadline_reached);
    s=rgds_audio_pump_after(UINT64_MAX-2,UINT64_MAX-2,UINT64_MAX,UINT64_MAX);
    assert(s.due==UINT64_MAX&&s.deadline_reached);
    /* A synthetic wait, 40 ms per pump. It must return after the
     * first over-deadline call rather than trying to catch up forever. */
    uint64_t due=b,now=b,deadline=b+50000000u,skips=0;
    unsigned pumps=0;
    while(now<deadline||now>=due){
        if(now<due){if(now>=deadline)break;now=due<deadline?due:deadline;continue;}
        uint64_t start=now;now+=40000000u;pumps++;
        s=rgds_audio_pump_after(due,start,now,deadline);due=s.due;skips+=s.skipped;
        assert(pumps<=2);
        if(s.deadline_reached)break;
    }
    assert(pumps==1&&now==b+50000000u&&skips==2);
    /* A video deadline can end a wait without consuming due audio
     * opportunities. Severe stalls still cannot create a catch-up storm. */
    s=rgds_audio_pump_after_video(b,b+2*p,b+2*p+1000000,b+p);
    assert(s.due==b+p&&!s.skipped&&s.deadline_reached);
    s=rgds_audio_pump_after_video(b,b+240000000u,b+243000000u,b+p);
    assert(s.due>b+243000000u&&s.skipped==14&&s.deadline_reached);
    assert(rgds_audio_wait_wake(b+3*p,b+p,0)==b+p);
    assert(rgds_audio_wait_wake(b+3*p,b+p,1)==b+3*p);
    assert(rgds_audio_wait_wake(b+p,b+3*p,0)==b+p);
    /* A blocked mixer with stale due must not wake at the expired due. */
    assert(rgds_audio_wait_wake(b+3*p,b-p,1)==b+3*p);
    assert(rgds_audio_wait_action(b,b+p,b,0)==RGDS_AUDIO_WAIT_PUMP);
    assert(rgds_audio_wait_action(b+p,b+p,b,0)==RGDS_AUDIO_WAIT_PUMP);
    assert(rgds_audio_wait_action(b,b+p,b,1)==RGDS_AUDIO_WAIT_SLEEP);
    assert(rgds_audio_wait_action(b+p,b+p,b,1)==RGDS_AUDIO_WAIT_DONE);
    assert(rgds_audio_wait_action(b,b+p,b+2*p,0)==RGDS_AUDIO_WAIT_SLEEP);
    assert(rgds_audio_wait_action(b+p,b+p,b+2*p,0)==RGDS_AUDIO_WAIT_DONE);
    puts("PASS: audio opportunities retain normal cadence, bounded overload recovery, video deadline does not cancel useful audio, blocked wait avoids expired wake");
    return 0;
}
