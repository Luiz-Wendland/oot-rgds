#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include "banana_platform.h"
#include "banana_backlight.h"
#include "gfx_rgds_gles.h"
#include "rgds_panel.h"
#include "rgds_settings_panel.h"
#include "perf_overlay.h"
#include "dobra_frame.h"
#include "port_minimap.h"
#include "desktop_input.h"
#include "banana_physical_input.h"
#include "platform_identity.h"
#include "platform_controller.h"
#include "platform_evdev.h"
#include "platform_lifecycle.h"
#include "platform_display.h"
#include "platform_settings.h"
#include "platform_ui.h"
#include "banana_input_remap.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>
static struct RgdsDisplay display;
static struct RgdsController controller;
static int handheld_input,input_suspended,input_trace;
static int input_board;
static struct RgdsInputScript desktop_script;
static int scripted;
static struct RgdsPlatformUi ui;
static uint16_t buttons;
static signed char sx,sy;
static int quit,platform_failed,probe_active;
static volatile sig_atomic_t stop_requested;
static int stop_reported;

/* Private on-device benchmark mode. Enabled only by RGDS_BENCH_MAP; normal
 * launches and --desktop are untouched. It boots straight into a fixed scene,
 * allows the existing tick-exact input script in handheld mode, and ends the
 * process after warmup + measured logic updates. */
struct RgdsBenchmarkState {
    int parsed, active;
    const char *map_name;
    unsigned entrance, warmup, measure, total, tick;
    uint64_t measure_start_ns;
    int playing, finished, stop_pending;
};
static struct RgdsBenchmarkState benchmark;
static uint64_t mono_ns(void);
static int bench_parse_hex(const char *raw, unsigned *out) {
    unsigned value = 0, any = 0;
    if (!raw || !*raw) return 0;
    if (raw[0] == '0' && (raw[1] == 'x' || raw[1] == 'X')) raw += 2;
    for (; *raw; raw++) {
        unsigned digit;
        if (*raw >= '0' && *raw <= '9') digit = (unsigned)(*raw - '0');
        else if (*raw >= 'a' && *raw <= 'f') digit = (unsigned)(*raw - 'a' + 10);
        else if (*raw >= 'A' && *raw <= 'F') digit = (unsigned)(*raw - 'A' + 10);
        else return 0;
        value = value * 16u + digit;
        if (value > 0xFFFFu) return 0;
        any = 1;
    }
    if (!any) return 0;
    *out = value;
    return 1;
}
static unsigned bench_env_uint(const char *name, unsigned fallback, unsigned lo, unsigned hi) {
    const char *raw = getenv(name);
    unsigned value = 0;
    if (!raw || !*raw) return fallback;
    for (const unsigned char *p = (const unsigned char *)raw; *p; p++) {
        if (*p < '0' || *p > '9') return fallback;
        value = value * 10u + (unsigned)(*p - '0');
        if (value > hi) return fallback;
    }
    return value < lo ? fallback : value;
}
static void benchmark_parse(void) {
    if (benchmark.parsed) return;
    benchmark.parsed = 1;
    benchmark.active = 0;
    benchmark.map_name = NULL;
    const char *map = getenv("RGDS_BENCH_MAP");
    if (!map || !*map) return;
    if (!strcmp(map, "kakariko") || !strcmp(map, "spot01")) {
        benchmark.map_name = "kakariko";
        benchmark.entrance = 0x0DB; /* ENTR_KAKARIKO_VILLAGE_0 */
    } else if (!strcmp(map, "zoras") || !strcmp(map, "zoras-domain") || !strcmp(map, "spot07")) {
        benchmark.map_name = "zoras";
        benchmark.entrance = 0x108; /* ENTR_ZORAS_DOMAIN_0 */
    } else if (!strcmp(map, "hyrule") || !strcmp(map, "hyrule-field") || !strcmp(map, "spot00")) {
        benchmark.map_name = "hyrule";
        benchmark.entrance = 0x0CD; /* ENTR_HYRULE_FIELD_0 */
    } else {
        fprintf(stderr, "[bench] unknown RGDS_BENCH_MAP=%s\n", map);
        return;
    }
    const char *override = getenv("RGDS_BENCH_ENTRANCE");
    if (override && *override) {
        unsigned parsed = 0;
        if (bench_parse_hex(override, &parsed)) benchmark.entrance = parsed;
        else fprintf(stderr, "[bench] invalid RGDS_BENCH_ENTRANCE=%s; using map default\n", override);
    }
    benchmark.active = 1;
}
int PortBenchmark_Entrance(void) {
    benchmark_parse();
    return benchmark.active ? (int)benchmark.entrance : -1;
}
void PortBenchmark_PlayBegin(void) {
    if (PortBenchmark_Entrance() < 0) return;
    benchmark.warmup = bench_env_uint("RGDS_BENCH_WARMUP", 200, 1, 100000);
    benchmark.measure = bench_env_uint("RGDS_BENCH_MEASURE", 400, 1, 100000);
    if (benchmark.warmup > 100000u - benchmark.measure) benchmark.measure = 100000u - benchmark.warmup;
    benchmark.total = benchmark.warmup + benchmark.measure;
    benchmark.tick = 0;
    benchmark.measure_start_ns = 0;
    benchmark.playing = 1;
    benchmark.finished = 0;
    benchmark.stop_pending = 0;
    if (scripted && desktop_script.count) {
        desktop_script.tick = 0;
        desktop_script.next = 0;
    }
    fprintf(stderr, "[bench] CONFIG map=%s entrance=0x%03x warmup=%u measure=%u total=%u route_intervals=%u scripted=%d\n",
            benchmark.map_name, benchmark.entrance, benchmark.warmup, benchmark.measure,
            benchmark.total, scripted ? desktop_script.count : 0, scripted);
}
void PortBenchmark_AfterUpdate(int scene, int room, float x, float y, float z, int yaw) {
    if (!benchmark.playing || benchmark.finished) return;
    unsigned tick = ++benchmark.tick;
    if (tick == benchmark.warmup) {
        fprintf(stderr, "[bench] CHECK tick=%u scene=%x room=%d pos=%.1f,%.1f,%.1f yaw=%d\n",
                tick, (unsigned)scene & 0xffffu, room, x, y, z, yaw);
        benchmark.measure_start_ns = mono_ns();
        fprintf(stderr, "[bench] MEASURE_START tick=%u\n", tick);
    } else if (tick > benchmark.warmup && tick < benchmark.total &&
               ((tick - benchmark.warmup) % 100u) == 0u) {
        fprintf(stderr, "[bench] CHECK tick=%u scene=%x room=%d pos=%.1f,%.1f,%.1f yaw=%d\n",
                tick, (unsigned)scene & 0xffffu, room, x, y, z, yaw);
    }
    if (tick == benchmark.total) {
        fprintf(stderr, "[bench] CHECK tick=%u scene=%x room=%d pos=%.1f,%.1f,%.1f yaw=%d\n",
                tick, (unsigned)scene & 0xffffu, room, x, y, z, yaw);
        double seconds = benchmark.measure_start_ns
            ? (double)(mono_ns() - benchmark.measure_start_ns) / 1000000000.0 : 0.0;
        fprintf(stderr, "[bench] MEASURE_END tick=%u seconds=%.6f\n", tick, seconds);
        benchmark.finished = 1;
        benchmark.stop_pending = 1; /* let the final frame/window report complete */
    }
}
static void request_stop(int signo){stop_requested=signo;}

