#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <PR/gbi.h>
#include "ultra64/sptask.h"
#include "gfx_pc.h"
#include "banana_platform.h"
#include "gfx_rgds_gles.h"
#include "frame_clock.h"
#include "audio_pump_clock.h"
#include "perf_overlay.h"
#include "rgds_settings.h"
#include "rgds_autosave.h"
#include "native_diag.h"
#include "native_texture_order.h"

/* Actual donor scheduler/Graph_Update boundary. No emulator, no 3DS
 * opaque OSTask copies. All game/mixer submissions are on this thread. */
extern uint32_t gPortPerfAudioUnderruns,gPortPerfAudioDrops;
extern void Port3ds_PumpInput(void),Port3ds_PumpAudio(void);
extern void Audio_PortEnsureNullChannels(void),PortSram_Tick(void),PortSram_FlushNow(void);
extern void PortAudio_RunTask(OSTask *task);
extern void gfx_handle_events(void);
volatile unsigned char gPortProf;
static struct RgdsFrameClock clock_state;
static uint64_t audio_due,audio_last_pump,audio_pump_ns,audio_pump_peak,audio_gap_peak,audio_pumps;
static struct RgdsStallSpan audio_pump_stall,audio_gap_stall;
static uint64_t last_mode_epoch;
static uint64_t audio_opportunities_skipped,audio_deadline_exits;
static uint64_t audio_boundary_pumps,audio_wait_pumps,audio_late_peak;
static uint64_t report_budget_skips,report_visible_fallbacks;
static uint64_t report_expired_draw,report_expired_wait;
static uint64_t report_owner_skips,report_owner_intermediate,report_owner_canonical;
static int audio_first=1,budget_admission=0,last_resolution=-1,last_mode_rate=-1;
static int initialized,failed,in_update,recorded,task_count;
static unsigned audio_tasks;
static uint64_t report_at,report_swaps,report_draws,report_logic;
static struct RgdsFrameTiming report_timing;
static struct RgdsRenderStats report_render;
static struct RgdsPoseHostStats report_pose_host;
/* Versioned integer window counters avoid inferring counts from rounded
 * rates. Preserve all existing P1 log fields and their denominators. */
