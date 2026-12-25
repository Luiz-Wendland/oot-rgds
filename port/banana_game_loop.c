#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <PR/gbi.h>
#include "ultra64/sptask.h"
#include "native_frame_record.h"
#include "banana_platform.h"
#include "gfx_rgds_gles.h"
#include "frame_clock.h"
#include "runtime_audio.h"
#include "runtime_telemetry.h"
#include "rgds_settings.h"
#include "platform_settings.h"
#include "rgds_autosave.h"
#include "rgds_panel.h"
#include "native_diag.h"
#include "runtime_capture.h"
#include "logic_trace_timing.h"
#include "p3_diag.h"

/* Actual donor scheduler/Graph_Update boundary. No emulator, no 3DS
 * opaque OSTask copies. All game/mixer submissions are on this thread. */
extern uint32_t gPortPerfAudioUnderruns,gPortPerfAudioDrops;
extern void Port3ds_PumpInput(void);
uint64_t PortRgds_MonotonicNs(void);
#include "native_sram.h"
extern void Audio_PortEnsureNullChannels(void);
extern void PortAudio_RunTask(OSTask *task);
extern void gfx_handle_events(void);
volatile unsigned char gPortProf;
static struct RgdsFrameClock clock_state;
static struct RgdsRuntimeAudio audio;
static uint64_t last_mode_epoch;
static int audio_first=1,budget_admission=0,last_resolution=-1,last_mode_rate=-1;
static int initialized,failed,in_update,recorded,task_count;
static unsigned audio_tasks;
static unsigned diag_last_pose;
static uint64_t diag_swap_seq;
static struct RgdsCaptureState captures;
static int input_trace_active;
static uint64_t input_trace_record_ns;
static struct RgdsLogicTracePhases input_trace_phases;
/* Input tracing is sampled once at entry. Without it, phase instrumentation
 * adds no clock reads. The measured intervals are disjoint; gfx recording
 * remains nested in update and is informational, not subtracted again. */
static int input_trace_enabled(void){
    static int checked,enabled;
    if(!checked){
        const char *value=getenv("RGDS_INPUT_TRACE");
        enabled=value&&strcmp(value,"1")==0;
        checked=1;
    }
    return enabled;
}
static void input_trace_finish(int active,uint64_t start,uint64_t input_start,
                               uint64_t input_end,uint64_t update_start,
                               uint64_t update_end,int updated,int result){
    if(active){
        uint64_t end=PortRgds_MonotonicNs();
        uint64_t total=start&&end>=start?end-start:0;
        uint64_t input=input_start&&input_end>=input_start?input_end-input_start:0;
        uint64_t update=updated&&update_start&&update_end>=update_start?update_end-update_start:0;
        uint64_t residual=rgds_logic_trace_residual(total,input,update);
        uint64_t unclassified=rgds_logic_trace_unclassified(residual,&input_trace_phases);
        if(total>=32000000u){
            fprintf(stderr,"[input-trace] logic tick=%llu total_ns=%llu input_ns=%llu pause_menu_ns=%llu reconfigure_ns=%llu padmgr_ns=%llu null_audio_ns=%llu sram_ns=%llu update_ns=%llu gfx_record_ns=%llu residual_ns=%llu unclassified_ns=%llu result=%d start_ns=%llu end_ns=%llu\n",
                (unsigned long long)(clock_state.logic_updates+1),
                (unsigned long long)total,(unsigned long long)input,
                (unsigned long long)input_trace_phases.pause_ns,
                (unsigned long long)input_trace_phases.reconfigure_ns,
                (unsigned long long)input_trace_phases.pad_ns,
                (unsigned long long)input_trace_phases.null_audio_ns,
                (unsigned long long)input_trace_phases.sram_ns,
                (unsigned long long)update,(unsigned long long)input_trace_record_ns,
                (unsigned long long)residual,(unsigned long long)unclassified,result,
                (unsigned long long)start,(unsigned long long)end);
        }
    }
    input_trace_active=0;
}
int PortRgds_AddDesktopCapture(unsigned tick){return rgds_capture_add_tick(&captures,tick);}
void PortRgds_RequestPreview(void *dst,unsigned w,unsigned h){
    if(!rgds_capture_request_preview(&captures,in_update,recorded,dst,w,h))failed=1;
}
/* Donor ABI remains stable. Only this update's canonical may fulfill it. */
void PortRgds_RequestFrame5551(void *dst){
    if(!rgds_capture_request_frame(&captures,in_update,recorded,dst))failed=1;
}
struct Tick {void (*update)(void*);void *data;};