/* Install before SDL so its default quit handling preserves these handlers.
 * All save, display and audio work stays on the normal shutdown path. */
int rgds_platform_install_shutdown(void){
    struct sigaction action={0};
    action.sa_handler=request_stop;
    action.sa_flags=SA_RESTART;
    sigemptyset(&action.sa_mask);
    return !sigaction(SIGTERM,&action,NULL)&&!sigaction(SIGINT,&action,NULL)&&
           !sigaction(SIGHUP,&action,NULL);
}
static struct RgdsF2Device f2={.fd=-1};
static struct RgdsLifecycle lifecycle={.lid_fd=-1};
static int platform_desktop;
static int fallback_settings(void){return !f2.available||!handheld_input;}
static void open_settings(void){
    if(rgds_ui_open(&ui))rgds_controller_clear_latch(&controller);
}
static struct RgdsPanelStats panel_stats;
static void poll_events(void);
static uint64_t mono_ns(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;}
static void trace_axis_event(const SDL_Event *e){
    static int have[2][SDL_CONTROLLER_AXIS_MAX];
    static int32_t instance[2][SDL_CONTROLLER_AXIS_MAX];
    static Sint16 previous[2][SDL_CONTROLLER_AXIS_MAX];
    int joy=e->type==SDL_JOYAXISMOTION;
    unsigned axis=joy?e->jaxis.axis:e->caxis.axis;
    int32_t id=joy?(int32_t)e->jaxis.which:(int32_t)e->caxis.which;
    Sint16 value=joy?e->jaxis.value:e->caxis.value;
    if(axis>=SDL_CONTROLLER_AXIS_MAX)return;
    int report=!have[joy][axis]||instance[joy][axis]!=id||
        (value<0)!=(previous[joy][axis]<0)||value==0||previous[joy][axis]==0||
        abs((int)value-(int)previous[joy][axis])>=2048;
    if(report)fprintf(stderr,"[physical-axis] source=%s instance=%d axis=%u value=%d previous=%d focus_suspended=%d probe=%d scripted=%d\n",
        joy?"joy":"controller",(int)id,axis,(int)value,
        have[joy][axis]&&instance[joy][axis]==id?(int)previous[joy][axis]:0,
        input_suspended,probe_active,scripted);
    have[joy][axis]=1;instance[joy][axis]=id;previous[joy][axis]=value;
}
static void trace_sample(const char *stage,unsigned mask,int x,int y,int cx,int cy){
    static int have,old_x,old_y,old_cx,old_cy;
    static unsigned old_mask;
    if(input_trace&&(!have||mask!=old_mask||x!=old_x||y!=old_y||cx!=old_cx||cy!=old_cy)){
        fprintf(stderr,"[physical-sample] stage=%s mask=%04x stick=%d,%d camera=%d,%d\n",
                stage,mask,x,y,cx,cy);
        have=1;old_mask=mask;old_x=x;old_y=y;old_cx=cx;old_cy=cy;
    }
}
static void trace_f2_state(const char *stage){
    static int have,available,down,fd;
    if(input_trace&&(!have||available!=f2.available||down!=f2.down||fd!=f2.fd)){
        fprintf(stderr,"[physical-evdev] stage=%s device=F2-Home-Back available=%d down=%d fd=%d\n",
                stage,f2.available,f2.down,f2.fd);
        have=1;available=f2.available;down=f2.down;fd=f2.fd;
    }
}
struct RgdsPanelStats rgds_platform_panel_stats(void){return panel_stats;}
struct RgdsPoseHostStats rgds_platform_pose_host_stats(void){return display.stats;}
struct RgdsDisplayGeometry rgds_platform_display_geometry(void){return rgds_display_geometry(&display);}
void rgds_platform_display_info(const char **backend,const char **reason,int *ww,int *wh){
    if(backend)*backend=rgds_display_backend(&display)?"kms":"sdl";
    if(reason)*reason=rgds_display_backend_reason(&display);
    int w=0,h=0;rgds_display_window_size(&display,&w,&h);
    if(ww)*ww=w;
    if(wh)*wh=h;
}
/* These symbols used to live in 3ds_main.c. The donor game exports their
 * values directly. They do not replace game-side handling. */
