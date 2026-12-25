#include "frame_clock.h"
#include "audio_pump_clock.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct Fake {
    uint64_t now,last_logic;
    unsigned updates,poses[4],presents,discards,hidden;
    uint64_t record_cost,draw_cost,swap_cost;
    uint64_t deadlines[320];
    int reject,capture;
    struct RgdsFrameClock *resume_clock;
    uint64_t audio_due,last_service,service_gap_peak,service_cost;
    unsigned boundary_calls,boundary_pumps,before_logic_pumps;
    uint64_t first_optional_extra,wait_extra_after_pose;
    unsigned last_pose;
    int wait_fail_after_pose;
    int blocked,block_after_logic,block_in_canonical_audio;
    unsigned block_on_draw_pose,block_on_wait_pose,prepare_calls;
    struct RgdsFrameClock *restore_clock;
};
static uint64_t now(void *a){return ((struct Fake*)a)->now;}
static int wait_until(void *a,uint64_t t){
    struct Fake *f=a;if(f->now<t)f->now=t;
    if(f->block_on_wait_pose&&f->last_pose==f->block_on_wait_pose){
        f->blocked=1;f->block_on_wait_pose=0;
    }
    if(f->last_pose>0&&f->last_pose<3){
        if(f->wait_fail_after_pose)return 0;
        f->now+=f->wait_extra_after_pose;f->wait_extra_after_pose=0;
    }
    return 1;
}
static int logic(void *a){
    struct Fake *f=a;
    if(f->resume_clock){
        f->now+=2000000000u;
        rgds_frame_clock_resume(f->resume_clock,f->now);
        f->resume_clock=NULL;
    }
    if(f->updates)assert(f->now-f->last_logic>=50000000);
    f->last_logic=f->now;f->updates++;f->now+=f->record_cost;
    if(f->block_after_logic){f->blocked=1;f->block_after_logic=0;}
    return 1;
}
static int pose(void *a,unsigned n,unsigned d){
    struct Fake *f=a;assert(n>=1&&n<=3&&d==3);if(f->reject&&n==2)return 0;
    f->last_pose=n;f->poses[n]++;f->now+=f->draw_cost;
    if(n<3){f->now+=f->first_optional_extra;f->first_optional_extra=0;}
    if(f->block_on_draw_pose==n){f->blocked=1;f->block_on_draw_pose=0;}
    return 1;
}
static int present(void *a){
    struct Fake *f=a;assert(!f->blocked);
    f->now+=f->swap_cost;
    assert(f->presents<sizeof f->deadlines/sizeof f->deadlines[0]);
    f->deadlines[f->presents++]=f->now;
    return 1;
}
static int hidden_draw(void *a){
    struct Fake *f=a;assert(!f->capture);f->hidden++;
    /* A real canonical draw, but no expensive upper/compose work. */
    f->poses[3]++;f->now+=f->draw_cost/2;return 1;
}
static void discard(void *a){((struct Fake*)a)->discards++;}
static int canonical_only(void *a){return ((struct Fake*)a)->capture;}
static int pending_owner(void *a){return ((struct Fake*)a)->blocked;}
static int prepare_owner(void *a){
    struct Fake *f=a;f->prepare_calls++;
    if(f->blocked&&f->restore_clock){
        f->now+=2000000000u;
        rgds_frame_clock_resume(f->restore_clock,f->now);
        f->blocked=0;f->restore_clock=NULL;
    }
    return f->blocked?2:1;
}
static int service_audio(void *a,enum RgdsFrameBoundary where){
    struct Fake *f=a;f->boundary_calls++;
    if(f->block_in_canonical_audio&&where==RGDS_BEFORE_POSE&&f->capture){
        f->blocked=1;f->block_in_canonical_audio=0;
    }
    if(f->blocked)return 1;
    if(f->now<f->audio_due)return 1;
    if(f->last_service&&f->now-f->last_service>f->service_gap_peak)
        f->service_gap_peak=f->now-f->last_service;
    f->last_service=f->now;f->boundary_pumps++;
    if(where==RGDS_BEFORE_LOGIC)f->before_logic_pumps++;
    f->now+=f->service_cost;
    f->audio_due=f->now+16666667u;
    return 1;
}
/* Integrated single-owner model: real frame_clock + the native
 * audio wait decision and pump advancement functions. Costs are
 * injected, not measured hardware or a claim of real PCM delivery. */