uint64_t PortRgds_MonotonicNs(void){
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;
    return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;
}
static uint64_t now_ns(void *ctx){(void)ctx;return PortRgds_MonotonicNs();}
int PortRgds_ShouldQuit(void){return failed||rgds_platform_should_quit();}
int PortRgds_ExitStatus(void){return failed||rgds_platform_failed()?1:0;}
#ifdef RGDS_PRIVATE_AUTOSAVE
extern int PortRgds_AutosavePlatformBlocked(void);
static struct RgdsAutosaveState autosave_state;
static int autosave_last_scene=-1,autosave_last_entrance=-1;
#endif
/* Scalar ABI across the donor/host boundary. No hosted stdint types in
 * freestanding game headers, no retained PlayState pointers. */
int PortRgds_AutosaveSchedule(unsigned session,int slot,int mode,int player,
                              int health,int entrance,int scene,int blocked,int exiting){
#ifndef RGDS_PRIVATE_AUTOSAVE
    (void)session;(void)slot;(void)mode;(void)player;(void)health;
    (void)entrance;(void)scene;(void)blocked;(void)exiting;
    return 0;
#else
    struct RgdsAutosaveGate gate={0};
    gate.enabled=rgds_settings_get(RGDS_AUTOSAVE)&&
        (rgds_settings_available()&RGDS_CAP(RGDS_AUTOSAVE));
    gate.session_id=session;gate.loaded_ok=session!=0;
    gate.file_num=slot;gate.game_mode=mode;gate.has_player=player;gate.health=health;
    gate.entrance_index=entrance;gate.scene_id=scene;
    gate.temp_state=blocked||PortRgds_AutosavePlatformBlocked()||failed;
    gate.interval_seconds=rgds_settings_get(RGDS_AUTOSAVE_INTERVAL);
    gate.save_on_exit=rgds_settings_get(RGDS_AUTOSAVE_ON_EXIT)!=0;
    if(autosave_state.session_id!=session||autosave_state.file_num!=slot||!gate.enabled){
        autosave_last_scene=-1;autosave_last_entrance=-1;
    }
    int event=0;
    if(rgds_autosave_is_safe(&gate)){
        event=autosave_last_scene>=0&&
            (autosave_last_scene!=scene||autosave_last_entrance!=entrance);
        autosave_last_scene=scene;autosave_last_entrance=entrance;
    }
    return rgds_autosave_tick(&autosave_state,&gate,event,exiting);
#endif
}
void PortRgds_AutosaveComplete(int result){
#ifdef RGDS_PRIVATE_AUTOSAVE
    (void)rgds_autosave_finish(&autosave_state,result==RGDS_SRAM_DURABLE);
    rgds_panel_autosave_result(result==RGDS_SRAM_DURABLE);
    fprintf(stderr,"[autosave] persistence result=%d\n",result);
#else
    (void)result;
#endif
}
void PortRgds_BadTransition(void){fprintf(stderr,"[native-game] no registered next gamestate\n");failed=1;}
void PortGfx_FrameReady(void){}
void PortGfx_RunTask(OSTask *task){
    if(!in_update||!task||!task->t.data_ptr||task->t.type!=M_GFXTASK||++task_count!=1){
        fprintf(stderr,"[native-game] unexpected graphics task boundary\n");failed=1;return;
    }
    rgds_diag_stage(DIAG_RECORD);
    uint64_t record_start=input_trace_active?PortRgds_MonotonicNs():0;
    recorded=gfx_rgds_record_frame((Gfx*)task->t.data_ptr);
    if(input_trace_active){
        uint64_t record_end=PortRgds_MonotonicNs();
        if(record_end>=record_start)input_trace_record_ns+=record_end-record_start;
    }
    rgds_diag_stage(DIAG_UPDATE);
    if(!recorded){fprintf(stderr,"[native-game] donor recording failed: %s\n",rgds_gles_error());failed=1;}
}
/* Read/write mappings for the donor's 32-bit audio command operands.
 * Refresh once per synchronous audio task; do not emulate svcQueryMemory.
 * Native addresses still need the low-address ABI contract at full build. */