int gPortInCutscene,gPortMenuInput;
unsigned gPortPlaySerial;
signed char gPortCamX,gPortCamY;
static int reject(const char *why){fprintf(stderr,"[platform] %s: %s\n",why,SDL_GetError());platform_failed=quit=1;return 0;}
int PortRgds_AutosavePlatformBlocked(void){
    return !rgds_display_is_open(&display)||rgds_lifecycle_suspended(&lifecycle)||input_suspended||
        rgds_ui_is_open(&ui)||platform_failed||probe_active;
}
int rgds_platform_open(int desktop){
    if(rgds_display_is_open(&display))return 0;
    platform_failed=quit=0;rgds_display_reset(&display);probe_active=0;scripted=0;
    rgds_f2_reset(&f2);rgds_ui_begin(&ui);
    platform_desktop=desktop;
    handheld_input=!desktop;input_suspended=0;input_trace=0;
    input_board=desktop?RGDS_BOARD_UNKNOWN:rgds_platform_identity_detect();
    rgds_controller_clear_hotkeys(&controller);
    rgds_controller_unbind(&controller);
    rgds_lifecycle_init(&lifecycle);
    const char *trace=getenv("RGDS_INPUT_TRACE");input_trace=trace&&!strcmp(trace,"1");
    fprintf(stderr,"[physical-input] input_trace=%d\n",input_trace);
    memset(&panel_stats,0,sizeof panel_stats);
    int benchmark_mode=PortBenchmark_Entrance()>=0;
    const char *script=(desktop||benchmark_mode)?getenv("RGDS_DESKTOP_INPUT"):NULL;
    if(script){
        if(!rgds_input_load(&desktop_script,script)){reject("invalid private input script");goto error;}
        scripted=1;
        fprintf(stderr,"[%s] loaded %u input intervals\n",benchmark_mode?"bench":"desktop",desktop_script.count);
    }
    if(!desktop&&!rgds_platform_identity_firmware_ok(input_board))
        fprintf(stderr,"[platform] warning: unrecognized BananaOS version/board; continuing\n");
    if(!desktop){
        if(!rgds_display_prepare_handheld()){reject("configure stacked display");goto error;}
        fprintf(stderr,"[physical-input] board=%s right_axes=%s\n",rgds_board_name(input_board),
            input_board==RGDS_BOARD_PLUS?"masked":"enabled (original or unknown board)");
        rgds_controller_install_mappings(input_board);
    }
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0");SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS,"0");
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER|SDL_INIT_EVENTS)<0){reject("SDL_Init");goto error;}
    if(handheld_input)rgds_controller_register_mappings(input_board);
    const char *display_error=rgds_display_open(&display,desktop);
    if(display_error){reject(display_error);goto error;}
    int dw,dh;rgds_display_drawable(&display,&dw,&dh);
    if(desktop)rgds_settings_set_resolution_mask(UINT32_C(0x0f));
    else if(input_board==RGDS_BOARD_ORIGINAL)rgds_settings_set_resolution_mask(UINT32_C(0x07));
    else if(input_board==RGDS_BOARD_PLUS)rgds_settings_set_resolution_mask(UINT32_C(0x0f));
    /* Unknown handheld firmware retains the settings module's prior/default
     * capability contract; do not infer a board from display dimensions. */
    if(!rgds_platform_register_settings(&ui.panel,input_board==RGDS_BOARD_ORIGINAL)){
        reject("graphics settings registration");goto error;
    }
    if(!desktop&&!rgds_banana_enable_panels("/run/banana/panel-off","/sys/class/backlight")){platform_failed=quit=1;goto error;}
    if(!desktop&&!rgds_display_set_vsync(&display))fprintf(stderr,"[platform] swap interval unavailable; native pacing must be measured\n");
    rgds_ui_init_panels(&ui);
    if(handheld_input){rgds_f2_scan(&f2);rgds_lifecycle_scan(&lifecycle,handheld_input);}
    rgds_controller_scan(&controller,handheld_input,f2.down);
    if(handheld_input)rgds_controller_f2_event(&controller,f2.down,0);
    fprintf(stderr,"[platform] stacked drawable %dx%d renderer=%s\n",dw,dh,rgds_gles_renderer());return 1;