struct Integrated {
    struct RgdsFrameClock c;
    uint64_t now,due,last_pump,peak_gap,pumps,skipped;
    uint64_t logic_start,draw_cost,swap_cost,once_swap_stall;
    uint64_t last_wait_pumps,after_owner_pumps;
    unsigned ticks,canonical,presents,hidden,pending;
    int blocked,menu_on_draw,resume_in_canonical,active;
};
static uint64_t integrated_now(void *a){return ((struct Integrated*)a)->now;}
static void integrated_pump(struct Integrated *f,uint64_t until){
    assert(!f->active&&!f->blocked&&f->now>=f->due);
    uint64_t start=f->now;
    if(f->last_pump&&start-f->last_pump>f->peak_gap)f->peak_gap=start-f->last_pump;
    f->last_pump=start;f->now+=3000000;f->pumps++;
    struct RgdsAudioPumpSchedule s=rgds_audio_pump_after_video(f->due,start,f->now,until);
    assert(s.due>f->due);
    f->due=s.due;f->skipped+=s.skipped;
}
static int integrated_service(void *a,enum RgdsFrameBoundary where){
    struct Integrated *f=a;(void)where;
    if(!f->blocked&&f->now>=f->due)integrated_pump(f,UINT64_MAX);
    return 1;
}
static int integrated_wait(void *a,uint64_t until){
    struct Integrated *f=a;unsigned spins=0;
    uint64_t before=f->pumps;
    for(;;){
        assert(++spins<32);
        enum RgdsAudioWaitAction action=rgds_audio_wait_action(f->now,until,f->due,f->blocked);
        if(action==RGDS_AUDIO_WAIT_PUMP){
            integrated_pump(f,until);
            if(f->now>=until)break;
        }else if(action==RGDS_AUDIO_WAIT_DONE)break;
        else{
            uint64_t wake=rgds_audio_wait_wake(until,f->due,f->blocked);
            assert(wake>f->now);f->now=wake;
        }
    }
    f->last_wait_pumps=f->pumps-before;
    return 1;
}
static int integrated_logic(void *a){
    struct Integrated *f=a;assert(!f->pending&&!f->active);
    if(f->blocked){
        assert(f->pumps==f->after_owner_pumps);
        f->now+=2000000000u;f->blocked=0;
        f->due=f->now;f->last_pump=0;
        rgds_frame_clock_resume(&f->c,f->now);
    }
    if(f->ticks)assert(f->now-f->logic_start>=50000000);
    f->logic_start=f->now;f->ticks++;f->active=1;
    f->now+=1000000;f->active=0;return 1;
}
static int integrated_draw(void *a,unsigned n,unsigned d){
    struct Integrated *f=a;assert(!f->pending&&!f->active&&d==3&&n>=1&&n<=3);
    f->active=1;f->now+=f->draw_cost;f->active=0;
    f->pending=1;if(n==3)f->canonical++;
    if(f->menu_on_draw&&n<3){
        f->blocked=1;f->after_owner_pumps=f->pumps;f->menu_on_draw=0;
    }
    return 1;
}
static int integrated_hidden(void *a){
    struct Integrated *f=a;assert(!f->pending&&!f->active);
    f->active=1;f->now+=f->draw_cost/2;f->active=0;
    f->canonical++;f->hidden++;return 1;
}
static void integrated_discard(void *a){((struct Integrated*)a)->pending=0;}
static int integrated_present(void *a){
    struct Integrated *f=a;assert(f->pending&&!f->blocked&&!f->active);
    f->active=1;f->now+=f->swap_cost+f->once_swap_stall;
    f->once_swap_stall=0;f->active=0;
    f->pending=0;f->presents++;return 1;
}
static int integrated_owner(void *a){return ((struct Integrated*)a)->blocked;}
static int integrated_prepare(void *a){
    struct Integrated *f=a;
    if(f->blocked&&f->resume_in_canonical){
        assert(f->pumps==f->after_owner_pumps);
        f->now+=2000000000u;f->blocked=0;f->resume_in_canonical=0;
        f->due=f->now;f->last_pump=0;
        rgds_frame_clock_resume(&f->c,f->now);
    }
    return f->blocked?2:1;
}
static void integrated_check(const struct Integrated *f){
    const struct RgdsFrameClock *c=&f->c;
    assert(!f->pending&&!f->active);
    assert(c->logic_updates==f->ticks&&c->canonical_draws==f->canonical&&c->swap_requests==f->presents);
    assert(c->hidden_canonical==f->hidden);
    assert(c->canonical_draws+c->interpolated_draws==c->swap_requests+c->hidden_canonical+
        c->expired_drawn_before_wait+c->expired_drawn_after_wait+
        c->owner_interrupted_canonical+c->owner_interrupted_intermediates);
    assert(c->dropped_intermediates==c->suppressed_intermediates+c->late_intermediates+
        c->budget_intermediates+c->rejected_intermediates);
}
static void test_integrated_audio_clock(void){
    const struct RgdsFrameOps ops={integrated_now,integrated_wait,integrated_logic,
        integrated_draw,integrated_present,NULL,integrated_discard,integrated_hidden};
    const struct RgdsFrameRuntimeOps runtime={.service_audio=integrated_service,
        .budget_admission=1,.presentation_blocked=integrated_owner,.prepare_canonical=integrated_prepare};
    for(unsigned hz=20;hz<=60;hz=hz==20?30:hz==30?60:61){
        struct Integrated f={.now=1000,.due=1000,.draw_cost=1000000,.swap_cost=400000};
        rgds_frame_clock_init(&f.c,f.now);rgds_frame_clock_configure(&f.c,hz);
        for(unsigned i=0;i<100;i++){
            assert(rgds_frame_clock_step_runtime(&f.c,&ops,&runtime,&f));integrated_check(&f);
        }
        assert(f.ticks==100&&f.canonical==100&&f.presents==hz*5);
        assert(f.now<5050001000ULL&&f.pumps>=299&&f.pumps<=304&&!f.skipped);
        assert(f.peak_gap<35000000);
        /* A real uninterruptible host swap remains uninterruptible.
         * Confirm the next safe opportunities recover, do not loop
         * through all missed audio periods or accelerate logic. */
        f.once_swap_stall=240000000;
        uint64_t old_pumps=f.pumps,old_skips=f.skipped;
        for(unsigned i=0;i<3;i++){
            assert(rgds_frame_clock_step_runtime(&f.c,&ops,&runtime,&f));integrated_check(&f);
        }
        assert(!f.once_swap_stall&&f.skipped>old_skips&&f.pumps>old_pumps&&f.peak_gap>=240000000);
        assert(f.canonical==103);
        /* Sustained expensive mandatory work: optional draws are not
         * required to keep up, but no canonical or audio owner leaks. */
        f.draw_cost=24000000;f.swap_cost=18000000;
        uint64_t old_canonical=f.c.canonical_draws;
        for(unsigned i=0;i<12;i++){
            assert(rgds_frame_clock_step_runtime(&f.c,&ops,&runtime,&f));integrated_check(&f);
        }
        assert(f.c.canonical_draws-old_canonical==12);
        f.draw_cost=1000000;f.swap_cost=400000;
        for(unsigned i=0;i<60;i++){
            assert(rgds_frame_clock_step_runtime(&f.c,&ops,&runtime,&f));integrated_check(&f);
        }
        unsigned before=f.presents;uint64_t time=f.now;
        for(unsigned i=0;i<20;i++){
            assert(rgds_frame_clock_step_runtime(&f.c,&ops,&runtime,&f));integrated_check(&f);
        }
        assert(f.presents-before==hz&&f.now-time<1010000000u);
        if(hz>20){
            f.menu_on_draw=1;
            uint64_t before_owner=f.c.owner_interrupted_canonical;
            assert(rgds_frame_clock_step_runtime(&f.c,&ops,&runtime,&f));integrated_check(&f);
            assert(f.blocked&&f.c.owner_interrupted_canonical==before_owner+1);
            assert(f.pumps==f.after_owner_pumps);
            uint64_t skips=f.skipped;
            assert(rgds_frame_clock_step_runtime(&f.c,&ops,&runtime,&f));integrated_check(&f);
            assert(!f.blocked&&f.skipped==skips);
            f.menu_on_draw=1;f.resume_in_canonical=1;
            assert(rgds_frame_clock_step_runtime(&f.c,&ops,&runtime,&f));integrated_check(&f);
            assert(!f.blocked&&!f.resume_in_canonical&&f.skipped==skips);
        }
        printf("PASS: integrated %u Hz audio/video clock: nominal, 240 ms swap, sustained overload, recovery and owner isolation\n",hz);
    }
}
int main(void){test_integrated_audio_clock();struct RgdsFrameClock c;struct Fake f={.now=1000,.record_cost=1000000,.draw_cost=1000000};struct RgdsFrameOps o={now,wait_until,logic,pose,present,canonical_only,discard,NULL};rgds_frame_clock_init(&c,f.now);for(int i=0;i<20;i++)assert(rgds_frame_clock_step(&c,&o,&f));assert(f.now==1000001000&&c.logic_updates==20&&c.canonical_draws==20&&c.interpolated_draws==40&&c.swap_requests==60);double p95,p99;assert(rgds_frame_clock_percentiles(&c,&p95,&p99));printf("scheduler fixture: logic=%llu canonical=%llu interpolated=%llu requested_swaps=%llu synthetic draw intervals p95=%.3f p99=%.3f ms\n",(unsigned long long)c.logic_updates,(unsigned long long)c.canonical_draws,(unsigned long long)c.interpolated_draws,(unsigned long long)c.swap_requests,p95,p99);f.record_cost=40000000;assert(rgds_frame_clock_step(&c,&o,&f));assert(c.dropped_intermediates==2&&c.late_intermediates==2&&c.canonical_draws==21&&c.interpolated_draws==40);f.record_cost=1000000;f.reject=1;assert(rgds_frame_clock_step(&c,&o,&f));assert(c.dropped_intermediates==3&&c.rejected_intermediates==1&&c.canonical_draws==22&&c.interpolated_draws==41);puts("PASS: exact 20 Hz logic, requested poses 1/3,2/3,1, missed/rejected pose accounting without duplicate swaps");
    /* Learn measured blocking cost rather than waiting until the
     * completion deadline to begin every swap. */
    struct Fake g={.now=1000,.record_cost=2000000,.draw_cost=3000000,.swap_cost=4000000};
    rgds_frame_clock_init(&c,g.now);
    assert(rgds_frame_clock_step(&c,&o,&g));
    assert(c.timing.record_ns==2000000&&c.timing.draw_ns==9000000&&c.timing.swap_ns==12000000);
    assert(c.timing.wait_ns==27000000&&c.timing.overrun_updates==0&&c.timing.overrun_ns==0);
    assert(c.timing.draw_deadline_misses==0&&c.next_update_ns==50001000&&c.swap_requests==3);
    assert(c.swap_lead_ns==4000000&&c.timing.swap_deadline_misses==1&&c.timing.swap_late_ns==4000000);
    assert(rgds_frame_clock_swap_percentiles(&c,&p95,&p99)&&p95>16.66&&p95<16.67&&p99==p95);
    g.draw_cost=19000000;g.swap_cost=0;
    assert(rgds_frame_clock_step(&c,&o,&g));
    assert(c.timing.draw_deadline_misses>0&&c.canonical_draws==2);
    puts("PASS: separately attributed record/draw/wait/swap time, host swap intervals and update overruns");
    /* Reproduce the roughly 0.4ms host swap overhead in hardware issue #1.
     * After learning it, 100 updates complete in exactly five seconds,
     * with 300 real draws/presents and no accelerated logic catch-up. */
    struct Fake stable={.now=1000,.record_cost=1100000,.draw_cost=900000,.swap_cost=400000};
    rgds_frame_clock_init(&c,stable.now);
    for(int i=0;i<100;i++)assert(rgds_frame_clock_step(&c,&o,&stable));
    assert(stable.now==5000001000ULL&&stable.updates==100&&stable.presents==300);
    assert(c.logic_updates==100&&c.canonical_draws==100&&c.interpolated_draws==200&&c.dropped_intermediates==0);
    assert(c.timing.overrun_updates==0&&c.swap_lead_ns==400000);
    puts("PASS: measured 0.4ms swap cost no longer accumulates phase drift in deterministic timing fixture");
    /* A 4.5 ms synthetic swap exceeds the documented 4 ms lead cap.
     * Keep the cap, complete every canonical, and then return to nominal
     * swaps. Do not require a particular overrun/elapsed-time outcome:
     * this guards bounded scheduling and recovery, not the bad delay. */
    struct Integrated bounded={.now=1000,.due=1000,.draw_cost=1000000,.swap_cost=4500000};
    const struct RgdsFrameOps bounded_ops={integrated_now,integrated_wait,integrated_logic,
        integrated_draw,integrated_present,NULL,integrated_discard,integrated_hidden};
    const struct RgdsFrameRuntimeOps bounded_runtime={.service_audio=integrated_service,
        .budget_admission=1,.presentation_blocked=integrated_owner,.prepare_canonical=integrated_prepare};
    rgds_frame_clock_init(&bounded.c,bounded.now);rgds_frame_clock_configure(&bounded.c,60);
    for(int i=0;i<30;i++){
        assert(rgds_frame_clock_step_runtime(&bounded.c,&bounded_ops,&bounded_runtime,&bounded));
        integrated_check(&bounded);
    }
    assert(bounded.c.swap_lead_ns==4000000&&bounded.c.canonical_draws==30);
    bounded.swap_cost=400000;
    for(int i=0;i<70;i++){
        assert(rgds_frame_clock_step_runtime(&bounded.c,&bounded_ops,&bounded_runtime,&bounded));
        integrated_check(&bounded);
    }
    assert(bounded.ticks==100&&bounded.c.canonical_draws==100&&bounded.presents==300);
    assert(bounded.pumps>0&&bounded.peak_gap<35000000);
    puts("PASS: 4 ms lead cap under 4.5 ms swaps, canonical/audio accounting, no catch-up, and nominal-swap recovery");
    /* Capture policy is independent of overload: even a 40ms recording
     * still suppresses both intermediate poses for correctness. */
    struct Fake capture={.now=1000,.record_cost=40000000,.draw_cost=1000000,.capture=1};
    rgds_frame_clock_init(&c,capture.now);
    assert(rgds_frame_clock_step(&c,&o,&capture));
    assert(capture.presents==1&&capture.poses[1]==0&&capture.poses[2]==0&&capture.poses[3]==1);
    assert(c.suppressed_intermediates==2&&c.dropped_intermediates==2&&c.late_intermediates==0&&c.rejected_intermediates==0);
    capture.capture=0;capture.record_cost=1000000;
    assert(rgds_frame_clock_step(&c,&o,&capture));
    assert(c.swap_requests==4&&c.interpolated_draws==2&&c.canonical_draws==2);
    assert(c.dropped_intermediates==c.suppressed_intermediates+c.late_intermediates+c.rejected_intermediates);
    puts("PASS: canonical-only capture suppression distinguished from missed slots and rejected draws");
    for(unsigned hz=20;hz<=60;hz=hz==20?30:hz==30?60:61){
        struct Fake mode={.now=1000,.record_cost=1000000,.draw_cost=1000000};
        rgds_frame_clock_init(&c,mode.now);
        rgds_frame_clock_configure(&c,hz);
        for(int i=0;i<20;i++)assert(rgds_frame_clock_step(&c,&o,&mode));
        assert(mode.updates==20&&mode.presents==hz);
        assert(mode.poses[3]==20&&mode.discards==(hz==30?10:0));
        assert(mode.poses[1]==(hz==60?20:hz==30?10:0)&&mode.poses[2]==mode.poses[1]);
        for(unsigned i=0;i<hz;i++){
            uint64_t exact=(((uint64_t)i+1)*1000000000u+hz-1)/hz;
            assert(mode.deadlines[i]==1000+exact);
        }
    }
    puts("PASS: evenly spaced 20/30/60 Hz deadlines, no repeated poses, canonical depth render retained in 30 Hz mode");
    /* Resolution is deliberately not a clock input: exercise the two
     * requested display/rate pairs across a live transition and verify
     * that only presentation history/cadence is re-anchored. */
    struct Fake display_transition={.now=1000,.record_cost=1000000,.draw_cost=1000000};
    rgds_frame_clock_init(&c,display_transition.now);
    rgds_frame_clock_configure(&c,60); /* 480x360 */
    for(int i=0;i<10;i++)assert(rgds_frame_clock_step(&c,&o,&display_transition));
    assert(display_transition.updates==10&&display_transition.presents==30);
    uint64_t transition_epoch=c.presentation_epoch;
    rgds_frame_clock_resolution_changed(&c);
    rgds_frame_clock_configure(&c,30); /* 640x480 */
    assert(c.presentation_epoch==transition_epoch+2&&c.half_cadence==0);
    assert(!c.interval_count&&!c.swap_interval_count&&!c.swap_lead_valid);
    unsigned transition_swaps=display_transition.presents;
    for(int i=0;i<10;i++)assert(rgds_frame_clock_step(&c,&o,&display_transition));
    assert(display_transition.updates==20&&display_transition.presents-transition_swaps==15);
    assert(c.canonical_draws==20&&c.logic_updates==20);
    puts("PASS: synthetic 480x360/60 to 640x480/30 transition resets presentation history without changing 20 Hz logic");
    struct Fake paused={.now=1000,.record_cost=1000000,.draw_cost=1000000};
    rgds_frame_clock_init(&c,paused.now);
    rgds_frame_clock_configure(&c,30);
    assert(rgds_frame_clock_step(&c,&o,&paused));
    paused.resume_clock=&c;
    assert(rgds_frame_clock_step(&c,&o,&paused));
    assert(c.logic_updates==2&&paused.presents==2&&c.next_update_ns==2100001000u);
    assert(c.timing.record_ns==2000000&&c.timing.overrun_updates==0);
    assert(paused.deadlines[1]==2083334334u&&paused.discards==2);
    puts("PASS: closing settings re-anchors cadence without counting the pause as an overrun");

    /* A missed 30 Hz intermediate promotes the canonical. Capture must
     * still force its visible swap and reset half cadence; neither event
     * may trigger catch-up logic. */
    struct Fake mixed={.now=1000,.record_cost=40000000,.draw_cost=1000000};
    rgds_frame_clock_init(&c,mixed.now);
    rgds_frame_clock_configure(&c,30);
    assert(rgds_frame_clock_step(&c,&o,&mixed));
    assert(mixed.updates==1&&mixed.presents==1&&mixed.discards==0);
    assert(c.hidden_canonical==0&&c.visible_canonical_fallbacks==1&&
           c.canonical_draws==1&&c.late_intermediates==1);
    mixed.capture=1;mixed.record_cost=1000000;
    assert(rgds_frame_clock_step(&c,&o,&mixed));
    assert(mixed.updates==2&&mixed.presents==2&&mixed.discards==0);
    assert(c.suppressed_intermediates==1&&c.dropped_intermediates==2);
    assert(c.half_cadence==0&&mixed.deadlines[1]==100001000u);
    mixed.capture=0;
    assert(rgds_frame_clock_step(&c,&o,&mixed));
    assert(rgds_frame_clock_step(&c,&o,&mixed));
    assert(mixed.updates==4&&mixed.presents==5&&mixed.discards==1);
    assert(c.canonical_draws==4&&c.interpolated_draws==2&&c.hidden_canonical==1);
    assert(mixed.deadlines[0]==50001000u&&mixed.deadlines[2]==133334334u&&
           mixed.deadlines[3]==166667667u&&mixed.deadlines[4]==200001000u);
    assert(c.dropped_intermediates==c.suppressed_intermediates+c.late_intermediates+c.rejected_intermediates);
    puts("PASS: 30 Hz missed intermediate and canonical-only capture preserve depth, cadence and 20 Hz logic");
    struct Fake optimized={.now=1000,.record_cost=1000000,.draw_cost=1000000};
    struct RgdsFrameOps opt=o;opt.draw_hidden_canonical=hidden_draw;
    rgds_frame_clock_init(&c,optimized.now);rgds_frame_clock_configure(&c,30);
    for(int i=0;i<20;i++)assert(rgds_frame_clock_step(&c,&opt,&optimized));
    assert(optimized.hidden==10&&optimized.poses[3]==20&&optimized.presents==30&&optimized.discards==10);
    assert(c.hidden_canonical==10&&c.canonical_draws==20&&c.interpolated_draws==20&&c.logic_updates==20);
    for(unsigned i=0;i<30;i++)assert(optimized.deadlines[i]==1000+(((uint64_t)i+1)*1000000000u+29)/30);
    optimized.capture=1;
    assert(rgds_frame_clock_step(&c,&opt,&optimized));
    assert(optimized.hidden==10&&optimized.presents==31&&c.canonical_draws==21);
    puts("PASS: P2 hidden canonical callback, exact 30 Hz swaps and 20 Hz logic, capture remains visible");

    /* A resume posted outside logic must not rewind to an older
     * anchor, retain stale swap lead/percentiles, or count sleep as lag. */
    struct Fake resumed={.now=1000,.record_cost=1000000,.draw_cost=1000000,.swap_cost=4000000};
    rgds_frame_clock_init(&c,resumed.now);
    for(int i=0;i<4;i++)assert(rgds_frame_clock_step(&c,&o,&resumed));
    assert(c.swap_lead_valid&&c.swap_lead_ns==4000000&&c.swap_interval_count);
    unsigned old_swaps=resumed.presents;
    uint64_t anchor=resumed.now+2000000000u;
    rgds_frame_clock_resume(&c,anchor);
    assert(!c.swap_lead_valid&&!c.swap_lead_ns&&!c.swap_interval_count&&!c.interval_count);
    resumed.now=anchor+1000000;resumed.swap_cost=0;
    assert(rgds_frame_clock_step(&c,&o,&resumed));
    assert(resumed.presents==old_swaps+3&&c.late_updates==0);
    assert(c.next_update_ns==anchor+51000000u&&c.swap_lead_ns==0);
    assert(resumed.deadlines[old_swaps]==anchor+1000000u+16666667u);
    resumed.swap_cost=2000000;
    assert(rgds_frame_clock_step(&c,&o,&resumed));
    assert(c.swap_lead_valid&&c.swap_lead_ns>0);
    rgds_frame_clock_configure(&c,30);
    assert(!c.swap_lead_valid&&!c.swap_interval_count&&!c.interval_count);
    old_swaps=resumed.presents;
    assert(rgds_frame_clock_step(&c,&o,&resumed));
    assert(resumed.presents==old_swaps+1&&c.hidden_canonical==1);
    /* Rejected intermediate accounting and the original hidden
     * canonical path above remain independent of timeline reset. */
    puts("PASS: explicit resume and rate changes clear stale pacing history without rewind or catch-up logic");

    /* The new policy must be transparent at sustainable rates. No
     * callback cost, 20 logic updates and exact 20/30/60 presentations. */
    struct RgdsFrameRuntimeOps budget={.budget_admission=1};
    for(unsigned hz=20;hz<=60;hz=hz==20?30:hz==30?60:61){
        struct Fake normal={.now=1000,.record_cost=2000000,.draw_cost=2000000,.swap_cost=400000};
        rgds_frame_clock_init(&c,normal.now);rgds_frame_clock_configure(&c,hz);
        for(int i=0;i<20;i++)assert(rgds_frame_clock_step_runtime(&c,&opt,&budget,&normal));
        assert(normal.updates==20&&normal.presents==hz&&!c.budget_intermediates);
        assert(normal.poses[3]==20&&c.hidden_canonical==(hz==30?10:0));
    }
    /* A blocked swap is not interruptible. Test the actual first
     * safe boundary after it, without inventing that the stall vanished. */
    struct Fake overload={.now=1000,.record_cost=2000000,.draw_cost=3000000,.swap_cost=240000000,
                          .audio_due=1000,.service_cost=3000000};
    struct RgdsFrameRuntimeOps both={.service_audio=service_audio,.budget_admission=1};
    rgds_frame_clock_init(&c,overload.now);
    assert(rgds_frame_clock_step_runtime(&c,&opt,&both,&overload));
    assert(overload.poses[3]==1&&c.canonical_draws==1&&c.visible_swap_cost_ns==240000000);
    assert(overload.service_gap_peak>=240000000&&c.timing.audio_boundary_ns>0);
    unsigned first=overload.before_logic_pumps;
    overload.swap_cost=400000;
    assert(rgds_frame_clock_step_runtime(&c,&opt,&both,&overload));
    assert(overload.before_logic_pumps>first&&c.budget_intermediates>0);
    uint64_t old_skips=c.budget_intermediates,old_interpolated=c.interpolated_draws;
    for(int i=0;i<32;i++)assert(rgds_frame_clock_step_runtime(&c,&opt,&both,&overload));
    assert(c.logic_updates==34&&c.canonical_draws==34&&overload.poses[3]==34);
    assert(c.interpolated_draws>old_interpolated&&c.budget_intermediates>=old_skips);
    assert(c.dropped_intermediates==c.suppressed_intermediates+c.late_intermediates+
           c.rejected_intermediates+c.budget_intermediates);
    assert(c.swap_requests==c.canonical_draws+c.interpolated_draws);
    rgds_frame_clock_resolution_changed(&c);
    assert(!c.swap_cost_valid&&!c.draw_cost_valid&&!c.hidden_cost_valid);
    puts("PASS: exact sustainable cadence, audio service at first safe boundary, bounded optional admission and recovery after 240 ms synthetic swap stall");
    const unsigned starved_rates[]={20,30,60};
    for(unsigned ri=0;ri<sizeof starved_rates/sizeof starved_rates[0];ri++){
        for(int budget_enabled=0;budget_enabled<2;budget_enabled++){
            for(int reject=0;reject<2;reject++){
                struct Fake starved={.now=1000,.record_cost=reject?1000000:40000000,
                                     .draw_cost=1000000,.reject=reject};
                struct RgdsFrameRuntimeOps policy={.budget_admission=budget_enabled};
                unsigned rate=starved_rates[ri];
                rgds_frame_clock_init(&c,starved.now);rgds_frame_clock_configure(&c,rate);
                assert(rgds_frame_clock_step_runtime(&c,&opt,&policy,&starved));
                assert(c.canonical_draws==1&&starved.poses[3]==1&&c.hidden_canonical==0);
                assert(!starved.hidden&&!starved.discards);
                assert(c.visible_canonical_fallbacks==(rate==30));
                assert(c.swap_requests==(rate==60&&reject?2u:1u));
                assert(c.dropped_intermediates==(rate==60&&!reject?2u:rate==20?0u:1u));
                assert(c.dropped_intermediates==c.suppressed_intermediates+c.late_intermediates+
                       c.rejected_intermediates+c.budget_intermediates);
                if(reject)assert(c.rejected_intermediates==(rate==20?0u:1u));
                else assert(c.late_intermediates==(rate==60?2u:rate==30?1u:0u));
                if(rate==30){
                    starved.record_cost=1000000;starved.reject=0;
                    assert(rgds_frame_clock_step_runtime(&c,&opt,&policy,&starved));
                    assert(rgds_frame_clock_step_runtime(&c,&opt,&policy,&starved));
                    assert(c.canonical_draws==3&&c.swap_requests==4&&c.hidden_canonical==1);
                    assert(c.visible_canonical_fallbacks==1);
                }
            }
        }
    }
    puts("PASS: 20/30/60 Hz delayed or rejected intermediates, 30 Hz canonical fallback with budget off/on, and nominal recovery");

    /* Expiration is a whole-slot miss, not merely missing the
     * requested completion deadline by a few microseconds. Test
     * both the draw and post-audio/event wait boundaries, at both
     * rates. A 30 Hz cycle must promote its canonical on expiration. */
    for(unsigned rate=30;rate<=60;rate+=30)for(int during_wait=0;during_wait<2;during_wait++){
        struct Fake stale={.now=1000,.record_cost=1000000,.draw_cost=1000000,.swap_cost=400000};
        if(during_wait)stale.wait_extra_after_pose=40000000;
        else stale.first_optional_extra=50000000;
        rgds_frame_clock_init(&c,stale.now);rgds_frame_clock_configure(&c,rate);
        assert(rgds_frame_clock_step_runtime(&c,&opt,&budget,&stale));
        assert(c.logic_updates==1&&c.canonical_draws==1&&c.interpolated_draws==1);
        assert(c.expired_drawn_before_wait==(unsigned)!during_wait);
        assert(c.expired_drawn_after_wait==(unsigned)during_wait);
        assert(c.swap_requests==1&&stale.presents==1&&stale.discards==1);
        assert(stale.poses[3]==1&&!stale.hidden&&!c.hidden_canonical);
        assert(c.visible_canonical_fallbacks==(rate==30));
        assert(c.dropped_intermediates==(rate==60));
        assert(c.swap_requests+c.hidden_canonical+c.expired_drawn_before_wait+
               c.expired_drawn_after_wait==c.canonical_draws+c.interpolated_draws);
        uint64_t past=c.expired_drawn_before_wait+c.expired_drawn_after_wait;
        for(int i=0;i<32;i++)assert(rgds_frame_clock_step_runtime(&c,&opt,&budget,&stale));
        assert(c.logic_updates==33&&c.canonical_draws==33);
        assert(c.expired_drawn_before_wait+c.expired_drawn_after_wait==past);
        assert(c.interpolated_draws>1);
        assert(c.swap_requests+c.hidden_canonical+past==c.canonical_draws+c.interpolated_draws);
    }
    struct Fake minor={.now=1000,.record_cost=1000000,.draw_cost=1000000,
                      .first_optional_extra=16000000};
    rgds_frame_clock_init(&c,minor.now);
    assert(rgds_frame_clock_step_runtime(&c,&opt,&budget,&minor));
    assert(c.timing.draw_deadline_misses>0&&minor.presents>=2);
    assert(!c.expired_drawn_before_wait&&!c.expired_drawn_after_wait);
    struct Fake reference={.now=1000,.record_cost=1000000,.draw_cost=1000000,
                          .first_optional_extra=50000000};
    rgds_frame_clock_init(&c,reference.now);
    assert(rgds_frame_clock_step(&c,&opt,&reference));
    assert(reference.presents==2&&!reference.discards&&!c.expired_drawn_before_wait);
    struct Fake stop={.now=1000,.record_cost=1000000,.draw_cost=1000000,.wait_fail_after_pose=1};
    rgds_frame_clock_init(&c,stop.now);
    assert(!rgds_frame_clock_step_runtime(&c,&opt,&budget,&stop));
    assert(stop.discards==1&&!stop.presents);
    puts("PASS: whole-slot expiration before/after wait, canonical promotion, exact draw/swap partition, small misses retained and recovery");
    /* Contrast pre-swap expiration with a host swap callback that already
     * started on the 30 Hz tick that normally hides its canonical. The
     * submitted intermediate cannot expire; it completes late, canonical
     * draw/discard side effects still occur hidden, and the next update is
     * anchored at completion without catch-up bursts. Admission off/on
     * share the stall tick; with admission on the learned stall rejects
     * the following optional pose, while off keeps the optional schedule. */
    for(int budget_enabled=0;budget_enabled<2;budget_enabled++){
        struct Fake stalled={.now=1000,.record_cost=1000000,.draw_cost=1000000,
                             .swap_cost=240000000};
        struct RgdsFrameRuntimeOps stall_policy={.budget_admission=budget_enabled};
        rgds_frame_clock_init(&c,stalled.now);rgds_frame_clock_configure(&c,30);
        assert(rgds_frame_clock_step_runtime(&c,&opt,&stall_policy,&stalled));
        assert(stalled.updates==1&&c.logic_updates==1);
        assert(stalled.poses[2]==1&&stalled.poses[3]==1&&stalled.hidden==1);
        assert(stalled.presents==1&&c.swap_requests==1&&stalled.discards==1);
        assert(c.canonical_draws==1&&c.interpolated_draws==1&&c.hidden_canonical==1);
        assert(!c.visible_canonical_fallbacks&&!c.dropped_intermediates);
        assert(!c.expired_drawn_before_wait&&!c.expired_drawn_after_wait);
        assert(c.timing.swap_deadline_misses==1&&c.timing.swap_late_ns>0);
        assert(c.swap_lead_ns==4000000);
        if(budget_enabled){
            assert(c.draw_cost_valid&&c.swap_cost_valid&&c.hidden_cost_valid);
            assert(c.visible_draw_cost_ns==stalled.draw_cost&&
                   c.visible_swap_cost_ns==stalled.swap_cost&&
                   c.hidden_draw_cost_ns==stalled.draw_cost/2);
        }else{
            assert(!c.draw_cost_valid&&!c.swap_cost_valid&&!c.hidden_cost_valid);
        }
        uint64_t anchored=stalled.now;
        assert(stalled.deadlines[0]<anchored);
        assert(c.next_update_ns==anchored&&c.timing.overrun_updates==1);
        assert(c.timing.overrun_ns>0);
        /* The next update waits for this anchor without replaying missed
         * logic. Off runs the visible pose1 intermediate and canonical.
         * On, the learned 240ms swap cost rejects pose1; canonical still
         * completes visibly with no fallback counter change. */
        stalled.swap_cost=400000;
        assert(rgds_frame_clock_step_runtime(&c,&opt,&stall_policy,&stalled));
        assert(stalled.updates==2&&c.logic_updates==2);
        assert(stalled.poses[2]==1&&stalled.poses[3]==2);
        assert(stalled.hidden==1&&stalled.discards==1);
        assert(c.canonical_draws==2&&c.hidden_canonical==1);
        assert(!c.visible_canonical_fallbacks);
        assert(c.timing.overrun_updates==1);
        assert(c.next_update_ns==anchored+50000000u);
        if(budget_enabled){
            assert(stalled.poses[1]==0&&stalled.presents==2&&c.swap_requests==2);
            assert(c.interpolated_draws==1&&c.budget_intermediates==1);
            assert(c.dropped_intermediates==1);
        }else{
            assert(stalled.poses[1]==1&&stalled.presents==3&&c.swap_requests==3);
            assert(c.interpolated_draws==2&&!c.budget_intermediates);
            assert(!c.dropped_intermediates);
        }
        assert(stalled.deadlines[stalled.presents-1]>anchored);
        assert(stalled.deadlines[stalled.presents-1]<c.next_update_ns);
        /* One more 30 Hz cycle: off presents the optional pose then hides
         * canonical; on repeats the budget skip and promotes canonical. */
        uint64_t next_base=c.next_update_ns;
        assert(rgds_frame_clock_step_runtime(&c,&opt,&stall_policy,&stalled));
        assert(stalled.updates==3&&c.logic_updates==3);
        assert(c.canonical_draws==3&&c.timing.overrun_updates==1);
        assert(c.next_update_ns==next_base+50000000u);
        if(budget_enabled){
            assert(stalled.poses[2]==1&&stalled.poses[3]==3&&stalled.hidden==1);
            assert(stalled.discards==1&&c.interpolated_draws==1);
            assert(stalled.presents==3&&c.swap_requests==3);
            assert(c.hidden_canonical==1&&c.visible_canonical_fallbacks==1);
            assert(c.budget_intermediates==2&&c.dropped_intermediates==2);
        }else{
            assert(stalled.poses[2]==2&&stalled.poses[3]==3&&stalled.hidden==2);
            assert(stalled.discards==2&&c.interpolated_draws==3);
            assert(stalled.presents==4&&c.swap_requests==4);
            assert(c.hidden_canonical==2&&!c.visible_canonical_fallbacks);
            assert(!c.budget_intermediates&&!c.dropped_intermediates);
        }
        assert(c.dropped_intermediates==c.suppressed_intermediates+c.late_intermediates+
               c.rejected_intermediates+c.budget_intermediates);
    }
    puts("PASS: entered 30 Hz host swap stall keeps hidden canonical side effects, anchors next logic and distinguishes admission off/on");
    struct RgdsFrameRuntimeOps owners={.budget_admission=1,.presentation_blocked=pending_owner,
                                      .prepare_canonical=prepare_owner};
    /* Owner arrives after logic, during draw, or during wait. Canonical
     * capture and required depth still complete; zero stale swaps.
     * At 30 Hz the normally hidden canonical must produce a complete
     * image for the menu owner instead of a second stale composition. */
    for(unsigned rate=30;rate<=60;rate+=30)for(int when=0;when<3;when++){
        unsigned optional=rate==30?2:1;
        struct Fake f={.now=1000,.record_cost=1000000,.draw_cost=1000000,.swap_cost=400000};
        f.block_after_logic=when==0;
        f.block_on_draw_pose=when==1?optional:0;
        f.block_on_wait_pose=when==2?optional:0;
        rgds_frame_clock_init(&c,f.now);rgds_frame_clock_configure(&c,rate);
        assert(rgds_frame_clock_step_runtime(&c,&opt,&owners,&f));
        assert(f.prepare_calls==1&&f.updates==1&&f.poses[3]==1);
        assert(!f.presents&&!f.hidden&&!c.hidden_canonical);
        assert(c.owner_interrupted_canonical==1);
        assert(c.owner_interrupted_intermediates==(when!=0));
        assert(c.owner_skips==(rate==30?1u:2u)-(when!=0));
        assert(c.owner_skips==c.suppressed_intermediates);
        assert(c.canonical_draws==1&&c.interpolated_draws==(when!=0));
        assert(f.discards==1u+(when!=0));
        assert(!c.expired_drawn_before_wait&&!c.expired_drawn_after_wait);
        f.blocked=0;
        rgds_frame_clock_resume(&c,f.now+2000000000u);
        f.now+=2000000000u;
        assert(rgds_frame_clock_step_runtime(&c,&opt,&owners,&f));
        assert(f.updates==2&&c.canonical_draws==2&&f.presents==(rate==30?1u:3u));
    }
    /* Pending suspend during an intermediate wait: restore context
     * without an intermediate or direct resume swap, then draw and
     * present only the new mandatory canonical. Reanchor, no catch-up. */
    struct Fake interrupted={.now=1000,.record_cost=1000000,.draw_cost=1000000,
                             .block_on_wait_pose=2,.restore_clock=&c};
    rgds_frame_clock_init(&c,interrupted.now);rgds_frame_clock_configure(&c,30);
    assert(rgds_frame_clock_step_runtime(&c,&opt,&owners,&interrupted));
    assert(interrupted.updates==1&&interrupted.poses[3]==1&&interrupted.presents==1);
    assert(interrupted.discards==1&&c.owner_interrupted_intermediates==1&&!c.owner_interrupted_canonical);
    assert(!c.hidden_canonical&&!c.resume_at_ns&&c.timing.owner_boundary_ns==2000000000u);
    assert(!c.timing.overrun_updates&&!c.late_updates&&c.presentation_epoch==2);
    assert(rgds_frame_clock_step_runtime(&c,&opt,&owners,&interrupted));
    assert(interrupted.updates==2&&c.canonical_draws==2&&interrupted.presents==2);
    /* Capture-only updates still complete their canonical under menu
     * ownership. A newly requested owner during canonical wait must
     * not turn a successful draw into an old accepted swap. */
    struct Fake cap={.now=1000,.record_cost=1000000,.draw_cost=1000000,
                     .capture=1,.block_on_wait_pose=3};
    rgds_frame_clock_init(&c,cap.now);
    assert(rgds_frame_clock_step_runtime(&c,&opt,&owners,&cap));
    assert(cap.poses[3]==1&&!cap.presents&&cap.discards==1);
    assert(c.canonical_draws==1&&c.suppressed_intermediates==2&&!c.owner_skips&&c.owner_interrupted_canonical==1);
    puts("PASS: pending owner blocks obsolete swaps, canonical side effects preserved, mid-record resume without direct swap and cadence reanchored");
    /* An owner arising in the final audio boundary must be seen by
     * canonical preparation, not by a second event poll after restore. */
    struct Fake last_boundary={.now=1000,.record_cost=1000000,.draw_cost=1000000,
                               .capture=1,.block_in_canonical_audio=1,.restore_clock=&c};
    struct RgdsFrameRuntimeOps owner_audio=owners;
    owner_audio.service_audio=service_audio;
    rgds_frame_clock_init(&c,last_boundary.now);
    assert(rgds_frame_clock_step_runtime(&c,&opt,&owner_audio,&last_boundary));
    assert(last_boundary.prepare_calls==1&&!last_boundary.blocked&&!last_boundary.restore_clock);
    assert(last_boundary.poses[3]==1&&last_boundary.presents==1&&c.logic_updates==1);
    assert(c.timing.owner_boundary_ns==2000000000u&&!c.timing.overrun_updates);
    puts("PASS: canonical restore is last boundary after audio; no draw on newly detected suspension");
    struct RgdsStallSpan span={0};
    rgds_stall_note(&span,100,99,1,0,0);
    rgds_stall_note(&span,100,100,2,0,0);
    assert(span.calls==2&&span.invalid==1&&span.peak_tick==2);
    rgds_stall_note(&span,0,RGDS_STALL_SLOT_NS,3,1,0);
    rgds_stall_note(&span,0,RGDS_STALL_UPDATE_NS,4,3,1);
    rgds_stall_note(&span,0,RGDS_STALL_LONG_NS,5,3,0);
    rgds_stall_note(&span,1,RGDS_STALL_LONG_NS+1,6,2,0);
    assert(span.calls==6&&span.invalid==1&&span.ge_slot==4&&span.ge_update==3&&span.ge_long==2);
    assert(span.peak_ns==RGDS_STALL_LONG_NS&&span.peak_tick==5&&span.peak_pose==3&&!span.peak_hidden);
    assert(span.total_ns==RGDS_STALL_SLOT_NS+RGDS_STALL_UPDATE_NS+2*RGDS_STALL_LONG_NS);
    struct Fake stalls={.now=1000,.record_cost=18000000,.draw_cost=52000000,.swap_cost=105000000};
    rgds_frame_clock_init(&c,stalls.now);rgds_frame_clock_configure(&c,20);
    assert(rgds_frame_clock_step_runtime(&c,&opt,&budget,&stalls));
    assert(c.record_stall.calls==1&&c.record_stall.ge_slot==1&&!c.record_stall.ge_update);
    assert(c.draw_stall.calls==1&&c.draw_stall.ge_update==1&&c.draw_stall.peak_pose==3);
    assert(c.swap_stall.calls==1&&c.swap_stall.ge_long==1&&c.swap_stall.peak_tick==1);
    assert(c.record_stall.total_ns==c.timing.record_ns&&c.draw_stall.total_ns==c.timing.draw_ns&&
           c.swap_stall.total_ns==c.timing.swap_ns);
    puts("PASS: bounded host stall spans, exact thresholds, invalid clock and earliest peak, no change to scheduler");
    return 0;
}
