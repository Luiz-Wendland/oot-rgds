#include "../port/perf_overlay.c"
#include <assert.h>
static struct Engine parse(const char *text){
    FILE *f=tmpfile();assert(f);assert(fputs(text,f)>=0);rewind(f);
    struct Engine e=parse_fdinfo(f);fclose(f);return e;
}
int main(void){
    struct Engine e=parse("drm-driver:\tpanfrost\ndrm-client-id:\t5\ndrm-curfreq-fragment:\t800000000 Hz\n");
    assert(e.valid&&!e.frag_ok&&!e.tiler_ok&&e.frag_cur.valid&&e.frag_cur.n==800000000);
    e=parse("drm-driver:\tpanfrost\ndrm-client-id:\t5\ndrm-engine-fragment:\t123456789 ns\ndrm-engine-vertex-tiler:\t987 ns\n");
    assert(e.valid&&e.frag_ok&&e.tiler_ok&&e.frag==123456789&&e.tiler==987);
    e=parse("drm-driver:\tpanfrost\ndrm-client-id:\t5\ndrm-engine-fragment:\t100 ns\ndrm-engine-vertex-tiler:\t12 Hz\n");
    assert(e.valid&&e.frag_ok&&!e.tiler_ok);
    e=parse("drm-driver:\tother\ndrm-client-id:\t5\ndrm-engine-fragment:\t100 ns\n");
    assert(!e.valid);
    e=parse("drm-driver:\tpanfrost\ndrm-client-id:\t5\ndrm-cycles-fragment:\t400000000\ndrm-maxfreq-fragment:\t800000000 Hz\ndrm-total-memory:\t64 MiB\ndrm-resident-memory:\t32768 KiB\ndrm-active-memory:\t1048576\ndrm-shared-memory:\t0\ndrm-purgeable-memory:\t9 MB\n");
    assert(e.valid&&e.frag_cycles.valid&&e.frag_max.valid);
    assert(e.total.valid&&e.total.n==67108864&&e.resident.valid&&e.resident.n==33554432);
    assert(e.active.valid&&e.active.n==1048576&&e.shared.valid&&e.shared.n==0&&!e.purgeable.valid);
    struct Counter old={0,1},freq={800000000,1};
    struct RgdsPerfValue peak=peak_delta(old,e.frag_cycles,freq,e.frag_max,1000000000ULL);
    assert(peak.valid&&peak.value==50.0);
    assert(!peak_delta(old,e.frag_cycles,freq,(struct Counter){600000000,1},1000000000ULL).valid);
    assert(!peak_delta(old,e.frag_cycles,freq,freq,100000000ULL).valid);
    assert(!common_frequency(freq,(struct Counter){600000000,1}).valid);
    struct RgdsPerfValue v=engine_delta(100,350,1000);assert(v.valid&&v.value==25.0);
    assert(!engine_delta(100,1200,1000).valid);
    assert(!engine_delta(100,99,1000).valid);
    struct RgdsPerfSnapshot s={0};s.gpu_profiling=1;s.gpu_fragment_percent=value(42);
    s.interp_hz=value(40.0);s.cpu_core_percent[0]=value(12);s.audio_valid=1;s.audio_underruns=2;s.audio_drops=1;
    char lines[RGDS_PERF_ROWS][RGDS_PERF_COLS+1];rgds_perf_overlay_format(&s,lines);
    assert(strstr(lines[6],"GPU SYS N/A"));assert(strstr(lines[7],"GPU GAME EST F 42% T N/A"));assert(strstr(lines[6],"PF PROF ON"));assert(strstr(lines[8],"GPU PEAK EST"));assert(strstr(lines[9],"GPU MHZ NOW"));
    assert(strstr(lines[15],"INTERP 40.0/S")&&!strstr(lines[15],"INTERP FPS"));
    assert(strstr(lines[16],"CORES 12% N/A N/A N/A"));
    assert(strstr(lines[17],"AUDIO UND 2 DROP 1"));
    /* Actual sampler cadence and reset epochs: no extra polling when
     * the mode changes mid-window, no blended FPS or engine rate across
     * a resume, and normal measurements recover on the next sample. */
    struct RgdsFrameClock clock={0};
    rgds_perf_overlay_set_enabled(1);
    rgds_perf_overlay_update(NS,&clock);
    assert(p.stats.samples==1&&!p.snapshot.draw_fps.valid);
    clock.logic_updates=20;clock.canonical_draws=20;clock.interpolated_draws=40;clock.swap_requests=60;
    rgds_perf_overlay_update(2*NS-1,&clock);
    assert(p.stats.samples==1);
    rgds_perf_overlay_update(2*NS,&clock);
    assert(p.stats.samples==2&&p.snapshot.draw_fps.valid&&p.snapshot.draw_fps.value==60.0);
    clock.presentation_epoch++;
    clock.logic_updates+=10;clock.canonical_draws+=10;clock.swap_requests+=10;
    rgds_perf_overlay_update(2*NS+NS/2,&clock);
    assert(p.stats.samples==2);
    rgds_perf_overlay_update(3*NS,&clock);
    assert(p.stats.samples==3&&!p.snapshot.draw_fps.valid&&!p.snapshot.cpu_game_percent.valid);
    assert(!p.snapshot.gpu_fragment_percent.valid&&!p.snapshot.gpu_tiler_percent.valid);
    clock.logic_updates+=20;clock.canonical_draws+=20;clock.swap_requests+=20;
    rgds_perf_overlay_update(4*NS,&clock);
    assert(p.stats.samples==4&&p.snapshot.draw_fps.valid&&p.snapshot.draw_fps.value==20.0);
    rgds_perf_overlay_update(8*NS,&clock);
    assert(p.stats.samples==5&&!p.snapshot.draw_fps.valid);
    rgds_perf_overlay_set_enabled(0);
    rgds_perf_overlay_update(9*NS,&clock);
    assert(p.stats.samples==5&&!rgds_perf_overlay_snapshot());
    rgds_perf_overlay_set_mode(RGDS_PERF_SIMPLE);
    rgds_perf_overlay_update(10*NS,&clock);
    assert(p.stats.samples==6&&p.last_discovery==0&&!p.snapshot.logic_hz.valid);
    clock.logic_updates+=20;clock.canonical_draws+=20;clock.interpolated_draws+=40;clock.swap_requests+=60;
    rgds_perf_overlay_update(11*NS,&clock);
    assert(p.stats.samples==7&&p.snapshot.logic_hz.value==20.0&&p.snapshot.swap_hz.value==60.0);
    assert(!p.snapshot.cpu_game_percent.valid&&!p.snapshot.gpu_clock_mhz.valid&&!p.snapshot.draw_p95_ms.valid);
    assert(overlay_height()==RGDS_PERF_SIMPLE_H&&p.last_discovery==0);
    format_simple(&p.snapshot,lines);
    assert(!strcmp(lines[0],"PRESENTATION 60.0/S HOST")&&!strcmp(lines[1],"LOGIC 20.0 HZ")&&!lines[2][0]);
    rgds_perf_overlay_set_mode(RGDS_PERF_DETAILED);
    rgds_perf_overlay_update(12*NS,&clock);
    assert(p.stats.samples==8&&!p.snapshot.swap_hz.valid&&overlay_height()==RGDS_PERF_H);
    rgds_perf_overlay_set_mode(RGDS_PERF_OFF);
    assert(!rgds_perf_overlay_snapshot());
    puts("PASS: Panfrost fdinfo scope, partial counters, invalid samples, stock-driver overlay labels, 1 Hz sampling and presentation epochs");
    return 0;
}
