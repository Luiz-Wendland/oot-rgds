#include "frame_clock.h"
#include <string.h>
#include <stdlib.h>
#define UPDATE_NS UINT64_C(50000000)
/* A bounded quarter-slot lead compensates measured host swap overhead.
 * Do not guess panel phase or assume a swap blocks for an entire vblank. */
#define MAX_SWAP_LEAD_NS UINT64_C(4000000)
#define MAX_COST_SAMPLE_NS UINT64_C(250000000)
void rgds_frame_clock_init(struct RgdsFrameClock *c,uint64_t start){
    memset(c,0,sizeof *c);c->next_update_ns=start;c->present_hz=60;
}
static void reset_presentation_history(struct RgdsFrameClock *c){
    c->presentation_epoch++;
    c->last_draw_ns=c->last_swap_ns=0;
    c->interval_count=c->interval_cursor=c->swap_interval_count=c->swap_interval_cursor=0;
    c->swap_lead_ns=0;c->swap_lead_valid=0;
    c->visible_draw_cost_ns=c->visible_swap_cost_ns=c->hidden_draw_cost_ns=0;
    c->draw_cost_valid=c->swap_cost_valid=c->hidden_cost_valid=0;
}
void rgds_frame_clock_resolution_changed(struct RgdsFrameClock *c){
    reset_presentation_history(c);c->half_cadence=0;
}
void rgds_frame_clock_configure(struct RgdsFrameClock *c,unsigned present_hz){
    if(c->present_hz==present_hz||(present_hz!=20&&present_hz!=30&&present_hz!=60))return;
    c->present_hz=present_hz;c->half_cadence=0;
    reset_presentation_history(c);
}
void rgds_frame_clock_resume(struct RgdsFrameClock *c,uint64_t now){
    c->resume_at_ns=now;c->half_cadence=0;
    reset_presentation_history(c);
}
static void count_draw(struct RgdsFrameClock *c,uint64_t now,int canonical){
    if(canonical)c->canonical_draws++;else c->interpolated_draws++;
    if(c->last_draw_ns&&now>=c->last_draw_ns){c->intervals_ns[c->interval_cursor]=now-c->last_draw_ns;c->interval_cursor=(c->interval_cursor+1)%4096;if(c->interval_count<4096)c->interval_count++;}
    c->last_draw_ns=now;
}
static uint64_t elapsed(uint64_t before,uint64_t after){return after>=before?after-before:0;}
static int timed_wait(struct RgdsFrameClock *c,const struct RgdsFrameOps *o,void *ctx,uint64_t deadline){
    uint64_t before=o->now_ns(ctx);int ok=o->wait_until(ctx,deadline);
    c->timing.wait_ns+=elapsed(before,o->now_ns(ctx));return ok;
}
static void count_swap(struct RgdsFrameClock *c,uint64_t now){
    if(c->last_swap_ns&&now>=c->last_swap_ns){
        c->swap_intervals_ns[c->swap_interval_cursor]=now-c->last_swap_ns;
        c->swap_interval_cursor=(c->swap_interval_cursor+1)%4096;
        if(c->swap_interval_count<4096)c->swap_interval_count++;
    }
    c->last_swap_ns=now;c->swap_requests++;
}
static int service_boundary(struct RgdsFrameClock *c,const struct RgdsFrameOps *o,
    const struct RgdsFrameRuntimeOps *r,void *ctx,enum RgdsFrameBoundary where){
    if(!r||!r->service_audio)return 1;
    uint64_t before=o->now_ns(ctx);
    int ok=r->service_audio(ctx,where);
    c->timing.audio_boundary_ns+=elapsed(before,o->now_ns(ctx));
    return ok;
}
/* Host-only estimates, not GPU timestamps. Fast increase after a stall,
 * slower decrease when subsequent complete poses get cheaper. Bounds
 * prevent an outlier or clock discontinuity poisoning the budget forever. */