static void report_p2_work(uint64_t at,uint64_t nd,uint64_t ns,
                           const struct RgdsFrameTiming *timing,const struct RgdsRenderStats *rs){
    uint64_t end=clock_state.logic_updates;
    fprintf(stderr,"[p2-window] schema=1 start_tick=%llu end_tick=%llu elapsed_ns=%llu completed_draws=%llu swaps=%llu record_ns=%llu draw_ns=%llu wait_ns=%llu swap_ns=%llu\n",
        (unsigned long long)report_logic,(unsigned long long)end,
        (unsigned long long)(at>report_at?at-report_at:0),
        (unsigned long long)nd,(unsigned long long)ns,
        (unsigned long long)(timing->record_ns-report_timing.record_ns),
        (unsigned long long)(timing->draw_ns-report_timing.draw_ns),
        (unsigned long long)(timing->wait_ns-report_timing.wait_ns),
        (unsigned long long)(timing->swap_ns-report_timing.swap_ns));
#define WD(field) (unsigned long long)(rs->work.field-report_render.work.field)
    fprintf(stderr,"[p2-work] end_tick=%llu geometry_draws=%llu triangles=%llu canonical_clears=%llu upper_clears=%llu preview_clears=%llu canonical_draws=%llu upper_draws=%llu preview_draws=%llu canonical_triangles=%llu upper_triangles=%llu preview_triangles=%llu fbo_binds=%llu fbo_read_only_binds=%llu fbo_attachments=%llu fbo_checks=%llu rgba_read_calls=%llu rgba_read_bytes=%llu donor_tex_uploads=%llu donor_tex_bytes=%llu donor_tex_images=%llu donor_tex_subimages=%llu donor_tex_renames=%llu compositions=%llu\n",
        (unsigned long long)end,
        (unsigned long long)(rs->draws-report_render.draws),
        (unsigned long long)(rs->triangles-report_render.triangles),
        WD(pass_clears[0]),
        WD(pass_clears[1]),
        WD(pass_clears[2]),
        WD(target_draws[0]),
        WD(target_draws[1]),
        WD(target_draws[2]),
        WD(target_triangles[0]),
        WD(target_triangles[1]),
        WD(target_triangles[2]),
        WD(fbo_binds),
        WD(fbo_read_binds),
        WD(fbo_attachments),
        WD(fbo_checks),
        WD(read_calls),
        WD(read_rgba_bytes),
        WD(texture_uploads),
        WD(texture_bytes),
        WD(texture_images),
        WD(texture_subimages),
        WD(texture_renames),
        (unsigned long long)(rs->compositions-report_render.compositions));
    fprintf(stderr,"[p2-material] end_tick=%llu opaque_draws=%llu cutout_draws=%llu blend_draws=%llu decal_draws=%llu keep_draws=%llu opaque_triangles=%llu cutout_triangles=%llu blend_triangles=%llu decal_triangles=%llu keep_triangles=%llu dual_sampler_draws=%llu fog_draws=%llu discard_draws=%llu\n",
        (unsigned long long)end,
        WD(material_draws[0]),
        WD(material_draws[1]),
        WD(material_draws[2]),
        WD(material_draws[3]),
        WD(material_draws[4]),
        WD(material_triangles[0]),
        WD(material_triangles[1]),
        WD(material_triangles[2]),
        WD(material_triangles[3]),
        WD(material_triangles[4]),
        WD(dual_sampler_draws),
        WD(fog_draws),
        WD(discard_draws));
    fprintf(stderr,"[p2-overdraw] end_tick=%llu dual_sampler_blend_draws=%llu coverage_draws=%llu depth_write_draws=%llu early_depth_candidate_draws=%llu empty_scissor_draws_elided=%llu empty_scissor_triangles_elided=%llu const_alpha_draws_elided=%llu const_alpha_triangles_elided=%llu\n",
        (unsigned long long)end,
        WD(dual_sampler_blend_draws),
        WD(coverage_draws),
        WD(depth_write_draws),
        WD(early_depth_candidate_draws),
        WD(empty_scissor_draws_elided),
        WD(empty_scissor_triangles_elided),
        WD(const_alpha_draws_elided),
        WD(const_alpha_triangles_elided));
    fprintf(stderr,"[p2-texture] end_tick=%llu small_uploads=%llu small_bytes=%llu npot_uploads=%llu npot_bytes=%llu same_size_renames=%llu pool_retained=%llu pool_reuses=%llu pool_reuse_bytes=%llu\n",
        (unsigned long long)end,WD(texture_small_uploads),WD(texture_small_bytes),
        WD(texture_npot_uploads),WD(texture_npot_bytes),WD(texture_same_size_renames),
        WD(texture_pool_retained),WD(texture_pool_reuses),WD(texture_pool_reuse_bytes));
    fprintf(stderr,"[p2-tex-cache] end_tick=%llu hits=%llu misses=%llu shadow_hits=%llu shadow_misses=%llu source_bytes=%llu shadow_bytes_avoided=%llu fmt_rgba=%llu fmt_yuv=%llu fmt_ci=%llu fmt_ia=%llu fmt_i=%llu fmt_other=%llu siz4=%llu siz8=%llu siz16=%llu siz32=%llu siz_other=%llu unit0=%llu unit1=%llu unit_other=%llu wrap_repeat_axes=%llu wrap_mirror_axes=%llu wrap_clamp_axes=%llu\n",
        (unsigned long long)end,WD(texture_cache_hits),WD(texture_cache_misses),
        WD(texture_shadow_hits),WD(texture_shadow_misses),WD(texture_lookup_source_bytes),WD(texture_shadow_bytes_avoided),
        WD(texture_lookup_fmt[0]),WD(texture_lookup_fmt[1]),WD(texture_lookup_fmt[2]),
        WD(texture_lookup_fmt[3]),WD(texture_lookup_fmt[4]),WD(texture_lookup_fmt[5]),
        WD(texture_lookup_siz[0]),WD(texture_lookup_siz[1]),WD(texture_lookup_siz[2]),WD(texture_lookup_siz[3]),WD(texture_lookup_siz[4]),
        WD(texture_lookup_unit[0]),WD(texture_lookup_unit[1]),WD(texture_lookup_unit[2]),
        WD(texture_lookup_wrap[0]),WD(texture_lookup_wrap[1]),WD(texture_lookup_wrap[2]));
    fprintf(stderr,"[p2-sampling] end_tick=%llu dual_batches=%llu generation_batches=%llu sampler_batches=%llu uv_batches=%llu dual_triangles=%llu generation_triangles=%llu sampler_triangles=%llu uv_triangles=%llu\n",
        (unsigned long long)end,WD(dual_record_batches),WD(same_generation_batches),
        WD(same_sampler_batches),WD(same_uv_batches),WD(dual_record_triangles),
        WD(same_generation_triangles),WD(same_sampler_triangles),WD(same_uv_triangles));
    fprintf(stderr,"[p2-shader-host] end_tick=%llu variant_requests=%llu variant_hits=%llu create_ns=%llu create_timed=%llu clock_invalid=%llu\n",
        (unsigned long long)end,WD(draw_variant_requests),WD(draw_variant_hits),
        WD(shader_create_ns),WD(shader_create_timed),WD(shader_create_clock_invalid));
    fprintf(stderr,"[p2r-alpha-pass] end_tick=%llu examined_batches=%llu candidate_batches=%llu candidate_triangles=%llu\n",
        (unsigned long long)end,WD(alpha_pass_examined),WD(alpha_pass_candidates),WD(alpha_pass_candidate_triangles));
    fprintf(stderr,"[p2r-registers] end_tick=%llu quantized_merges=%llu fog_uniform_skips=%llu alpha_uniform_skips=%llu\n",
        (unsigned long long)end,WD(quantized_register_merges),WD(quantized_fog_uniform_skips),WD(quantized_alpha_uniform_skips));
#undef WD
}
/* Reuse the existing 1 Hz overlay snapshot. One line per actual sample
 * and no new reads. ND is not zero; CPU process 100% is one core. */