struct Range{uint64_t a,b;};
static struct Range ranges[256];
static unsigned nranges;
static int refresh_ranges(void){
    FILE *f=fopen("/proc/self/maps","r");
    char line[512];nranges=0;
    if(!f)return 0;
    while(fgets(line,sizeof line,f)){
        unsigned long long a,b;char perm[5]={0};
        if(sscanf(line,"%llx-%llx %4s",&a,&b,perm)!=3||perm[0]!='r'||perm[1]!='w'||a>=0x80000000ULL)continue;
        if(b>0x80000000ULL)b=0x80000000ULL;
        if(a>=b)continue;
        if(nranges==sizeof ranges/sizeof ranges[0]){fclose(f);nranges=0;return 0;}
        ranges[nranges++]=(struct Range){a,b};
    }
    int ok=!ferror(f);fclose(f);return ok&&nranges;
}
int PortRgds_AudioRangeOk(uint32_t addr,uint32_t len){
    uint64_t end=(uint64_t)addr+len;
    if(addr<0x10000000u||end>0x80000000ULL)return 0;
    for(unsigned i=0;i<nranges;i++)if(addr>=ranges[i].a&&end<=ranges[i].b)return 1;
    return 0;
}
void PortRgds_BadAudioTask(const char *reason,uintptr_t addr,uint32_t bytes){
    fprintf(stderr,"[native-audio] %s address=%llx bytes=%u\n",reason,(unsigned long long)addr,bytes);
    failed=1;
}
void Port3ds_AudioTaskRun(void *p){
    if(!p||!refresh_ranges()){fprintf(stderr,"[native-game] audio task or mapped-range refresh failed\n");failed=1;return;}
    PortAudio_RunTask((OSTask*)p);if(!failed)audio_tasks++;
}
void Port3ds_AudioTaskWait(void){} /* synchronous completion above */
/* Mixer work is synchronous, never nested in an update or GL call. */
static int pump_due_audio(uint64_t now,uint64_t until,int boundary){
    if(now<audio.audio_due)return 1;
    if(in_update){failed=1;return 0;}
    rgds_runtime_audio_pump(&audio,now,until,boundary,clock_state.logic_updates,audio_first);
    if(rgds_p3_diag_enabled())
        rgds_p3_diag_audio_pump(now,PortRgds_MonotonicNs(),clock_state.logic_updates,
                                boundary,audio_first);
    return !PortRgds_ShouldQuit();
}
static int poll_presentation_owner(void *ctx){
    (void)ctx;
    gfx_handle_events();
    rgds_platform_poll_presentation_state();
    int blocked=rgds_platform_presentation_blocked();
    if(blocked)rgds_audio_set_paused(1);
    return blocked;
}
static int service_due_audio(void *ctx,enum RgdsFrameBoundary where){
    /* The clock already polled the owner immediately before a pose.
     * Do not duplicate SDL, lid reads and boottime sampling there.
     * A late logic entry may not have waited, so poll before logic. */
    int blocked=where==RGDS_BEFORE_LOGIC?poll_presentation_owner(ctx):
        rgds_platform_presentation_blocked();
    if(PortRgds_ShouldQuit())return 0;
    /* The pending resume is an owner too: no new PCM until resync. */
    if(blocked)return 1;
    return pump_due_audio(PortRgds_MonotonicNs(),UINT64_MAX,1);
}
static int wait_until(void *ctx,uint64_t until){
    (void)ctx;rgds_diag_stage(DIAG_WAIT);
    for(;;){
        int blocked=poll_presentation_owner(ctx);
        if(PortRgds_ShouldQuit())return 0;
        uint64_t now=PortRgds_MonotonicNs();
        enum RgdsAudioWaitAction action=rgds_audio_wait_action(now,until,audio.audio_due,blocked);
        if(action==RGDS_AUDIO_WAIT_PUMP){
            if(!pump_due_audio(now,until,0))return 0;
            if(PortRgds_MonotonicNs()>=until)return 1;
            continue;
        }
        if(action==RGDS_AUDIO_WAIT_DONE)return 1;
        uint64_t wake=rgds_audio_wait_wake(until,audio.audio_due,blocked);
        struct timespec t={(time_t)(wake/1000000000u),(long)(wake%1000000000u)};
        int err=clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&t,NULL);
        if(err&&err!=EINTR){failed=1;return 0;}
    }
}
static int pause_for_suspend(int present_now){
    if(!rgds_platform_is_suspended()){
        if(!rgds_platform_take_resumed())return 1;
        if(!rgds_platform_restore_after_resume(present_now))return 0;
        uint64_t now=PortRgds_MonotonicNs();
        rgds_frame_clock_resume(&clock_state,now);
        rgds_runtime_audio_rebase(&audio,now);
        if(rgds_p3_diag_enabled())rgds_p3_diag_event("resume",now,1);
        return 1;
    }
    PortSram_FlushNow();
    if(rgds_p3_diag_enabled())rgds_p3_diag_event("suspend",PortRgds_MonotonicNs(),1);
    rgds_platform_on_suspend();
    const struct timespec delay={0,50000000};
    while(rgds_platform_is_suspended()&&!PortRgds_ShouldQuit()){
        if(!rgds_platform_suspend_tick())break;
        if(rgds_platform_is_suspended())nanosleep(&delay,NULL);
    }
    if(PortRgds_ShouldQuit())return 0;
    if(!rgds_platform_restore_after_resume(present_now))return 0;
    uint64_t now=PortRgds_MonotonicNs();
    rgds_frame_clock_resume(&clock_state,now);
    rgds_runtime_audio_rebase(&audio,now);
    if(rgds_p3_diag_enabled())rgds_p3_diag_event("resume",now,0);
    return 1;
}
static int pause_for_settings(void){
    if(!rgds_platform_menu_open())return 1;
    if(rgds_p3_diag_enabled())rgds_p3_diag_event("menu_open",PortRgds_MonotonicNs(),0);
    rgds_audio_set_paused(1);
    const struct timespec delay={0,16000000};
    while(rgds_platform_menu_open()&&!PortRgds_ShouldQuit()){
        rgds_platform_menu_tick();
        if(!pause_for_suspend(1))return 0;
        /* Resume reinitializes audio; retain menu pause until it closes. */
        rgds_audio_set_paused(1);
        if(rgds_platform_menu_open())nanosleep(&delay,NULL);
    }
    if(PortRgds_ShouldQuit())return 0;
    uint64_t now=PortRgds_MonotonicNs();
    rgds_frame_clock_resume(&clock_state,now);
    rgds_runtime_audio_rebase(&audio,now);
    rgds_audio_set_paused(0);
    if(rgds_p3_diag_enabled())rgds_p3_diag_event("menu_close",now,0);
    return 1;
}
static int logic_record(void *data){
    struct Tick *t=data;task_count=recorded=0;
    int trace=input_trace_enabled();
    uint64_t trace_start=trace?PortRgds_MonotonicNs():0;
    uint64_t input_start=trace_start,input_end=trace_start;
    uint64_t update_start=trace_start,update_end=trace_start;
    input_trace_active=trace;input_trace_record_ns=0;
    if(trace)memset(&input_trace_phases,0,sizeof input_trace_phases);
    if(rgds_capture_pending(&captures)){
        fprintf(stderr,"[native-game] unfulfilled canonical capture\n");failed=1;
        input_trace_finish(trace,trace_start,input_start,input_end,update_start,update_end,0,0);return 0;
    }
    rgds_diag_tick((unsigned)clock_state.logic_updates+1);rgds_diag_stage(DIAG_INPUT);
    if(trace)input_start=PortRgds_MonotonicNs();
    rgds_platform_logic_input();
    if(trace)input_end=PortRgds_MonotonicNs();
    uint64_t phase_start=trace?PortRgds_MonotonicNs():0;
    int pause_ok=!(PortRgds_ShouldQuit()||!pause_for_suspend(1)||!pause_for_settings());
    if(trace)input_trace_phases.pause_ns=rgds_logic_trace_elapsed(phase_start,PortRgds_MonotonicNs());
    if(!pause_ok){
        input_trace_finish(trace,trace_start,input_start,input_end,0,0,0,0);return 0;
    }
    phase_start=trace?PortRgds_MonotonicNs():0;
    unsigned rate=rgds_settings_fps(rgds_settings_get(RGDS_FPS));
    if(rate!=clock_state.present_hz){
        rgds_frame_clock_configure(&clock_state,rate);
        fprintf(stderr,"[native-frame] presentation_target=%u logic_target=20\n",rate);
    }
    int resolution=rgds_platform_effective_resolution();
    if(resolution!=last_resolution||last_mode_rate!=(int)rate||
       last_mode_epoch!=clock_state.presentation_epoch){
        int w=0,h=0;
        (void)rgds_settings_size(resolution,&w,&h);
        if(last_resolution>=0&&resolution!=last_resolution)
            rgds_frame_clock_resolution_changed(&clock_state);
        fprintf(stderr,"[p2r-mode] tick=%llu monotonic_ns=%llu resolution=%dx%d preset=%d target=%u audio_first=%d budget_admission=%d\n",
            (unsigned long long)(clock_state.logic_updates+1),
            (unsigned long long)PortRgds_MonotonicNs(),w,h,resolution,rate,audio_first,budget_admission);
        if(rgds_p3_diag_enabled())
            rgds_p3_diag_set_mode(rate,(unsigned)rgds_settings_get(RGDS_FPS),
                rgds_settings_get(RGDS_RESOLUTION),resolution,w,h,
                rgds_settings_get(RGDS_OVERLAY),budget_admission,audio_first);
        last_resolution=resolution;last_mode_rate=(int)rate;
        last_mode_epoch=clock_state.presentation_epoch;
    }
    if(trace)input_trace_phases.reconfigure_ns=rgds_logic_trace_elapsed(phase_start,PortRgds_MonotonicNs());
    phase_start=trace?PortRgds_MonotonicNs():0;
    Port3ds_PumpInput();
    if(trace)input_trace_phases.pad_ns=rgds_logic_trace_elapsed(phase_start,PortRgds_MonotonicNs());
    phase_start=trace?PortRgds_MonotonicNs():0;
    Audio_PortEnsureNullChannels();
    if(trace)input_trace_phases.null_audio_ns=rgds_logic_trace_elapsed(phase_start,PortRgds_MonotonicNs());
    phase_start=trace?PortRgds_MonotonicNs():0;
    PortSram_Tick();
    if(trace)input_trace_phases.sram_ns=rgds_logic_trace_elapsed(phase_start,PortRgds_MonotonicNs());
    if(trace)update_start=PortRgds_MonotonicNs();
    rgds_diag_stage(DIAG_UPDATE);in_update=1;t->update(t->data);in_update=0;
    if(trace)update_end=PortRgds_MonotonicNs();
    if(!recorded||task_count!=1){fprintf(stderr,"[native-game] missing completed graphics record\n");failed=1;
        input_trace_finish(trace,trace_start,input_start,input_end,update_start,update_end,1,0);return 0;}
    int result=!PortRgds_ShouldQuit();
    input_trace_finish(trace,trace_start,input_start,input_end,update_start,update_end,1,result);
    return result;
}
static int canonical_only(void *ctx){(void)ctx;return rgds_capture_pending(&captures);}
static int prepare_canonical(void *ctx){
    (void)poll_presentation_owner(ctx);
    /* A sealed record remains owned by this tick. If the lid closed
     * after logic, restore GLES without a direct resume swap, then
     * finish its real canonical draw and required RAM side effects.
     * A requested settings menu waits for the next logic boundary. */
    if(PortRgds_ShouldQuit()||!pause_for_suspend(0))return 0;
    /* State only, no fresh event processing after the restore. */
    return rgds_platform_menu_open()?2:1;
}
static int draw_pose(void *ctx,unsigned n,unsigned d){
    (void)ctx;rgds_diag_stage(DIAG_DRAW);
    uint64_t diag_start=rgds_p3_diag_enabled()?PortRgds_MonotonicNs():0;
    /* Donor suppresses interpolated poses for a capture update. Do not
     * count duplicate frames or expose incomplete offscreen RAM effects. */
    /* Defense against an unexpected request outside the declared policy. */
    if(canonical_only(ctx)&&n<3){
        if(rgds_p3_diag_enabled())rgds_p3_diag_presentation("pose_suppressed",
            diag_start,PortRgds_MonotonicNs(),clock_state.logic_updates,n,d,0,0,0);
        return 0;
    }
    if(n==3&&rgds_capture_needs_visible(&captures,clock_state.logic_updates))
        rgds_gles_require_canonical();
    int ok=d==3&&rgds_platform_draw_pose(n);
    if(ok&&n==3&&!rgds_capture_complete(&captures,clock_state.logic_updates)){
        failed=1;ok=0;
    }
    if(!ok)fprintf(stderr,"[native-game] pose %u failed: %s\n",n,rgds_gles_error());
    if(rgds_p3_diag_enabled()){
        diag_last_pose=n;
        rgds_p3_diag_presentation("pose",diag_start,PortRgds_MonotonicNs(),
            clock_state.logic_updates,n,d,0,ok?1:0,0);
    }
    return ok;
}
static int draw_hidden_canonical(void *ctx){
    /* Explicit diagnostic captures need the actual composed stack.
     * Capture/preview force the established visible canonical path. */
    if(!RGDS_P2_HIDDEN_CANONICAL||rgds_capture_needs_visible(&captures,clock_state.logic_updates))
        return draw_pose(ctx,3,3);
    rgds_diag_stage(DIAG_DRAW);
    uint64_t diag_start=rgds_p3_diag_enabled()?PortRgds_MonotonicNs():0;
    int ok=rgds_platform_draw_hidden_canonical();
    if(!ok)fprintf(stderr,"[native-game] hidden canonical failed: %s\n",rgds_gles_error());
    if(rgds_p3_diag_enabled()){
        diag_last_pose=3;
        rgds_p3_diag_presentation("hidden_canonical",diag_start,PortRgds_MonotonicNs(),
            clock_state.logic_updates,3,3,0,ok?1:0,1);
    }
    return ok;
}
static int present(void *ctx){
    (void)ctx;rgds_diag_stage(DIAG_PRESENT);
    uint64_t diag_start=rgds_p3_diag_enabled()?PortRgds_MonotonicNs():0;
    int ok=rgds_platform_present_pose();
    if(rgds_p3_diag_enabled()){
        uint64_t swap_id=0;
        if(ok)swap_id=++diag_swap_seq;
        rgds_p3_diag_presentation(ok?"present":"present_rejected",diag_start,
            PortRgds_MonotonicNs(),clock_state.logic_updates,
            diag_last_pose?diag_last_pose:3,3,swap_id,ok?1:0,0);
    }
    return ok;
}
static void discard(void *ctx){
    (void)ctx;
    rgds_platform_discard_pose();
    if(rgds_p3_diag_enabled())
        rgds_p3_diag_presentation("discard",0,PortRgds_MonotonicNs(),
            clock_state.logic_updates,diag_last_pose,3,0,0,0);
}
int PortRgds_RunUpdate(void (*update)(void*),void *data){
    if(!update||PortRgds_ShouldQuit())return 0;
    if(!initialized){
        uint64_t now=PortRgds_MonotonicNs();
        rgds_frame_clock_init(&clock_state,now);rgds_runtime_audio_rebase(&audio,now);rgds_runtime_report_begin(now);initialized=1;
        const char *audio_env=getenv("RGDS_P2R_AUDIO_FIRST"),*budget_env=getenv("RGDS_P2R_BUDGET");
        audio_first=!audio_env||strcmp(audio_env,"0")!=0;
        /* Issue #7: the predictive estimator rejected viable poses on
         * the device. Keep it explicit opt-in until a physical A/B
         * demonstrates a benefit. All other runtime policies remain. */
        budget_admission=budget_env&&strcmp(budget_env,"1")==0;
        fprintf(stderr,"[p2r-policy] audio_first=%d budget_admission=%d\n",audio_first,budget_admission);
        if(rgds_p3_diag_enabled())
            rgds_p3_diag_event("policy",now,audio_first*2+budget_admission);
    }
    static const struct RgdsFrameOps ops={now_ns,wait_until,logic_record,draw_pose,present,canonical_only,discard,draw_hidden_canonical};
    struct Tick tick={update,data};
    const struct RgdsFrameRuntimeOps runtime={
        .service_audio=audio_first?service_due_audio:NULL,
        .budget_admission=budget_admission,
        .presentation_blocked=poll_presentation_owner,
        .prepare_canonical=prepare_canonical
    };
    if(!rgds_frame_clock_step_runtime(&clock_state,&ops,&runtime,&tick)){
        if(!rgds_platform_should_quit())failed=1;
        fprintf(stderr,"[native-game] step stopped logic=%llu failed=%d platform_quit=%d platform_failed=%d\n",(unsigned long long)clock_state.logic_updates,failed,rgds_platform_should_quit(),rgds_platform_failed());
        if(rgds_p3_diag_enabled())rgds_p3_diag_event("step_stopped",PortRgds_MonotonicNs(),failed);
        return 0;
    }
    rgds_runtime_report_update(&clock_state,&audio,audio_tasks,gPortPerfAudioUnderruns,gPortPerfAudioDrops);
    if(rgds_p3_diag_enabled())rgds_p3_diag_update(&clock_state,PortRgds_MonotonicNs());
    return 1;
}
