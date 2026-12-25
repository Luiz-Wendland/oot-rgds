#define _POSIX_C_SOURCE 200809L
#include "runtime_telemetry.h"
#include "p3_gate.h"
#include "p3_diag.h"
#include "frame_clock.h"
#include "runtime_audio.h"
#include "banana_platform.h"
#include "banana_audio_signal.h"
#include "gfx_rgds_gles.h"
#include "perf_overlay.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static uint64_t fake_now=1000000000ULL;
static int overlay_update_calls,overlay_set_audio_calls;
uint64_t PortRgds_MonotonicNs(void){return fake_now;}
void rgds_perf_overlay_set_audio(uint32_t underruns,uint32_t drops){
    (void)underruns;(void)drops;overlay_set_audio_calls++;
}
void rgds_perf_overlay_update(uint64_t now_ns,const struct RgdsFrameClock *clock){
    (void)now_ns;(void)clock;overlay_update_calls++;
}
int rgds_perf_overlay_enabled(void){return 0;}
int rgds_perf_overlay_mode(void){return RGDS_PERF_OFF;}
const struct RgdsPerfSnapshot *rgds_perf_overlay_snapshot(void){return NULL;}
struct RgdsPerfStats rgds_perf_overlay_stats(void){struct RgdsPerfStats s={0};return s;}
struct RgdsRenderStats rgds_gles_stats(void){struct RgdsRenderStats s={0};return s;}
int rgds_gles_batch_census(struct RgdsBatchCensus *out){(void)out;return 0;}
struct RgdsStallSpan rgds_gles_take_shader_stall_window(void){struct RgdsStallSpan s={0};return s;}
struct RgdsPoseHostStats rgds_platform_pose_host_stats(void){struct RgdsPoseHostStats s={0};return s;}
struct RgdsPanelStats rgds_platform_panel_stats(void){struct RgdsPanelStats s={0};return s;}
int rgds_frame_clock_percentiles(const struct RgdsFrameClock *c,double *p95,double *p99){
    (void)c;*p95=0;*p99=0;return 1;
}
int rgds_frame_clock_swap_percentiles(const struct RgdsFrameClock *c,double *p95,double *p99){
    (void)c;*p95=0;*p99=0;return 1;
}
static struct RgdsAudioQueueWindow fake_queue;
struct RgdsAudioStats rgds_audio_stats(void){
    struct RgdsAudioStats s={0};s.prime_target_frames=1024;s.device_buffer_frames=512;
    s.started=1;s.submitted_frames=2048;s.queued_frames=512;return s;
}
struct RgdsAudioQueueWindow rgds_audio_take_queue_window(void){
    struct RgdsAudioQueueWindow q=fake_queue;fake_queue=(struct RgdsAudioQueueWindow){0};return q;
}
struct RgdsAudioSignalStats rgds_audio_signal_stats(void){
    struct RgdsAudioSignalStats s={0};s.generated.frames=1024;s.generated.nonzero_frames=10;return s;
}
static void capture_start(const char *path,int *saved_fd,int *fd_out){
    fflush(stderr);
    *saved_fd=dup(STDERR_FILENO);
    assert(*saved_fd>=0);
    int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0600);
    assert(fd>=0);
    assert(dup2(fd,STDERR_FILENO)>=0);
    *fd_out=fd;
}
static void capture_finish(int saved_fd,int fd){
    fflush(stderr);
    dup2(saved_fd,STDERR_FILENO);
    close(saved_fd);close(fd);
}
static long file_size(const char *path){
    struct stat st;return stat(path,&st)==0?(long)st.st_size:0;
}
static void expect_contains(const char *path,const char *needle){
    FILE *f=fopen(path,"r");assert(f);
    char buf[65536];size_t n=fread(buf,1,sizeof buf-1,f);assert(!ferror(f));fclose(f);buf[n]=0;
    if(!strstr(buf,needle)){
        fprintf(stderr,"missing %s in %s\n",needle,path);assert(0);
    }
}
int main(void){
    assert(rgds_p3_telemetry_parse(NULL,NULL)==1);
    assert(rgds_p3_telemetry_parse("1",NULL)==1);
    assert(rgds_p3_telemetry_parse("0",NULL)==0);
    assert(rgds_p3_telemetry_parse("0","diagnostic")==0);
    assert(rgds_p3_telemetry_parse(NULL,"performance")==0);
    assert(rgds_p3_telemetry_parse(NULL,"benchmark")==0);
    assert(rgds_p3_telemetry_parse(NULL,"diagnostic")==1);
    assert(rgds_p3_telemetry_parse("1","performance")==1);
    unsetenv("RGDS_P3_TELEMETRY");unsetenv("RGDS_P3_PROFILE");unsetenv("RGDS_P3_DIAG");
    rgds_p3_telemetry_reload();
    assert(rgds_p3_telemetry_enabled()==1);

    char log1[]="/tmp/p3-telemetry-log-XXXXXX";
    int lf=mkstemp(log1);assert(lf>=0);close(lf);
    char log2[]="/tmp/p3-telemetry-off-XXXXXX";
    lf=mkstemp(log2);assert(lf>=0);close(lf);
    struct RgdsFrameClock c;memset(&c,0,sizeof c);
    c.logic_updates=100;c.canonical_draws=100;c.interpolated_draws=200;c.swap_requests=300;
    c.present_hz=60;c.presentation_epoch=1;c.timing.record_ns=900000000;
    c.timing.draw_ns=1200000000;c.timing.wait_ns=300000000;c.timing.swap_ns=150000000;
    struct RgdsRuntimeAudio a={0};a.audio_pumps=300;a.audio_pump_ns=900000000;
    int saved,fd;
    capture_start(log1,&saved,&fd);
    rgds_runtime_report_update(&c,&a,12,0,0);
    capture_finish(saved,fd);
    expect_contains(log1,"[p2-window] schema=1");
    expect_contains(log1,"[native-frame] logic=100");
    assert(overlay_update_calls==1&&overlay_set_audio_calls==1);
    /* Telemetry=0 keeps the same call order and audio counters but emits no
     * periodic stderr schema windows and skips diag-free work. */
    setenv("RGDS_P3_TELEMETRY","0",1);
    rgds_p3_telemetry_reload();
    assert(rgds_p3_telemetry_enabled()==0);
    c.logic_updates=200;
    int updates_before=overlay_update_calls;
    capture_start(log2,&saved,&fd);
    rgds_runtime_report_update(&c,&a,12,0,0);
    capture_finish(saved,fd);
    assert(file_size(log2)==0);
    assert(overlay_update_calls==updates_before+1);
    /* Explicit diagnostic JSONL still records its 100-tick audio window
     * while legacy telemetry stays silent. */
    char root[]="/tmp/p3-telemetry-diag-XXXXXX";
    assert(mkdtemp(root)!=NULL);
    setenv("RGDS_P3_DIAG","1",1);
    assert(rgds_p3_diag_start(root,"native=0123 source_sha256=abcd",NULL)==1);
    fake_queue=(struct RgdsAudioQueueWindow){.samples=2,.low_samples=1,.empty_samples=0,
        .min_frames=100,.max_frames=200};
    a.audio_pumps=7;a.audio_pump_ns=123456;
    c.logic_updates=300;
    capture_start(log2,&saved,&fd);
    rgds_runtime_report_update(&c,&a,12,0,0);
    capture_finish(saved,fd);
    assert(file_size(log2)==0);
    rgds_p3_diag_flush();
    char p[1024];
    snprintf(p,sizeof p,"%s/logs/diagnostics/session-0001/audio.jsonl",root);
    expect_contains(p,"\"event\":\"window\"");
    expect_contains(p,"\"queue_samples\":2");
    expect_contains(p,"\"audio_pumps_total\":7");
    expect_contains(p,"\"audio_pump_ns_total\":123456");
    rgds_p3_diag_stop(0);
    assert(!rgds_p3_diag_enabled());

    /* Legacy telemetry=1 + diag must see non-zero window values and p3_diag
     * must accumulate cumulative *_total fields across windows (R6-05). */
    setenv("RGDS_P3_TELEMETRY","1",1);rgds_p3_telemetry_reload();
    char root2[]="/tmp/p3-telemetry-diag2-XXXXXX";
    assert(mkdtemp(root2)!=NULL);
    assert(rgds_p3_diag_start(root2,"native=0123 source_sha256=abcd",NULL)==1);
    struct RgdsRuntimeAudio a2={0};
    c.logic_updates=100;a2.audio_pumps=5;a2.audio_pump_ns=100000;
    a2.audio_pump_peak=40000;a2.audio_gap_peak=2000000;
    a2.audio_opportunities_skipped=1;a2.audio_deadline_exits=1;
    a2.audio_boundary_pumps=3;a2.audio_wait_pumps=2;a2.audio_late_peak=1000;
    rgds_runtime_report_update(&c,&a2,12,0,0);
    c.logic_updates=200;a2.audio_pumps=6;a2.audio_pump_ns=200000;
    a2.audio_pump_peak=50000;a2.audio_gap_peak=3000000;
    a2.audio_opportunities_skipped=2;a2.audio_deadline_exits=3;
    a2.audio_boundary_pumps=4;a2.audio_wait_pumps=2;a2.audio_late_peak=2000;
    rgds_runtime_report_update(&c,&a2,12,0,0);
    rgds_p3_diag_flush();
    char p2[1024];
    snprintf(p2,sizeof p2,"%s/logs/diagnostics/session-0001/audio.jsonl",root2);
    expect_contains(p2,"\"audio_pumps_total\":11");
    expect_contains(p2,"\"audio_pump_ns_total\":300000");
    expect_contains(p2,"\"audio_boundary_pumps_total\":7");
    expect_contains(p2,"\"audio_wait_pumps_total\":4");
    expect_contains(p2,"\"audio_pump_peak_ns_total\":50000");
    rgds_p3_diag_stop(0);
    puts("PASS: telemetry gate preserves default schema, eliminates periodic stderr at 0, and keeps diagnostic JSONL live");
    return 0;
}