static void report_sensor(void){
    if(rgds_perf_overlay_mode()!=RGDS_PERF_DETAILED)return;
    static uint64_t last;
    const struct RgdsPerfSnapshot *p=rgds_perf_overlay_snapshot();
    if(!p||!p->sample_ns||p->sample_ns==last)return;
    last=p->sample_ns;
    const struct RgdsPerfValue values[]={p->cpu_game_percent,p->cpu_system_percent,p->rss_mib,
        p->used_mib,p->cpu_policy0_request_mhz,p->gpu_clock_mhz,p->cpu_temp_c,p->gpu_temp_c,
        p->gpu_fragment_percent,p->gpu_tiler_percent,p->gpu_mem_resident_mib};
    char v[sizeof values/sizeof values[0]][32];
    for(unsigned i=0;i<sizeof values/sizeof values[0];i++){
        if(values[i].valid)snprintf(v[i],sizeof v[i],"%.3f",values[i].value);
        else snprintf(v[i],sizeof v[i],"ND");
    }
    fprintf(stderr,"[p2-sensor] schema=1 tick=%llu sample_ns=%llu profiling=%d cpu_game_pct=%s cpu_system_pct=%s rss_mib=%s ram_used_mib=%s cpu_mhz=%s gpu_mhz=%s cpu_c=%s gpu_c=%s fragment_pct=%s tiler_pct=%s gpu_resident_mib=%s\n",
        (unsigned long long)clock_state.logic_updates,(unsigned long long)last,p->gpu_profiling,
        v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10]);
}

static void *capture_dst;
static unsigned desktop_capture_ticks[64],desktop_capture_count,desktop_capture_next;
static struct RgdsPanelStats report_panel;
int PortRgds_AddDesktopCapture(unsigned tick){
    if(!tick||desktop_capture_count==64||
       (desktop_capture_count&&tick<=desktop_capture_ticks[desktop_capture_count-1]))return 0;
    desktop_capture_ticks[desktop_capture_count++]=tick;return 1;
}
/* Explicit desktop only, in the private data directory; never overwrite. */
static int write_ppm(const char *path,const uint8_t *rgba,int w,int h){
    uint8_t *row=malloc((size_t)w*3);
    if(!row)return 0;
    FILE *out=fopen(path,"wbx");
    if(!out){free(row);return 0;}
    int ok=fprintf(out,"P6\n%d %d\n255\n",w,h)>0;
    for(int y=0;ok&&y<h;y++){
        const uint8_t *src=rgba+(size_t)(h-1-y)*w*4u;
        for(int x=0;x<w;x++){
            row[x*3]=src[x*4];row[x*3+1]=src[x*4+1];row[x*3+2]=src[x*4+2];
        }
        ok=fwrite(row,1,(size_t)w*3,out)==(size_t)w*3;
    }
    if(fclose(out))ok=0;
    free(row);
    if(!ok)remove(path); /* only this newly-created incomplete output */
    return ok;
}
static int desktop_capture(unsigned tick){
    const size_t bytes=RGDS_W*RGDS_H*4u;
    uint8_t *top=malloc(bytes);
    int w=0,h=0;
    uint8_t *stack=rgds_platform_debug_capture_stack(&w,&h);
    int ok=top&&stack&&rgds_gles_debug_capture_top(top,bytes);
    char top_path[64],stack_path[64];
    snprintf(top_path,sizeof top_path,"desktop-top-%u.ppm",tick);
    snprintf(stack_path,sizeof stack_path,"desktop-stack-%u.ppm",tick);
    if(ok)ok=write_ppm(top_path,top,RGDS_W,RGDS_H)&&write_ppm(stack_path,stack,w,h);
    free(top);free(stack);
    if(ok)fprintf(stderr,"[desktop] private canonical capture tick=%u files=%s,%s\n",tick,top_path,stack_path);
    return ok;
}
void PortRgds_RequestPreview(void *dst,unsigned w,unsigned h){
    if(!in_update||recorded||!rgds_gles_request_preview(dst,w,h)){
        fprintf(stderr,"[native-game] invalid equipment preview request\n");failed=1;
    }
}
extern void gfx_texture_cache_invalidate_range(const void*,uint32_t);
/* The game requests a capture while assembling a logic frame, before
 * PortGfx_RunTask. Only the corresponding canonical draw may fulfil it. */