static void learn_cost(uint64_t *cost,unsigned *valid,uint64_t sample){
    if(sample>MAX_COST_SAMPLE_NS)sample=MAX_COST_SAMPLE_NS;
    if(!*valid||sample>=*cost)*cost=sample;
    else *cost=(3*(*cost)+sample)/4;
    *valid=1;
}
static int admit_optional(const struct RgdsFrameClock *c,uint64_t now,uint64_t deadline,int hidden){
    if(!c->draw_cost_valid||!c->swap_cost_valid)return 1; /* learn on complete work */
    if(now>=deadline||deadline>c->next_update_ns)return 0;
    uint64_t draw=c->visible_draw_cost_ns,swap=c->visible_swap_cost_ns;
    uint64_t room=deadline-now;
    if(draw>room||swap>room-draw)return 0;
    /* Account for scheduled wait before swap, plus the actual (uncapped)
     * learned host cost. Reserve the mandatory canonical operation.
     * A hidden canonical has no compose/swap; fall back to visible
     * draw cost until a hidden sample exists. */
    uint64_t lead=c->swap_lead_ns<room?c->swap_lead_ns:room;
    uint64_t to_submit=room-lead;
    if(draw>to_submit)to_submit=draw;
    uint64_t used=to_submit+swap;
    uint64_t left=c->next_update_ns-now;
    uint64_t reserve=hidden?(c->hidden_cost_valid?c->hidden_draw_cost_ns:draw):draw+swap;
    return used<=left&&reserve<=left-used;
}
static int owner_pending(const struct RgdsFrameRuntimeOps *r,void *ctx){
    return r&&r->presentation_blocked&&r->presentation_blocked(ctx);
}
static void discard_for_owner(struct RgdsFrameClock *c,const struct RgdsFrameOps *o,
    void *ctx,unsigned pose){
    o->discard(ctx);
    if(pose==3)c->owner_interrupted_canonical++;
    else c->owner_interrupted_intermediates++;
}
int rgds_frame_clock_step_runtime(struct RgdsFrameClock *c,const struct RgdsFrameOps *o,
    const struct RgdsFrameRuntimeOps *runtime,void *ctx){
    if(!c||!o||!o->now_ns||!o->wait_until||!o->logic_and_record||!o->draw_pose||!o->present)return 0;
    if(runtime&&runtime->presentation_blocked&&!o->discard)return 0;
    uint64_t base=c->next_update_ns,now=o->now_ns(ctx);
    /* An explicit resume may have been published before this call.
     * Do not charge intentional suspended wall time as late logic. */
    if(c->resume_at_ns>base)base=c->resume_at_ns;
    if(now>base){if(now-base>=UPDATE_NS)c->late_updates+=(now-base)/UPDATE_NS;base=now;}
    else if(!timed_wait(c,o,ctx,base))return 0;
    if(!service_boundary(c,o,runtime,ctx,RGDS_BEFORE_LOGIC))return 0;
    now=o->now_ns(ctx);if(now>base)base=now;
    if(base>UINT64_MAX-UPDATE_NS)return 0;
    c->next_update_ns=base+UPDATE_NS;
    uint64_t before=o->now_ns(ctx);int ok=o->logic_and_record(ctx);
    if(c->resume_at_ns>before)before=c->resume_at_ns;
    uint64_t record_end=o->now_ns(ctx);
    c->timing.record_ns+=elapsed(before,record_end);
    rgds_stall_note(&c->record_stall,before,record_end,c->logic_updates+1,0,0);
    if(!ok)return 0;
    c->logic_updates++;
    if(c->resume_at_ns){
        /* Resume during logic may move the anchor forward. A resume
         * posted before logic cannot rewind an already newer base. */
        if(c->resume_at_ns>base)base=c->resume_at_ns;
        c->resume_at_ns=0;
        if(base>UINT64_MAX-UPDATE_NS)return 0;
        c->next_update_ns=base+UPDATE_NS;
    }
    int canonical_only=o->canonical_only&&o->canonical_only(ctx);
    /* At 30 Hz the deadlines over two 50 ms updates are 33⅓, 66⅔
     * and 100 ms, i.e. 2/3 of the first record and 1/3, 1 of the next.
     * The unpresented canonical frame still supplies depth to game logic. */
    int thirty=c->present_hz==30;
    int hide_canonical=thirty&&!c->half_cadence&&!canonical_only;
    unsigned intermediate=thirty?(c->half_cadence?1:2):0;
    if(hide_canonical&&!o->discard)return 0;
    if(thirty)c->half_cadence=canonical_only?0:!c->half_cadence;
    int presented_intermediate=0;
    for(unsigned pose=1;pose<=3;pose++){
        /* No catch-up bursts, no duplicate-frame substitution. If the
         * prior pose/logic consumed its slot, keep the canonical pose. */
        uint64_t deadline=base+(UPDATE_NS*pose+2)/3;
        if(pose<3&&(c->present_hz==20||(thirty&&pose!=intermediate)))continue;
        if(pose<3&&canonical_only){c->dropped_intermediates++;c->suppressed_intermediates++;continue;}
        /* Even if an optional draw would otherwise fit its deadline,
         * do not start it when a different presentation owner is due.
         * The canonical record still needs to complete for game RAM
         * captures, preview and depth. Never run the menu mid-record. */
        int owner=owner_pending(runtime,ctx);
        if(!service_boundary(c,o,runtime,ctx,RGDS_BEFORE_POSE))return 0;
        if(pose==3&&runtime&&runtime->prepare_canonical){
            /* Restore last: event/audio work must not discover a
             * fresh suspension between restore and the required draw. */
            uint64_t restore_start=o->now_ns(ctx);
            ok=runtime->prepare_canonical(ctx);
            c->timing.owner_boundary_ns+=elapsed(restore_start,o->now_ns(ctx));
            if(!ok)return 0;
            if(ok==2)owner=1;
            if(c->resume_at_ns){
                if(c->resume_at_ns>base)base=c->resume_at_ns;
                c->resume_at_ns=0;
                if(base>UINT64_MAX-UPDATE_NS)return 0;
                c->next_update_ns=base+UPDATE_NS;
                deadline=c->next_update_ns;
                /* The restored context needs a complete new stack,
                 * not a replay of a pre-suspend composition. */
                owner=1;
            }
        }else owner=owner_pending(runtime,ctx)||owner;
        now=o->now_ns(ctx);
        if(pose<3&&owner){
            c->dropped_intermediates++;c->suppressed_intermediates++;c->owner_skips++;continue;
        }
        if(pose==3&&owner)hide_canonical=0;
        if(pose<3&&now>=deadline){c->dropped_intermediates++;c->late_intermediates++;continue;}
        if(pose<3&&runtime&&runtime->budget_admission&&!admit_optional(c,now,deadline,hide_canonical)){
            c->dropped_intermediates++;c->budget_intermediates++;continue;
        }
        /* At 30 Hz a hidden canonical is safe for visual cadence only
         * when the scheduled intermediate really was presented. If it
         * was missed/rejected, present the required canonical instead.
         * No repeated frame, no second canonical render, no extra queue.
         * Reference policy remains unchanged. */
        if(pose==3&&hide_canonical&&runtime&&runtime->budget_admission&&!presented_intermediate){
            hide_canonical=0;c->visible_canonical_fallbacks++;
        }
        before=now;
        ok=pose==3&&hide_canonical&&o->draw_hidden_canonical?
            o->draw_hidden_canonical(ctx):o->draw_pose(ctx,pose,3);
        now=o->now_ns(ctx);
        c->timing.draw_ns+=elapsed(before,now);
        rgds_stall_note(&c->draw_stall,before,now,c->logic_updates,pose,
                       pose==3&&hide_canonical&&o->draw_hidden_canonical);
        if(!ok){if(pose<3){c->dropped_intermediates++;c->rejected_intermediates++;continue;}c->failed_canonical++;return 0;}
        if(runtime&&runtime->budget_admission){
            if(pose==3&&hide_canonical&&o->draw_hidden_canonical)
                learn_cost(&c->hidden_draw_cost_ns,&c->hidden_cost_valid,elapsed(before,now));
            else if(!(pose==3&&hide_canonical))
                learn_cost(&c->visible_draw_cost_ns,&c->draw_cost_valid,elapsed(before,now));
        }
        if(pose==3&&hide_canonical){
            c->canonical_draws++;c->hidden_canonical++;
            o->discard(ctx);
            continue;
        }
        if(now>deadline)c->timing.draw_deadline_misses++;
        count_draw(c,now,pose==3);
        /* The new owner may have arrived during the actual draw.
         * Consume the pending composition; preserve its completed
         * render/capture accounting. Menu/resume compose for themselves. */
        if(owner_pending(runtime,ctx)){
            discard_for_owner(c,o,ctx,pose);continue;
        }
        now=o->now_ns(ctx);
        /* A small miss is not a reason to throw away useful work. Only
         * suppress an already composed optional pose when actual time
         * has crossed the NEXT eligible slot (or mandatory 50 ms logic
         * boundary). The draw still counts, and its cost still trains
         * admission. No cancellation of submitted GPU commands. */
        int can_expire=pose<3&&runtime&&runtime->budget_admission&&o->discard;
        uint64_t expires=thirty||pose==2?c->next_update_ns:
            base+(2*UPDATE_NS+2)/3;
        if(can_expire&&now>=expires){
            o->discard(ctx);c->expired_drawn_before_wait++;continue;
        }
        /* The old loop waited until the deadline before STARTING swap.
         * Even a 0.4 ms blocking call then delayed every canonical update.
         * Aim at the completion deadline using prior measured host cost;
         * the next logic update still cannot start before base + 50 ms. */
        uint64_t submit_at=deadline-c->swap_lead_ns;
        if(!timed_wait(c,o,ctx,submit_at)){
            if(o->discard)o->discard(ctx);
            return 0;
        }
        if(owner_pending(runtime,ctx)){
            discard_for_owner(c,o,ctx,pose);continue;
        }
        before=o->now_ns(ctx);
        /* Audio or event work can consume the rest of the slot during
         * wait. Recheck at the last safe host boundary, not after swap.
         * Canonical draw/swap and capture contracts are untouched. */
        if(can_expire&&before>=expires){
            o->discard(ctx);c->expired_drawn_after_wait++;continue;
        }
        ok=o->present(ctx);now=o->now_ns(ctx);
        uint64_t cost=elapsed(before,now);
        c->timing.swap_ns+=cost;
        rgds_stall_note(&c->swap_stall,before,now,c->logic_updates,pose,0);
        if(!ok)return 0;
        if(runtime&&runtime->budget_admission)
            learn_cost(&c->visible_swap_cost_ns,&c->swap_cost_valid,cost);
        if(now>deadline){
            c->timing.swap_deadline_misses++;
            c->timing.swap_late_ns+=now-deadline;
        }
        uint64_t sample=cost>MAX_SWAP_LEAD_NS?MAX_SWAP_LEAD_NS:cost;
        if(!c->swap_lead_valid){c->swap_lead_ns=sample;c->swap_lead_valid=1;}
        else c->swap_lead_ns=(3*c->swap_lead_ns+sample+2)/4;
        count_swap(c,now);
        if(pose<3)presented_intermediate=1;
    }
    /* A slow update must never speed up subsequent game logic. */
    now=o->now_ns(ctx);
    if(now>c->next_update_ns){
        c->timing.overrun_updates++;c->timing.overrun_ns+=now-c->next_update_ns;
        c->next_update_ns=now;
    }
    return 1;
}
int rgds_frame_clock_step(struct RgdsFrameClock *c,const struct RgdsFrameOps *o,void *ctx){
    return rgds_frame_clock_step_runtime(c,o,NULL,ctx);
}
static int cmp(const void *a,const void *b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return x<y?-1:x>y;}
static int percentiles(const uint64_t *values,size_t n,double *p95,double *p99){
    if(!values||!p95||!p99||!n||n>4096)return 0;
    uint64_t ordered[4096];memcpy(ordered,values,n*sizeof *ordered);qsort(ordered,n,sizeof *ordered,cmp);
    *p95=ordered[(95*n+99)/100-1]/1e6;*p99=ordered[(99*n+99)/100-1]/1e6;return 1;
}
int rgds_frame_clock_percentiles(const struct RgdsFrameClock *c,double *p95,double *p99){
    return c&&percentiles(c->intervals_ns,c->interval_count,p95,p99);
}
int rgds_frame_clock_swap_percentiles(const struct RgdsFrameClock *c,double *p95,double *p99){
    return c&&percentiles(c->swap_intervals_ns,c->swap_interval_count,p95,p99);
}
