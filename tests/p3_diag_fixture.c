#define _POSIX_C_SOURCE 200809L
#include "p3_diag.h"
#include "frame_clock.h"
#include "runtime_audio.h"
#include "banana_platform.h"
#include "banana_audio_signal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <signal.h>

static const char identity[]=
    "native=0123456789abcdef0123456789abcdef01234567 "
    "source_sha256=abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789 "
    "donor=89abcdef0123456789abcdef0123456789abcdef "
    "donor_diff_sha256=deadbeef "
    "plan_sha256=feedface";

static int exists(const char *path){
    struct stat st;return stat(path,&st)==0;
}
static void path_in(char *out,size_t cap,const char *root,const char *tail){
    int n=snprintf(out,cap,"%s/%s",root,tail);
    assert(n>0&&(size_t)n<cap);
}
static void expect_contains(const char *path,const char *needle){
    FILE *f=fopen(path,"r");
    assert(f!=NULL);
    char buf[65536];
    size_t n=fread(buf,1,sizeof buf-1,f);
    assert(!ferror(f));
    fclose(f);
    buf[n]=0;
    if(!strstr(buf,needle)){
        fprintf(stderr,"missing %s in %s\n",needle,path);
        assert(0);
    }
}
static void fill_clock(struct RgdsFrameClock *c){
    memset(c,0,sizeof *c);
    c->logic_updates=2;c->canonical_draws=2;c->interpolated_draws=4;c->swap_requests=5;
    c->present_hz=60;c->presentation_epoch=1;c->hidden_canonical=1;
    c->dropped_intermediates=1;c->suppressed_intermediates=1;c->owner_skips=1;
    c->late_updates=1;c->swap_lead_ns=400000;c->swap_lead_valid=1;
    c->timing.record_ns=9000000;c->timing.draw_ns=12000000;c->timing.wait_ns=3000000;
    c->timing.swap_ns=1500000;c->timing.audio_boundary_ns=20000000;
    c->timing.owner_boundary_ns=100000;c->timing.swap_deadline_misses=2;
    c->timing.swap_late_ns=500000;c->timing.overrun_updates=1;c->timing.overrun_ns=10000;
}
static void run_session(const char *root,int fail){
    assert(rgds_p3_diag_start(root,identity,NULL)==1);
    assert(rgds_p3_diag_enabled());
    rgds_p3_diag_set_backend("sdl-handheld","offscreen",NULL);
    rgds_p3_diag_set_platform(0,"panfrost-test-renderer",0,0,640,960,320,480,1);
    rgds_p3_diag_set_mode(60,2,2,2,640,480,0,0,1);
    rgds_p3_diag_set_context(5,10);
    struct RgdsFrameClock c;fill_clock(&c);
    uint64_t now=1000000000ULL;
    rgds_p3_diag_update(&c,now);
    rgds_p3_diag_presentation("pose",now,now+2000000,2,1,3,0,1,0);
    rgds_p3_diag_presentation("pose",now+2000000,now+4000000,2,2,3,0,1,0);
    rgds_p3_diag_presentation("present",now+4000000,now+4600000,2,2,3,1,1,0);
    rgds_p3_diag_presentation("discard",0,now+5000000,2,1,3,0,0,0);
    rgds_p3_diag_presentation("hidden_canonical",now+5000000,now+6500000,2,3,3,0,1,1);
    rgds_p3_diag_audio_pump(now,now+1234567,2,1,1);
    struct RgdsRuntimeAudio rt={0};
    rt.audio_pumps=3;rt.audio_pump_ns=900000;rt.audio_pump_peak=400000;
    rt.audio_gap_peak=20000000;rt.audio_opportunities_skipped=1;rt.audio_deadline_exits=1;
    rt.audio_boundary_pumps=2;rt.audio_wait_pumps=1;rt.audio_late_peak=1000;
    struct RgdsAudioStats as={0};
    as.prime_target_frames=1024;as.queued_frames=600;as.device_buffer_frames=512;
    as.started=1;as.submitted_frames=4096;as.rejected_frames=0;as.resyncs=0;
    as.prime_completions=1;as.empty_queue_observations=0;as.rejected_submissions=0;
    struct RgdsAudioQueueWindow aq={.samples=4,.low_samples=1,.empty_samples=0,
        .min_frames=420,.max_frames=900};
    struct RgdsAudioSignalStats sg={0};
    sg.generated.frames=4000;sg.generated.nonzero_frames=2000;sg.generated.left_nonzero=1500;
    sg.generated.right_nonzero=1600;sg.generated.left_peak=12000;sg.generated.right_peak=9000;
    sg.uninspected_oversize_frames=6401;
    rgds_p3_diag_audio_window(&c,&rt,&as,&aq,&sg,now+1000000);
    c.logic_updates=3;c.canonical_draws=3;c.interpolated_draws=6;c.swap_requests=7;
    c.timing.record_ns+=1000000;c.timing.draw_ns+=2000000;
    rgds_p3_diag_update(&c,now+1100000000ULL);
    rgds_p3_diag_event("resume",now+1100000000ULL,0);
    if(fail)rgds_p3_diag_error("synthetic failure path");
    char p[1024];
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/build-info.json");
    /* The exact session number is checked by callers after a clean temp dir. */
    rgds_p3_diag_stop(fail?1:0);
    assert(!rgds_p3_diag_enabled());
}
int main(int argc,char **argv){
    if(argc==3&&!strcmp(argv[1],"--crash")){
        const char *root=argv[2];
        unsetenv("RGDS_P3_PROFILE");setenv("RGDS_P3_DIAG","1",1);
        assert(rgds_p3_diag_start(root,identity,NULL)==1);
        rgds_p3_diag_set_context(7,42);
        raise(SIGSEGV);
        return 99;
    }
    if(argc==3&&!strcmp(argv[1],"--write-session")){
        unsetenv("RGDS_P3_TELEMETRY");unsetenv("RGDS_P3_PROFILE");
        unsetenv("RGDS_P3_DIAG_FILE_LIMIT_BYTES");unsetenv("RGDS_P3_DIAG_SESSION_LIMIT_BYTES");
        unsetenv("RGDS_P3_DIAG_MAX_SESSIONS");setenv("RGDS_P3_DIAG","1",1);
        run_session(argv[2],0);
        return 0;
    }
    char root[]="/tmp/p3-diag-fixture-XXXXXX";
    assert(mkdtemp(root)!=NULL);
    unsetenv("RGDS_P3_DIAG");unsetenv("RGDS_P3_PROFILE");
    unsetenv("RGDS_P3_TELEMETRY");unsetenv("RGDS_P3_DIAG_FILE_LIMIT_BYTES");
    unsetenv("RGDS_P3_DIAG_SESSION_LIMIT_BYTES");unsetenv("RGDS_P3_DIAG_MAX_SESSIONS");
    /* 1. Disabled default touches neither files nor directories. */
    assert(rgds_p3_diag_start(root,identity,NULL)==0);
    char p[1024];
    path_in(p,sizeof p,root,"logs/diagnostics");
    assert(!exists(p));
    /* 2. Explicit diagnostic session with schema files and clean stop. */
    setenv("RGDS_P3_DIAG","1",1);
    run_session(root,0);
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/build-info.json");
    expect_contains(p,"\"native_commit\":\"0123456789abcdef0123456789abcdef01234567\"");
    expect_contains(p,"\"source_sha256\":\"abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789\"");
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/configuration.json");
    expect_contains(p,"\"requested_profile\":\"default\"");
    expect_contains(p,"\"effective_profile\":\"diagnostic\"");
    expect_contains(p,"\"legacy_telemetry_enabled\":true");
    expect_contains(p,"\"backend\"");
    expect_contains(p,"\"requested\":\"sdl-handheld\"");
    expect_contains(p,"\"effective\":\"offscreen\"");
    expect_contains(p,"\"renderer\":\"panfrost-test-renderer\"");
    expect_contains(p,"\"resolution_preset_requested\":2");
    expect_contains(p,"\"width\":640");
    expect_contains(p,"\"budget_admission\":0");
    expect_contains(p,"\"physical_flip_source\":\"unavailable\"");
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/performance.jsonl");
    expect_contains(p,"\"kind\":\"performance\"");
    expect_contains(p,"\"update_id\":2");
    expect_contains(p,"\"draws\":6");
    expect_contains(p,"\"dropped_intermediates\":1");
    expect_contains(p,"\"record_ns_delta\":9000000");
    expect_contains(p,"\"kind\":\"event\"");
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/presentation.jsonl");
    expect_contains(p,"\"event\":\"present\"");
    expect_contains(p,"\"swap_id\":1");
    expect_contains(p,"\"physical_flip_id\":null");
    expect_contains(p,"\"event\":\"discard\"");
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/audio.jsonl");
    expect_contains(p,"\"event\":\"pump\"");
    expect_contains(p,"\"duration_ns\":1234567");
    expect_contains(p,"\"event\":\"window\"");
    expect_contains(p,"\"queue_samples\":4");
    expect_contains(p,"\"signal_generated_frames_delta\":4000");
    expect_contains(p,"\"signal_generated_nonzero_frames_delta\":2000");
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/system.jsonl");
    expect_contains(p,"\"event\":\"system\"");
    expect_contains(p,"\"cpu_process_pct\":");
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/gpu.jsonl");
    expect_contains(p,"\"event\":\"gpu\"");
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/summary.json");
    expect_contains(p,"\"status\":\"completed\"");
    expect_contains(p,"\"updates\":2");
    expect_contains(p,"\"present_events\":1");
    expect_contains(p,"\"audio_pumps\":1");
    expect_contains(p,"\"physical_flips\":null");
    expect_contains(p,"\"physical_fps\":null");
    path_in(p,sizeof p,root,"logs/diagnostics/session-0001/.active");
    assert(!exists(p));
    /* 3. Recover an interrupted session and rotate/cap JSONL files. */
    char s2[1024],active[1024],summary[1024];
    path_in(s2,sizeof s2,root,"logs/diagnostics/session-0002");
    assert(mkdir(s2,0700)==0);
    path_in(active,sizeof active,s2,".active");
    FILE *af=fopen(active,"w");assert(af);fputs("{}\n",af);fclose(af);
    setenv("RGDS_P3_DIAG_FILE_LIMIT_BYTES","1024",1);
    setenv("RGDS_P3_DIAG_SESSION_LIMIT_BYTES","4096",1);
    setenv("RGDS_P3_DIAG_MAX_SESSIONS","4",1);
    assert(rgds_p3_diag_start(root,identity,NULL)==1);
    assert(rgds_p3_diag_enabled());
    path_in(summary,sizeof summary,s2,"summary.json");
    expect_contains(summary,"\"status\":\"interrupted\"");
    expect_contains(summary,"\"recovered\":true");
    assert(!exists(active));
    path_in(p,sizeof p,root,"logs/diagnostics/session-0003/configuration.json");
    expect_contains(p,"\"session_id\":\"session-0003\"");
    struct RgdsFrameClock c;fill_clock(&c);
    uint64_t now=2000000000ULL;
    for(int i=0;i<80;i++){
        c.logic_updates=(uint64_t)i+3;
        rgds_p3_diag_update(&c,now+(uint64_t)i*2000000ULL);
        rgds_p3_diag_presentation("pose",now,now+1000000,c.logic_updates,1,3,0,1,0);
    }
    rgds_p3_diag_stop(0);
    path_in(p,sizeof p,root,"logs/diagnostics/session-0003/performance.jsonl.1");
    assert(exists(p));
    path_in(p,sizeof p,root,"logs/diagnostics/session-0003/summary.json");
    expect_contains(p,"\"rotations\":");
    expect_contains(p,"\"truncated\":true");
    /* 4. Profile=diagnostic enables the session, max-session cap prunes old. */
    unsetenv("RGDS_P3_DIAG");unsetenv("RGDS_P3_DIAG_FILE_LIMIT_BYTES");
    unsetenv("RGDS_P3_DIAG_SESSION_LIMIT_BYTES");
    setenv("RGDS_P3_PROFILE","diagnostic",1);
    setenv("RGDS_P3_DIAG_MAX_SESSIONS","2",1);
    assert(rgds_p3_diag_start(root,identity,NULL)==1);
    char dir1[1024];path_in(dir1,sizeof dir1,root,"logs/diagnostics/session-0001");
    assert(!exists(dir1));
    path_in(p,sizeof p,root,"logs/diagnostics/session-0004/configuration.json");
    expect_contains(p,"\"requested_profile\":\"diagnostic\"");
    expect_contains(p,"\"effective_profile\":\"diagnostic\"");
    rgds_p3_diag_stop(0);
    unsetenv("RGDS_P3_PROFILE");
    puts("PASS: p3 diagnostic session files, recovery, limits/rotation, profile and clean stop");
    return 0;
}