void PortRgds_RequestFrame5551(void *dst){
    if(!in_update||recorded||capture_dst||!dst||((uintptr_t)dst&7u)){
        fprintf(stderr,"[native-game] invalid pause/transition capture request\n");
        failed=1;return;
    }
    capture_dst=dst;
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
    rgds_diag_stage(DIAG_RECORD);recorded=gfx_rgds_record_frame((Gfx*)task->t.data_ptr);rgds_diag_stage(DIAG_UPDATE);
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
/* Single-threaded, bounded service. This is only invoked outside a
 * donor update, audio task, GL draw or swap. The existing mixer and AI
 * buffer ownership are unchanged. */
static int pump_due_audio(uint64_t now,uint64_t until,int boundary){
    if(now<audio_due)return 1;
    if(in_update){failed=1;return 0;}
    uint64_t late=now-audio_due;
    if(late>audio_late_peak)audio_late_peak=late;
    if(audio_last_pump){
        rgds_stall_note(&audio_gap_stall,audio_last_pump,now,clock_state.logic_updates,0,0);
        if(now>=audio_last_pump&&now-audio_last_pump>audio_gap_peak)
            audio_gap_peak=now-audio_last_pump;
    }
    audio_last_pump=now;
    rgds_audio_observe_queue();
    rgds_diag_stage(DIAG_AUDIO_TASK);Port3ds_PumpAudio();rgds_diag_stage(DIAG_WAIT);
    uint64_t end=PortRgds_MonotonicNs(),cost=end>=now?end-now:0;
    rgds_stall_note(&audio_pump_stall,now,end,clock_state.logic_updates,0,0);
    audio_pump_ns+=cost;audio_pumps++;
    if(boundary)audio_boundary_pumps++;else audio_wait_pumps++;
    if(cost>audio_pump_peak)audio_pump_peak=cost;
    struct RgdsAudioPumpSchedule schedule=audio_first?
        rgds_audio_pump_after_video(audio_due,now,end,until):
        rgds_audio_pump_after(audio_due,now,end,until);
    audio_due=schedule.due;audio_opportunities_skipped+=schedule.skipped;
    if(!boundary&&schedule.deadline_reached)audio_deadline_exits++;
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
        enum RgdsAudioWaitAction action=rgds_audio_wait_action(now,until,audio_due,blocked);
        if(action==RGDS_AUDIO_WAIT_PUMP){
            if(!pump_due_audio(now,until,0))return 0;
            if(PortRgds_MonotonicNs()>=until)return 1;
            continue;
        }
        if(action==RGDS_AUDIO_WAIT_DONE)return 1;
        uint64_t wake=rgds_audio_wait_wake(until,audio_due,blocked);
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
        audio_due=now;audio_last_pump=0;
        return 1;
    }
    PortSram_FlushNow();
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
    audio_due=now;audio_last_pump=0;
    return 1;
}
static int pause_for_settings(void){
    if(!rgds_platform_menu_open())return 1;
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
    audio_due=now;
    audio_last_pump=0;
    rgds_audio_set_paused(0);
    return 1;
}
static int logic_record(void *data){
    struct Tick *t=data;task_count=recorded=0;
    if(capture_dst||rgds_gles_preview_pending()){fprintf(stderr,"[native-game] unfulfilled canonical capture\n");failed=1;return 0;}
    rgds_diag_tick((unsigned)clock_state.logic_updates+1);rgds_diag_stage(DIAG_INPUT);
    rgds_platform_logic_input();
    if(PortRgds_ShouldQuit()||!pause_for_suspend(1)||!pause_for_settings())return 0;
    unsigned rate=rgds_settings_fps(rgds_settings_get(RGDS_FPS));
    if(rate!=clock_state.present_hz){
        rgds_frame_clock_configure(&clock_state,rate);
        fprintf(stderr,"[native-frame] presentation_target=%u logic_target=20\n",rate);
    }
    int resolution=rgds_settings_get(RGDS_RESOLUTION);
    if(resolution!=last_resolution||last_mode_rate!=(int)rate||
       last_mode_epoch!=clock_state.presentation_epoch){
        int w=0,h=0;
        (void)rgds_settings_size(resolution,&w,&h);
        if(last_resolution>=0&&resolution!=last_resolution)
            rgds_frame_clock_resolution_changed(&clock_state);
        fprintf(stderr,"[p2r-mode] tick=%llu monotonic_ns=%llu resolution=%dx%d preset=%d target=%u audio_first=%d budget_admission=%d\n",
            (unsigned long long)(clock_state.logic_updates+1),
            (unsigned long long)PortRgds_MonotonicNs(),w,h,resolution,rate,audio_first,budget_admission);
        last_resolution=resolution;last_mode_rate=(int)rate;
        last_mode_epoch=clock_state.presentation_epoch;
    }
    Port3ds_PumpInput();
    Audio_PortEnsureNullChannels();
    PortSram_Tick();
    rgds_diag_stage(DIAG_UPDATE);in_update=1;t->update(t->data);in_update=0;
    if(!recorded||task_count!=1){fprintf(stderr,"[native-game] missing completed graphics record\n");failed=1;return 0;}
    return !PortRgds_ShouldQuit();
}
static int canonical_only(void *ctx){(void)ctx;return capture_dst!=NULL||rgds_gles_preview_pending();}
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
    /* Donor suppresses interpolated poses for a capture update. Do not
     * count duplicate frames or expose incomplete offscreen RAM effects. */
    /* Defense against an unexpected request outside the declared policy. */
    if(canonical_only(ctx)&&n<3)return 0;
    if(n==3&&(canonical_only(ctx)||(desktop_capture_next<desktop_capture_count&&
       clock_state.logic_updates==desktop_capture_ticks[desktop_capture_next])))
        rgds_gles_require_canonical();
    int ok=d==3&&rgds_platform_draw_pose(n);
    if(ok&&n==3&&capture_dst){
        const size_t bytes=RGDS_W*RGDS_H*2u;
        ok=rgds_gles_capture_top5551(capture_dst,bytes);
        if(ok){
            PortRgds_ForgetTextureRange(capture_dst,bytes);
            gfx_texture_cache_invalidate_range(capture_dst,(uint32_t)bytes);
        }
        capture_dst=NULL;
        if(!ok){fprintf(stderr,"[native-game] canonical pause/transition capture failed\n");failed=1;}
    }
    if(ok&&n==3&&rgds_gles_preview_pending()){
        size_t bytes=0;void *dst=rgds_gles_take_preview(&bytes);
        if(!dst||!bytes){fprintf(stderr,"[native-game] equipment preview missing canonical completion\n");failed=1;ok=0;}
        else{PortRgds_ForgetTextureRange(dst,bytes);gfx_texture_cache_invalidate_range(dst,(uint32_t)bytes);}
    }
    if(ok&&n==3&&desktop_capture_next<desktop_capture_count&&
       clock_state.logic_updates==desktop_capture_ticks[desktop_capture_next]){
        if(!desktop_capture(desktop_capture_ticks[desktop_capture_next])){
            fprintf(stderr,"[desktop] requested canonical capture failed (use a fresh private data directory)\n");
            failed=1;ok=0;
        }
        desktop_capture_next++;
    }
    if(!ok)fprintf(stderr,"[native-game] pose %u failed: %s\n",n,rgds_gles_error());
    return ok;
}
static int draw_hidden_canonical(void *ctx){
    /* Explicit diagnostic captures need the actual composed stack.
     * Capture/preview force the established visible canonical path. */
    if(!RGDS_P2_HIDDEN_CANONICAL||canonical_only(ctx)||
       (desktop_capture_next<desktop_capture_count&&
        clock_state.logic_updates==desktop_capture_ticks[desktop_capture_next]))
        return draw_pose(ctx,3,3);
    rgds_diag_stage(DIAG_DRAW);
    int ok=rgds_platform_draw_hidden_canonical();
    if(!ok)fprintf(stderr,"[native-game] hidden canonical failed: %s\n",rgds_gles_error());
    return ok;
}
static int present(void *ctx){(void)ctx;rgds_diag_stage(DIAG_PRESENT);return rgds_platform_present_pose();}
static void discard(void *ctx){(void)ctx;rgds_platform_discard_pose();}
/* Bounded output: exactly six span records per completed report
 * window, never an fprintf per draw. Shader is nested; audio gap
 * is start-to-start and overlaps all other spans. */