error:rgds_platform_close();return 0;
}
void rgds_platform_close(void){rgds_display_discard(&display);rgds_audio_close();rgds_gles_set_menu_visible(0);rgds_f2_close(&f2);rgds_lifecycle_close(&lifecycle);rgds_display_close_context(&display);rgds_controller_close(&controller,f2.down);rgds_display_close_window(&display);SDL_Quit();}
int rgds_platform_should_quit(void){
    if(input_trace&&stop_requested&&!stop_reported){
        fprintf(stderr,"[physical-exit] origin=signal signo=%d\n",(int)stop_requested);
        stop_reported=1;
    }
    return quit||stop_requested;
}
int rgds_platform_failed(void){return platform_failed;}
int rgds_platform_is_suspended(void){return rgds_display_is_open(&display)&&!quit&&(rgds_lifecycle_suspended(&lifecycle));}
int rgds_platform_take_resumed(void){return rgds_lifecycle_take_resumed(&lifecycle);}
void rgds_platform_poll_presentation_state(void){
    if(!rgds_display_is_open(&display)||quit)return;
    rgds_lifecycle_poll(&lifecycle);rgds_lifecycle_check_resume(&lifecycle);
    if(rgds_lifecycle_blocked(&lifecycle)||input_suspended||scripted||probe_active)return;
    /* F2 lives on a separate nonblocking evdev descriptor. SDL
     * events alone cannot discover this chord during a pose wait.
     * Only open the menu owner here; no N64 input commit, settings
     * application, GL work or direct swap. The sealed record still
     * finishes its mandatory canonical in the clock. */
    rgds_f2_poll(&f2,&controller,handheld_input,input_suspended);
    trace_f2_state("presentation");
    if(rgds_controller_take_settings(&controller))open_settings();
}
#ifdef RGDS_PLATFORM_TESTING
void rgds_platform_test_pending_resume(void){rgds_lifecycle_mark_resumed(&lifecycle);}
void rgds_platform_test_request_exit(void){rgds_ui_request_exit(&ui);}
int rgds_platform_test_settings_feedback(void){return ui.settings.menu.error;}
void rgds_platform_test_f2_chord(void){
    /* Inject the existing detector's output, not a different menu
     * path. Real evdev/SDL chord recognition still needs a device. */
    rgds_controller_f2_event(&controller,1,1);
    rgds_controller_f2_event(&controller,0,0);
}
#endif
int rgds_platform_presentation_blocked(void){
    return !rgds_display_is_open(&display)||rgds_platform_should_quit()||
           rgds_lifecycle_blocked(&lifecycle)||rgds_ui_is_open(&ui);
}
void rgds_platform_on_suspend(void){
    if(input_trace)fprintf(stderr,"[physical-suspend] transition=suspend source=lifecycle\n");
    rgds_display_discard(&display); /* a pre-suspend backbuffer must never be presented later */
    rgds_display_suspend(&display);
    buttons=0;sx=sy=gPortCamX=gPortCamY=0;
    rgds_ui_reset_input(&ui);
    rgds_controller_clear_latch(&controller);
    rgds_controller_block_held(&controller);
    rgds_controller_clear_hotkeys(&controller);
    rgds_audio_set_paused(1);
    fflush(NULL);
    fprintf(stderr,"[platform] suspended: input neutralized, audio paused, buffers flushed\n");
}
int rgds_platform_suspend_tick(void){
    if(!rgds_display_is_open(&display)||quit)return 0;
    poll_events();rgds_f2_poll(&f2,&controller,handheld_input,input_suspended);trace_f2_state("suspend-tick");rgds_lifecycle_poll(&lifecycle);rgds_lifecycle_check_resume(&lifecycle);
    return !quit;
}
int rgds_platform_restore_after_resume(int present_now){
    if(!rgds_display_is_open(&display)||quit)return 0;
    if(input_trace)fprintf(stderr,"[physical-suspend] transition=resume source=lifecycle\n");
    rgds_display_discard(&display); /* resume owns a fresh complete composition */
    (void)rgds_lifecycle_take_resumed(&lifecycle);
    buttons=0;sx=sy=gPortCamX=gPortCamY=0;
    rgds_ui_reset_input(&ui);
    rgds_controller_clear_latch(&controller);
    rgds_controller_block_held(&controller);
    rgds_controller_clear_hotkeys(&controller);
    if(f2.down)rgds_controller_f2_event(&controller,1,0);
    rgds_f2_sync_chord(&f2,&controller);
    rgds_audio_resync();
    if(!rgds_display_restore_context(&display))
        return reject("GLES state invalid after resume");
    if(!platform_desktop&&!rgds_banana_enable_panels("/run/banana/panel-off","/sys/class/backlight"))
        return reject("panel restore failed after resume");
    rgds_ui_draw_restore(&ui,fallback_settings());
    rgds_gles_set_menu_visible(ui.settings.menu.open||ui.exit_confirm);
    if(!rgds_gles_bottom(rgds_ui_pixels(&ui)))return reject("bottom restore failed after resume");
    rgds_display_present_lower(&display,1);
    if(present_now){
        if(rgds_display_present_menu(&display,1)){ui.exit_restore_pending=0;}
        else return reject("compose failed after resume");
    }else if(rgds_ui_is_open(&ui))ui.needs_present=1;
    rgds_audio_set_paused(rgds_ui_is_open(&ui));
    rgds_lifecycle_rebase(&lifecycle);
    fprintf(stderr,"[platform] resumed: audio resynced, GLES verified, dual-screen restored; direct_swap=%d\n",!!present_now);
    return 1;
}
int rgds_platform_on_resume(void){return rgds_platform_restore_after_resume(1);}
int rgds_platform_menu_open(void){
    return rgds_display_is_open(&display)&&!quit&&rgds_ui_is_open(&ui);
}
void rgds_platform_menu_tick(void){
    if(!rgds_display_is_open(&display)||quit)return;
    poll_events();rgds_f2_poll(&f2,&controller,handheld_input,input_suspended);trace_f2_state("menu-tick");rgds_controller_scan(&controller,handheld_input,f2.down);rgds_lifecycle_poll(&lifecycle);rgds_lifecycle_check_resume(&lifecycle);
    if(quit){rgds_gles_set_menu_visible(0);return;}
    /* The owner loop handles resume before any more menu input or swaps. */
    if(rgds_lifecycle_blocked(&lifecycle)){
        if(input_trace)fprintf(stderr,"[physical-block] reason=menu-lifecycle-blocked\n");
        return;
    }
    unsigned actions=rgds_controller_take_actions(&controller);
    if(ui.exit_confirm){
        unsigned edge=rgds_ui_menu_edges(&ui.menu_input,
            rgds_controller_menu_buttons(&controller,0),
            rgds_controller_menu_buttons(&controller,1),
            rgds_controller_hotkey_held(&controller),mono_ns());
        (void)rgds_ui_exit_button(&ui,edge);
        if(rgds_ui_exit_confirmed(&ui)){quit=1;return;}
        rgds_controller_clear_latch(&controller);
        if(ui.exit_confirm){
            int changed=rgds_ui_draw(&ui,fallback_settings());
            if(changed){
                if(!rgds_gles_bottom(rgds_ui_pixels(&ui))){reject("exit confirmation bottom upload failed");return;}
            }
            rgds_display_present_lower(&display,changed);
            if(changed||ui.needs_present){
                rgds_display_discard(&display);
                rgds_gles_set_menu_visible(1);
                if(rgds_display_present_menu(&display,0)){
                    ui.needs_present=0;ui.exit_restore_pending=0;
                }
                else fprintf(stderr,"[platform] exit confirmation presentation deferred; retrying\n");
            }
            ui.touch.queued=0;return;
        }
    }
    if(input_trace&&actions)
        fprintf(stderr,"[physical-exit] origin=controller-hotkey actions=%u context=menu\n",actions);
    if(actions&RGDS_HOTKEY_QUIT){rgds_ui_request_exit(&ui);}
    if(actions&RGDS_HOTKEY_SETTINGS)open_settings();
    if(rgds_ui_is_open(&ui)&&rgds_controller_present(&controller)&&!input_suspended){
        unsigned now_btns=rgds_controller_menu_buttons(&controller,0);
        uint64_t now=mono_ns();
        unsigned raw=ui.menu_input.armed?0:rgds_controller_menu_buttons(&controller,1);
        int held=ui.menu_input.armed?0:rgds_controller_hotkey_held(&controller);
        unsigned edge=rgds_ui_menu_edges(&ui.menu_input,now_btns,raw,held,now);
        if(edge)rgds_ui_menu_navigate(&ui,edge);
    }
    if(!rgds_controller_present(&controller)||input_suspended)rgds_ui_clear_navigation(&ui.menu_input);
    rgds_controller_clear_latch(&controller);
    if(input_suspended)rgds_ui_cancel_touch(&ui);
    (void)rgds_ui_owns_tick(&ui,0);
    int changed=rgds_ui_draw(&ui,fallback_settings());
    if(changed){
        if(!rgds_gles_bottom(rgds_ui_pixels(&ui))){reject("menu bottom upload failed");return;}
    }
    rgds_display_present_lower(&display,changed);
    if(changed||ui.needs_present){
        /* Direct menu composition consumes the backbuffer; never leave
         * a prior native-pose token available for a second swap. */
        rgds_display_discard(&display);
        rgds_gles_set_menu_visible(ui.settings.menu.open||ui.exit_confirm);
        if(rgds_display_present_menu(&display,0)){
            ui.needs_present=0;ui.exit_restore_pending=0;
        }
        else fprintf(stderr,"[platform] menu presentation deferred; retrying\n");
    }
    ui.touch.queued=0;
}
void rgds_platform_discard_pose(void){rgds_display_discard(&display);}
uint64_t rgds_platform_swap_requests(void){return display.swaps;}
static void poll_kms_touch_events(void){
    int ev=0;int64_t contact=0;double x=0,y=0;
    while(rgds_display_poll_touch(&display,&ev,&contact,&x,&y)){
        if(input_suspended)continue;
        int type=ev==0?RGDS_TOUCH_DOWN:ev==2?RGDS_TOUCH_UP:RGDS_TOUCH_MOVE;
        struct RgdsUiTouchResult result=rgds_ui_finger(&ui,type,contact,x,y,1024,1536,fallback_settings());
        if(result.opened)rgds_controller_clear_latch(&controller);
        if(probe_active&&ev!=1)
            fprintf(stderr,"[panel-probe] touch type=%u raw=%.5f,%.5f accepted=%d logical=%d,%d\n",
                    (unsigned)type,x,y,result.accepted,ui.touch.x,ui.touch.y);
    }
}
static void poll_events(void){
    poll_kms_touch_events();
    SDL_Event e;
    while(SDL_PollEvent(&e)){
        if(input_trace&&(e.type==SDL_CONTROLLERBUTTONDOWN||e.type==SDL_CONTROLLERBUTTONUP||
                         e.type==SDL_JOYBUTTONDOWN||e.type==SDL_JOYBUTTONUP)){
            int ce=e.type==SDL_CONTROLLERBUTTONDOWN||e.type==SDL_CONTROLLERBUTTONUP;
            int32_t id=ce?(int32_t)e.cbutton.which:(int32_t)e.jbutton.which;
            unsigned key=ce?e.cbutton.button:e.jbutton.button;
            fprintf(stderr,"[physical-event] kind=%s instance=%d button=%u down=%d focus_suspended=%d probe=%d scripted=%d menu=%d release_pending=%d selected_instance=%d latch_active=%d\n",
                ce?"controller":"joy",(int)id,key,
                e.type==SDL_CONTROLLERBUTTONDOWN||e.type==SDL_JOYBUTTONDOWN,
                input_suspended,probe_active,scripted,rgds_ui_is_open(&ui),
                ui.menu_input.release_pending,(int)controller.latch.instance,controller.latch.active);
        }else if(input_trace&&(e.type==SDL_CONTROLLERAXISMOTION||e.type==SDL_JOYAXISMOTION)){
            trace_axis_event(&e);
        }
        if(e.type==SDL_QUIT){
            if(input_trace)fprintf(stderr,"[physical-exit] origin=SDL_QUIT\n");
            fprintf(stderr,"[platform] SDL_QUIT received\n");quit=1;
        }
        else if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){
            if(input_trace)fprintf(stderr,"[physical-focus] transition=lost suspended_before=%d\n",input_suspended);
            fprintf(stderr,"[platform] focus lost; clearing input\n");rgds_ui_reset_input(&ui);buttons=0;sx=sy=0;
            input_suspended=1;rgds_controller_clear_latch(&controller);rgds_controller_clear_hotkeys(&controller);
            rgds_controller_block_held(&controller);
            if(f2.down)rgds_controller_f2_event(&controller,1,0);
        }else if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED){
            if(input_trace)fprintf(stderr,"[physical-focus] transition=gained suspended_before=%d\n",input_suspended);
            int lost_focus=input_suspended;
            input_suspended=0;rgds_controller_clear_latch(&controller);rgds_controller_clear_hotkeys(&controller);
            if(lost_focus)rgds_controller_block_held(&controller);
            if(f2.down)rgds_controller_f2_event(&controller,1,0);
            rgds_f2_sync_chord(&f2,&controller);
        }else if(e.type==SDL_CONTROLLERDEVICEADDED||e.type==SDL_CONTROLLERDEVICEREMOVED)rgds_controller_scan(&controller,handheld_input,f2.down);
        else if(e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT&&
                e.button.which!=(Uint32)-1&&!input_suspended){
            int w,h,ww,wh;
            rgds_display_drawable(&display,&w,&h);rgds_display_window_size(&display,&ww,&wh);
            if(rgds_ui_mouse(&ui,e.button.x,e.button.y,ww,wh,w,h,fallback_settings()))
                rgds_controller_clear_latch(&controller);
        }
        else if((e.type==SDL_JOYBUTTONDOWN||e.type==SDL_JOYBUTTONUP)&&input_trace){
            fprintf(stderr,"[physical-raw] instance=%d button=%u down=%d\n",(int)e.jbutton.which,
                (unsigned)e.jbutton.button,e.type==SDL_JOYBUTTONDOWN);
        }
        else if((e.type==SDL_CONTROLLERBUTTONDOWN||e.type==SDL_CONTROLLERBUTTONUP)&&
                !input_suspended&&!probe_active&&!scripted){
            rgds_controller_button_event(&controller,e.cbutton.which,e.cbutton.button,
                e.type==SDL_CONTROLLERBUTTONDOWN,!rgds_ui_is_open(&ui)&&!ui.menu_input.release_pending,input_trace);
        }
        else if(e.type==SDL_FINGERDOWN||e.type==SDL_FINGERMOTION||e.type==SDL_FINGERUP){
            /* Focus can be lost earlier in this same SDL queue batch. Drop
             * touch input until a real FOCUS_GAINED event is consumed, but
             * keep polling the queue so focus/lifecycle events still run. */
            if(input_suspended)continue;
            if(handheld_input){
                int source=rgds_evdev_touch_source(e.tfinger.touchId);
                if(input_trace&&e.type==SDL_FINGERDOWN)
                    fprintf(stderr,"[physical-touch] id=%lld source=%s\n",(long long)e.tfinger.touchId,
                        source==RGDS_TOUCH_SOURCE_UPPER?"upper ignored":source==RGDS_TOUCH_SOURCE_LOWER?"lower":"unknown SDL fallback");
                if(source==RGDS_TOUCH_SOURCE_UPPER)continue;
            }
            int w,h;
            rgds_display_drawable(&display,&w,&h);
            struct RgdsUiTouchResult result=rgds_ui_finger(&ui,
                e.type==SDL_FINGERDOWN?RGDS_TOUCH_DOWN:e.type==SDL_FINGERUP?RGDS_TOUCH_UP:RGDS_TOUCH_MOVE,
                e.tfinger.fingerId,e.tfinger.x,e.tfinger.y,w,h,fallback_settings());
            if(result.opened)rgds_controller_clear_latch(&controller);
            if(result.swallowed)continue;
            if(probe_active&&e.type!=SDL_FINGERMOTION)
                fprintf(stderr,"[panel-probe] touch type=%u raw=%.5f,%.5f accepted=%d logical=%d,%d\n",(unsigned)e.type,e.tfinger.x,e.tfinger.y,result.accepted,ui.touch.x,ui.touch.y);
        }
    }
}
int rgds_platform_probe_frame(void){
    if(!rgds_display_is_open(&display)||quit)return 0;
    probe_active=1;poll_events();
    if(quit)return 0;
    rgds_ui_probe(&ui);
    if(!rgds_gles_probe_top()||!rgds_gles_bottom(ui.panel.rgba))return reject("panel probe rendering");
    rgds_display_present_lower(&display,1);
    if(!rgds_display_present_menu(&display,1))return reject("panel probe presentation");
    return 1;
}
void rgds_platform_logic_input(void){
    if(benchmark.stop_pending){
        buttons=0;sx=sy=gPortCamX=gPortCamY=0;
        quit=1;
        rgds_controller_clear_latch(&controller);
        rgds_ui_clear_game_requests();
        return;
    }
    poll_events();rgds_controller_scan(&controller,handheld_input,f2.down);rgds_f2_poll(&f2,&controller,handheld_input,input_suspended);trace_f2_state("logic-tick");rgds_lifecycle_poll(&lifecycle);rgds_lifecycle_check_resume(&lifecycle);buttons=0;sx=sy=gPortCamX=gPortCamY=0;
    if(rgds_ui_exit_confirmed(&ui)){quit=1;return;}
    if(ui.exit_restore_pending){
        rgds_controller_clear_latch(&controller);rgds_ui_clear_game_requests();return;
    }
    /* Logic entry can itself discover a new suspend/resume. In this
     * state the owner must restore the context before any HUD upload,
     * touch action, map setting write or game input commit. The native
     * loop calls pause_for_suspend immediately after this function. */
    if(quit||rgds_lifecycle_blocked(&lifecycle)){
        if(input_trace)fprintf(stderr,"[physical-block] reason=%s present=%d focus_suspended=%d\n",
            quit?"platform-quit":"lifecycle-blocked",rgds_controller_present(&controller),input_suspended);
        rgds_controller_clear_latch(&controller);
        rgds_ui_cancel_touch(&ui);ui.settings_contact=-1;
        rgds_ui_clear_game_requests();
        return;
    }
    struct RgdsPadState state=rgds_controller_sample(&controller,input_suspended,input_board,gPortMenuInput>0);
    if(input_trace){
        const char *reason=!rgds_controller_present(&controller)?"no-controller":
            input_suspended?"focus-suspended":
            rgds_controller_hotkey_held(&controller)?"hotkey-held":"none";
        static char old_reason[32];
        if(strcmp(old_reason,reason)){
            fprintf(stderr,"[physical-block] reason=%s present=%d focus_suspended=%d hotkey=%d\n",
                reason,rgds_controller_present(&controller),input_suspended,
                rgds_controller_hotkey_held(&controller));
            snprintf(old_reason,sizeof old_reason,"%s",reason);
        }
    }
    buttons=state.buttons;sx=state.x;sy=state.y;gPortCamX=state.camera_x;gPortCamY=state.camera_y;
    unsigned actions=rgds_controller_take_actions(&controller);
    if(input_trace&&actions)
        fprintf(stderr,"[physical-exit] origin=controller-hotkey actions=%u context=logic\n",actions);
    int hotkey_owned=rgds_controller_hotkey_held(&controller)||actions!=0;
    if(actions&RGDS_HOTKEY_QUIT){rgds_ui_request_exit(&ui);buttons=0;}
    if(ui.exit_confirm){
        unsigned edge=rgds_ui_menu_edges(&ui.menu_input,
            rgds_controller_menu_buttons(&controller,0),
            rgds_controller_menu_buttons(&controller,1),
            rgds_controller_hotkey_held(&controller),mono_ns());
        (void)rgds_ui_exit_button(&ui,edge);
        if(rgds_ui_exit_confirmed(&ui))quit=1;
        buttons=0;sx=sy=gPortCamX=gPortCamY=0;
        rgds_controller_clear_latch(&controller);
        if(quit)return;
        return;
    }
    if(actions&RGDS_HOTKEY_SETTINGS)open_settings();
    if(ui.menu_input.release_pending&&!rgds_ui_is_open(&ui)){
        hotkey_owned=1;rgds_controller_clear_latch(&controller);
        rgds_ui_release_gate(&ui.menu_input,rgds_controller_menu_buttons(&controller,1),rgds_controller_hotkey_held(&controller));
    }
    if(hotkey_owned){buttons=0;sx=sy=gPortCamX=gPortCamY=0;}
    if(input_trace&&!scripted){
        static uint16_t last_buttons;static signed char last_x,last_y,last_cx,last_cy;
        if(buttons!=last_buttons||sx!=last_x||sy!=last_y||gPortCamX!=last_cx||gPortCamY!=last_cy){
            fprintf(stderr,"[physical-input] mask=%04x stick=%d,%d camera=%d,%d menu=%d\n",
                (unsigned)buttons,sx,sy,gPortCamX,gPortCamY,gPortMenuInput>0);
            last_buttons=buttons;last_x=sx;last_y=sy;last_cx=gPortCamX;last_cy=gPortCamY;
        }
    }
    if(scripted){
        struct RgdsInputEvent e=rgds_input_next(&desktop_script);
        buttons=e.buttons;sx=(signed char)e.x;sy=(signed char)e.y;
        gPortCamX=gPortCamY=0;
        rgds_ui_script_tap(&ui,e.tap_x,e.tap_y);
        if(e.first&&e.first==desktop_script.tick)
            fprintf(stderr,"[desktop-input] tick=%u mask=%04x stick=%d,%d tap=%d,%d\n",
                desktop_script.tick,(unsigned)buttons,e.x,e.y,e.tap_x,e.tap_y);
    }
    if(gPortMenuInput>0)gPortMenuInput--;
    uint64_t start=mono_ns();
    unsigned redraws=ui.panel.hud_redraws;
    int owned=rgds_ui_owns_tick(&ui,hotkey_owned);
    if(owned)buttons=0,sx=sy=gPortCamX=gPortCamY=0;
    buttons=rgds_ui_poll_game(&ui,buttons,owned);
    trace_sample("logical-delivery",buttons,sx,sy,gPortCamX,gPortCamY);
    rgds_ui_persist_map_zoom(&ui);
    int changed=rgds_ui_draw(&ui,fallback_settings());
    uint64_t drawn=mono_ns();
    panel_stats.updates++;
    panel_stats.hud_redraws+=ui.panel.hud_redraws-redraws;
    if(start&&drawn>=start)panel_stats.cpu_ns+=drawn-start;
    if(changed){
        uint64_t uploads=rgds_gles_stats().bottom_uploads;
        if(!rgds_gles_bottom(rgds_ui_pixels(&ui)))reject("bottom upload failed");
        else{
            panel_stats.uploads+=rgds_gles_stats().bottom_uploads-uploads;
            rgds_display_present_lower(&display,1);
        }
        uint64_t end=mono_ns();
        if(drawn&&end>=drawn)panel_stats.upload_ns+=end-drawn;
    }else rgds_display_present_lower(&display,0);
}
/* Clear borrowed game pointers before the owning gamestate is destroyed. */
void PortRgds_ResetGameUI(void){
    if(rgds_ui_reset_scene(&ui,fallback_settings())){
        if(!rgds_gles_bottom(rgds_ui_pixels(&ui)))reject("bottom upload failed");
        else rgds_display_present_lower(&display,1);
    }
}
unsigned short PortInput_GetPad(signed char *x,signed char *y){if(x)*x=sx;if(y)*y=sy;return buttons;}
static void wm_init(void){if(!rgds_display_is_open(&display)&&!rgds_platform_open(0))quit=1;}
static void wm_loop(void(*run)(void)){while(!rgds_platform_should_quit())run();}
static void wm_size(uint32_t *w,uint32_t *h){*w=320;*h=240;}
static bool wm_start(void){return !rgds_platform_should_quit();}
static void wm_begin(void){
    if(!rgds_display_finish_compose(&display,0,0,0))reject("frame composition failed");
}
static int wm_last_presented;
static void wm_end(void){wm_last_presented=rgds_display_consume(&display,!rgds_platform_should_quit());}
/* The 20 Hz loop records once, then calls these at presentation deadlines. */
int rgds_platform_draw_pose(unsigned pose){
    if(quit)return 0;
    int result=rgds_display_draw_pose(&display,pose);
    if(result<0)return reject("frame composition failed");
    return result&&!quit;
}
int rgds_platform_draw_hidden_canonical(void){
    return !quit&&rgds_display_draw_hidden(&display)&&!quit;
}
int rgds_platform_present_pose(void){
    if(!rgds_display_pending(&display))return 0;
    /* Final defense: the native clock checks ownership immediately
     * before this call. No polling or GL work is nested in this test. */
    if(rgds_platform_presentation_blocked()){rgds_display_discard(&display);return 0;}
    wm_end();
    return wm_last_presented&&!rgds_platform_should_quit();
}
uint8_t *rgds_platform_debug_capture_stack(int *w,int *h){
    return quit?NULL:rgds_display_capture(&display,w,h);
}
static double wm_time(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (double)t.tv_sec+t.tv_nsec/1e9;}
struct GfxWindowManagerAPI gfx_rgds_window_api={wm_init,wm_loop,wm_size,poll_events,wm_start,wm_begin,wm_end,wm_time};
