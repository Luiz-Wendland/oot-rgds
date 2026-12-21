#include "runtime_audio.h"
#include "banana_platform.h"
#include "native_diag.h"
#include <assert.h>
#include <stdio.h>

static uint64_t finish;
static unsigned stage,observations,pumps,reads;
static int queue_empty=1;
int rgds_audio_observe_queue(void){assert(stage==0);observations++;stage=1;return queue_empty;}
void rgds_diag_stage(enum RgdsDiagStage s){
    if(s==DIAG_AUDIO_TASK){assert(stage==1);stage=2;}
    else{assert(s==DIAG_WAIT&&stage==3);stage=4;}
}
void Port3ds_PumpAudio(void){assert(stage==2);stage=3;pumps++;}
uint64_t PortRgds_MonotonicNs(void){assert(stage==4);stage=0;reads++;return finish;}
int main(void){
    struct RgdsRuntimeAudio a={0};
    const uint64_t period=RGDS_AUDIO_PUMP_PERIOD_NS, start=100;
    rgds_runtime_audio_rebase(&a,start);
    assert(a.audio_due==start&&!a.audio_last_pump);
    finish=start+10;
    rgds_runtime_audio_pump(&a,start,UINT64_MAX,1,1,1);
    queue_empty=0;
    assert(a.audio_due==start+period&&a.audio_pumps==1&&a.audio_boundary_pumps==1);
    assert(a.audio_pump_ns==10&&a.audio_pump_peak==10&&!a.audio_gap_stall.calls);
    uint64_t now=start+period+200;
    finish=now+period+100;
    struct RgdsAudioPumpSchedule expected=rgds_audio_pump_after_video(a.audio_due,now,finish,now+1);
    rgds_runtime_audio_pump(&a,now,now+1,0,2,1);
    assert(a.audio_due==expected.due&&a.audio_opportunities_skipped==expected.skipped);
    assert(a.audio_deadline_exits==1&&a.audio_wait_pumps==1&&a.audio_late_peak==200);
    assert(a.audio_gap_peak==period+200&&a.audio_gap_stall.peak_tick==2);
    assert(a.audio_pump_stall.calls==2&&a.audio_pump_stall.peak_ns==period+100);
    rgds_runtime_audio_rebase(&a,finish+1);
    assert(!a.audio_last_pump&&a.audio_pumps==2&&a.audio_due==finish+1);
    now=a.audio_due;finish=now+1;
    expected=rgds_audio_pump_after(now,now,finish,now+1);
    rgds_runtime_audio_pump(&a,now,now+1,0,3,0);
    assert(a.audio_due==expected.due&&a.audio_pumps==3&&a.audio_gap_stall.calls==1);
    assert(a.audio_last_pump==now&&a.audio_gap_stall.peak_tick==2);
    now=a.audio_due;finish=now+1;
    expected=rgds_audio_pump_after(now,now,finish,now+1);
    rgds_runtime_audio_pump(&a,now,now+1,0,4,0);
    assert(a.audio_due==expected.due&&a.audio_pumps==4);
    assert(a.audio_gap_stall.calls==2&&a.audio_gap_stall.peak_tick==2);
    assert(a.audio_deadline_exits==3&&observations==4&&reads==4&&pumps==4&&!stage);
    puts("PASS: runtime mixer deadlines, pump ordering and resume anchor");
    return 0;
}