static void report_stall(const char *phase,struct RgdsStallSpan *s){
    fprintf(stderr,"[p2r-stall-%s] end_tick=%llu calls=%llu invalid=%llu total_ns=%llu peak_ns=%llu peak_tick=%llu peak_pose=%u peak_hidden=%u ge_slot=%llu ge_update=%llu ge_long=%llu\n",
        phase,(unsigned long long)clock_state.logic_updates,
        (unsigned long long)s->calls,(unsigned long long)s->invalid,
        (unsigned long long)s->total_ns,(unsigned long long)s->peak_ns,
        (unsigned long long)s->peak_tick,s->peak_pose,s->peak_hidden,
        (unsigned long long)s->ge_slot,(unsigned long long)s->ge_update,
        (unsigned long long)s->ge_long);
    *s=(struct RgdsStallSpan){0};
}
int PortRgds_RunUpdate(void (*update)(void*),void *data){
    if(!update||PortRgds_ShouldQuit())return 0;
    if(!initialized){
        uint64_t now=PortRgds_MonotonicNs();
        rgds_frame_clock_init(&clock_state,now);audio_due=report_at=now;initialized=1;
        const char *audio_env=getenv("RGDS_P2R_AUDIO_FIRST"),*budget_env=getenv("RGDS_P2R_BUDGET");
        audio_first=!audio_env||strcmp(audio_env,"0")!=0;
        /* Issue #7: the predictive estimator rejected viable poses on
         * the device. Keep it explicit opt-in until a physical A/B
         * demonstrates a benefit. All other runtime policies remain. */
        budget_admission=budget_env&&strcmp(budget_env,"1")==0;
        fprintf(stderr,"[p2r-policy] audio_first=%d budget_admission=%d\n",audio_first,budget_admission);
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
        return 0;
    }
    rgds_perf_overlay_set_audio(gPortPerfAudioUnderruns,gPortPerfAudioDrops);
    rgds_perf_overlay_update(PortRgds_MonotonicNs(),&clock_state);
    report_sensor();
    if(clock_state.logic_updates%100==0){
        struct RgdsPerfStats perf=rgds_perf_overlay_stats();
        fprintf(stderr,"[perf-overlay] enabled=%d samples=%llu sample_cpu_ms_total=%.3f sample_wall_ms_total=%.3f sample_wall_peak_ms=%.3f uploads=%llu draws=%llu\n",
            rgds_perf_overlay_enabled(),(unsigned long long)perf.samples,perf.sample_cpu_ns/1e6,
            perf.sample_wall_ns/1e6,perf.sample_wall_peak_ns/1e6,
            (unsigned long long)perf.texture_uploads,(unsigned long long)perf.composition_draws);
        double p95=0,p99=0;rgds_frame_clock_percentiles(&clock_state,&p95,&p99);
        double sp95=0,sp99=0;rgds_frame_clock_swap_percentiles(&clock_state,&sp95,&sp99);
        uint64_t at=PortRgds_MonotonicNs(),draws=clock_state.canonical_draws+clock_state.interpolated_draws;
        uint64_t nl=clock_state.logic_updates-report_logic,nd=draws-report_draws,ns=clock_state.swap_requests-report_swaps;
        double seconds=at>report_at?(at-report_at)/1e9:0;
        struct RgdsFrameTiming t=clock_state.timing;
        struct RgdsRenderStats rs=rgds_gles_stats();
        report_p2_work(at,nd,ns,&t,&rs);
        struct RgdsStallSpan shader_stall=rgds_gles_take_shader_stall_window();
        report_stall("record",&clock_state.record_stall);
        report_stall("draw",&clock_state.draw_stall);
        report_stall("swap",&clock_state.swap_stall);
        report_stall("audio",&audio_pump_stall);
        report_stall("audio-gap",&audio_gap_stall);
        report_stall("shader",&shader_stall);
        struct RgdsPoseHostStats host=rgds_platform_pose_host_stats();
#define HD(field) (unsigned long long)(host.field-report_pose_host.field)
        fprintf(stderr,"[p2-pose-host] end_tick=%llu composed=%llu hidden=%llu geometry_ns=%llu finish_ns=%llu compose_ns=%llu timed=%llu clock_invalid=%llu\n",
            (unsigned long long)clock_state.logic_updates,HD(composed),HD(hidden),HD(geometry_ns),
            HD(finish_ns),HD(compose_ns),HD(timed),HD(clock_invalid));
#undef HD
        report_pose_host=host;
        fprintf(stderr,"[p2-audio-schedule] end_tick=%llu pumps=%llu expired_opportunities=%llu deadline_exits=%llu\n",
            (unsigned long long)clock_state.logic_updates,(unsigned long long)audio_pumps,
            (unsigned long long)audio_opportunities_skipped,(unsigned long long)audio_deadline_exits);
        fprintf(stderr,"[p2r-runtime] end_tick=%llu boundary_pumps=%llu wait_pumps=%llu audio_late_peak_ns=%llu boundary_ns=%llu policy_skips=%llu visible_canonical_fallbacks=%llu expired_drawn_before_wait=%llu expired_drawn_after_wait=%llu owner_skips=%llu owner_interrupted_intermediates=%llu owner_interrupted_canonical=%llu owner_boundary_ns=%llu draw_cost_ns=%llu swap_cost_ns=%llu hidden_cost_ns=%llu\n",
            (unsigned long long)clock_state.logic_updates,(unsigned long long)audio_boundary_pumps,
            (unsigned long long)audio_wait_pumps,(unsigned long long)audio_late_peak,
            (unsigned long long)(t.audio_boundary_ns-report_timing.audio_boundary_ns),
            (unsigned long long)(clock_state.budget_intermediates-report_budget_skips),
            (unsigned long long)(clock_state.visible_canonical_fallbacks-report_visible_fallbacks),
            (unsigned long long)(clock_state.expired_drawn_before_wait-report_expired_draw),
            (unsigned long long)(clock_state.expired_drawn_after_wait-report_expired_wait),
            (unsigned long long)(clock_state.owner_skips-report_owner_skips),
            (unsigned long long)(clock_state.owner_interrupted_intermediates-report_owner_intermediate),
            (unsigned long long)(clock_state.owner_interrupted_canonical-report_owner_canonical),
            (unsigned long long)(t.owner_boundary_ns-report_timing.owner_boundary_ns),
            (unsigned long long)clock_state.visible_draw_cost_ns,(unsigned long long)clock_state.visible_swap_cost_ns,
            (unsigned long long)clock_state.hidden_draw_cost_ns);
        report_budget_skips=clock_state.budget_intermediates;
        report_visible_fallbacks=clock_state.visible_canonical_fallbacks;
        report_expired_draw=clock_state.expired_drawn_before_wait;
        report_expired_wait=clock_state.expired_drawn_after_wait;
        report_owner_skips=clock_state.owner_skips;
        report_owner_intermediate=clock_state.owner_interrupted_intermediates;
        report_owner_canonical=clock_state.owner_interrupted_canonical;
        audio_boundary_pumps=audio_wait_pumps=audio_late_peak=0;
        audio_opportunities_skipped=audio_deadline_exits=0;
        fprintf(stderr,"[native-phase] window_logic=%llu host_logic_hz=%.3f host_swap_hz=%.3f record_ms=%.3f draw_ms=%.3f wait_ms_per_update=%.3f swap_ms=%.3f host_swap_completion_p95_ms=%.3f p99_ms=%.3f draw_deadline_misses=%llu overrun_updates=%llu overrun_ms=%.3f gles_draws=%llu batch_state_calls=%llu texture_restores=%llu input_batches=%llu merged_batches=%llu top_clears=%llu record_deferred_calls=%llu replay_upload_bytes=%llu depth_reads=%llu pause_reads=%llu preview_reads=%llu\n",
            (unsigned long long)nl,seconds?nl/seconds:0,seconds?ns/seconds:0,
            (t.record_ns-report_timing.record_ns)/1e6/(nl?nl:1),
            (t.draw_ns-report_timing.draw_ns)/1e6/(nd?nd:1),
            (t.wait_ns-report_timing.wait_ns)/1e6/(nl?nl:1),
            (t.swap_ns-report_timing.swap_ns)/1e6/(ns?ns:1),sp95,sp99,
            (unsigned long long)(t.draw_deadline_misses-report_timing.draw_deadline_misses),
            (unsigned long long)(t.overrun_updates-report_timing.overrun_updates),
            (t.overrun_ns-report_timing.overrun_ns)/1e6,
            (unsigned long long)(rs.draws-report_render.draws),
            (unsigned long long)(rs.replay_batch_state_calls-report_render.replay_batch_state_calls),
            (unsigned long long)(rs.replay_texture_restores-report_render.replay_texture_restores),
            (unsigned long long)(rs.replay_input_batches-report_render.replay_input_batches),
            (unsigned long long)(rs.replay_merged_batches-report_render.replay_merged_batches),
            (unsigned long long)(rs.top_clears-report_render.top_clears),
            (unsigned long long)(rs.record_deferred_calls-report_render.record_deferred_calls),
            (unsigned long long)(rs.replay_upload_bytes-report_render.replay_upload_bytes),
            (unsigned long long)(rs.depth_readbacks-report_render.depth_readbacks),
            (unsigned long long)(rs.color_readbacks-report_render.color_readbacks),
            (unsigned long long)(rs.preview_readbacks-report_render.preview_readbacks));
        fprintf(stderr,"[p2-canonical] deferred=%llu materialized=%llu unneeded=%llu upper_depth_discards=%llu hidden_canonical_only=%llu single_texel_filter_bypasses=%llu depth_only_draws=%llu depth_only_triangles=%llu strip_filter_batches=%llu dead_sampler_batches=%llu elided_no_effect_draws=%llu elided_no_effect_triangles=%llu compose_clears=%llu compose_full_overwrites=%llu decal_alias_creates=%llu decal_attachment_updates=%llu decal_completeness_checks=%llu decal_target_exits=%llu replay_canonical_bind_skips=%llu\n",
            (unsigned long long)(rs.canonical_deferred-report_render.canonical_deferred),
            (unsigned long long)(rs.canonical_materialized-report_render.canonical_materialized),
            (unsigned long long)(rs.canonical_unneeded-report_render.canonical_unneeded),
            (unsigned long long)(rs.upper_depth_discards-report_render.upper_depth_discards),
            (unsigned long long)(rs.hidden_canonical_only-report_render.hidden_canonical_only),
            (unsigned long long)(rs.single_texel_filter_bypasses-report_render.single_texel_filter_bypasses),
            (unsigned long long)(rs.depth_only_draws-report_render.depth_only_draws),
            (unsigned long long)(rs.depth_only_triangles-report_render.depth_only_triangles),
            (unsigned long long)(rs.strip_filter_batches-report_render.strip_filter_batches),
            (unsigned long long)(rs.dead_sampler_batches-report_render.dead_sampler_batches),
            (unsigned long long)(rs.elided_no_effect_draws-report_render.elided_no_effect_draws),
            (unsigned long long)(rs.elided_no_effect_triangles-report_render.elided_no_effect_triangles),
            (unsigned long long)(rs.compose_clears-report_render.compose_clears),
            (unsigned long long)(rs.compose_full_overwrites-report_render.compose_full_overwrites),
            (unsigned long long)(rs.decal_alias_creates-report_render.decal_alias_creates),
            (unsigned long long)(rs.decal_attachment_updates-report_render.decal_attachment_updates),
            (unsigned long long)(rs.decal_completeness_checks-report_render.decal_completeness_checks),
            (unsigned long long)(rs.decal_target_exits-report_render.decal_target_exits),
            (unsigned long long)(rs.replay_canonical_bind_skips-report_render.replay_canonical_bind_skips));
        fprintf(stderr,"[p2-present] bottom_uploads=%llu bottom_upload_bytes=%llu bottom_unchanged=%llu bottom_partial_uploads=%llu plain_layers=%llu effects_layers=%llu compose_program_binds=%llu compose_uniform_calls=%llu flip_skips=%llu viewport_skips=%llu\n",
            (unsigned long long)(rs.bottom_uploads-report_render.bottom_uploads),
            (unsigned long long)(rs.bottom_upload_bytes-report_render.bottom_upload_bytes),
            (unsigned long long)(rs.bottom_unchanged-report_render.bottom_unchanged),
            (unsigned long long)(rs.bottom_partial_uploads-report_render.bottom_partial_uploads),
            (unsigned long long)(rs.compose_plain_layers-report_render.compose_plain_layers),
            (unsigned long long)(rs.compose_effect_layers-report_render.compose_effect_layers),
            (unsigned long long)(rs.compose_program_binds-report_render.compose_program_binds),
            (unsigned long long)(rs.compose_uniform_calls-report_render.compose_uniform_calls),
            (unsigned long long)(rs.compose_flip_skips-report_render.compose_flip_skips),
            (unsigned long long)(rs.compose_viewport_skips-report_render.compose_viewport_skips));
        fprintf(stderr,"[p2-replay-state] shader_lookups=%llu shader_probes=%llu shader_hits=%llu shader_creates=%llu uniform_revisits=%llu texture_bind_skips=%llu sampler_bind_skips=%llu\n",
            (unsigned long long)(rs.shader_lookup_requests-report_render.shader_lookup_requests),
            (unsigned long long)(rs.shader_lookup_probes-report_render.shader_lookup_probes),
            (unsigned long long)(rs.shader_lookup_hits-report_render.shader_lookup_hits),
            (unsigned long long)(rs.shader_program_creates-report_render.shader_program_creates),
            (unsigned long long)(rs.replay_uniform_revisits-report_render.replay_uniform_revisits),
            (unsigned long long)(rs.replay_texture_bind_skips-report_render.replay_texture_bind_skips),
            (unsigned long long)(rs.replay_sampler_bind_skips-report_render.replay_sampler_bind_skips));
        report_at=at;report_logic=clock_state.logic_updates;report_swaps=clock_state.swap_requests;report_draws=draws;
        fprintf(stderr,"[native-swap-phase] learned_lead_ms=%.3f completion_deadline_misses=%llu completion_late_ms=%.3f\n",
            clock_state.swap_lead_ns/1e6,
            (unsigned long long)(t.swap_deadline_misses-report_timing.swap_deadline_misses),
            (t.swap_late_ns-report_timing.swap_late_ns)/1e6);
        report_timing=t;report_render=rs;
        struct RgdsPanelStats ps=rgds_platform_panel_stats();
        uint64_t panel_n=ps.updates-report_panel.updates;
        fprintf(stderr,"[native-panel-phase] updates=%llu hud_redraws=%llu uploads=%llu cpu_ms=%.3f upload_ms_per_update=%.3f\n",
            (unsigned long long)panel_n,(unsigned long long)(ps.hud_redraws-report_panel.hud_redraws),
            (unsigned long long)(ps.uploads-report_panel.uploads),
            (ps.cpu_ns-report_panel.cpu_ns)/1e6/(panel_n?panel_n:1),
            (ps.upload_ns-report_panel.upload_ns)/1e6/(panel_n?panel_n:1));
        report_panel=ps;
        struct RgdsAudioStats as=rgds_audio_stats();
        struct RgdsAudioQueueWindow aq=rgds_audio_take_queue_window();
        fprintf(stderr,"[p2r-audio-queue] end_tick=%llu active_samples=%llu low_samples=%llu empty_samples=%llu min_frames=%u max_frames=%u prime_frames=%u prime_completions_total=%llu\n",
            (unsigned long long)clock_state.logic_updates,
            (unsigned long long)aq.samples,(unsigned long long)aq.low_samples,(unsigned long long)aq.empty_samples,
            aq.min_frames,aq.max_frames,as.prime_target_frames,(unsigned long long)as.prime_completions);
        fprintf(stderr,"[native-audio-phase] window_pumps=%llu pump_avg_ms=%.3f pump_max_ms=%.3f pump_gap_max_ms=%.3f sdl_queue_frames=%u sdl_queue_ms=%.3f device_buffer_frames=%u started=%d submitted_frames_total=%llu rejected_frames_total=%llu rejected_submissions_total=%u empty_queue_observations_total=%u resyncs_total=%llu\n",
            (unsigned long long)audio_pumps,audio_pumps?audio_pump_ns/1e6/audio_pumps:0,
            audio_pump_peak/1e6,audio_gap_peak/1e6,as.queued_frames,as.queued_frames/32.0,
            as.device_buffer_frames,as.started,(unsigned long long)as.submitted_frames,
            (unsigned long long)as.rejected_frames,as.rejected_submissions,as.empty_queue_observations,
            (unsigned long long)as.resyncs);
        audio_pumps=audio_pump_ns=audio_pump_peak=audio_gap_peak=0;
        fprintf(stderr,"[native-frame] logic=%llu canonical=%llu interpolated=%llu swaps=%llu dropped=%llu suppressed=%llu missed_slots=%llu rejected=%llu late=%llu host_draw_interval_p95_ms=%.3f p99_ms=%.3f audio_tasks=%u target=%u hidden_canonical=%llu policy_skips=%llu expired_drawn=%llu owner_interrupted_drawn=%llu\n",
            (unsigned long long)clock_state.logic_updates,(unsigned long long)clock_state.canonical_draws,
            (unsigned long long)clock_state.interpolated_draws,(unsigned long long)clock_state.swap_requests,
            (unsigned long long)clock_state.dropped_intermediates,(unsigned long long)clock_state.suppressed_intermediates,
            (unsigned long long)clock_state.late_intermediates,(unsigned long long)clock_state.rejected_intermediates,
            (unsigned long long)clock_state.late_updates,p95,p99,audio_tasks,clock_state.present_hz,
            (unsigned long long)clock_state.hidden_canonical,(unsigned long long)clock_state.budget_intermediates,
            (unsigned long long)(clock_state.expired_drawn_before_wait+clock_state.expired_drawn_after_wait),
            (unsigned long long)(clock_state.owner_interrupted_intermediates+clock_state.owner_interrupted_canonical));
    }
    return 1;
}
