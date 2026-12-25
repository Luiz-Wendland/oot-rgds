#include "platform_settings.h"
#include "rgds_panel.h"
#include "rgds_settings.h"
#include "gfx_rgds_gles.h"
#include "perf_overlay.h"
#include "banana_input_remap.h"
#include <stdio.h>

/* Existing settings callback ABI is context-free. Bind the persistent
 * platform panel once per open, before registering its consumers. */
static struct RgdsPanel *bound_panel;
static int prepared_resolution_request=-1,prepared_resolution_effective=0;
static int effective_resolution=0;
#ifdef RGDS_PRIVATE_AUTOSAVE
static int validate_autosave_interval(int seconds){return seconds>=30&&seconds<=3600;}
#endif
static int validate_toggle(int enabled){return enabled==0||enabled==1;}
static int validate_top_hud(int mode){return mode>=0&&mode<=2;}
static int validate_fps(int preset){return preset>=0&&preset<=2;}
static int validate_pct100(int v){return v>=0&&v<=100;}
static int validate_deadzone(int v){return v>=0&&v<=40;}
static int validate_sens(int v){return v>=50&&v<=150;}
static int validate_remap(int v){return v>=0&&v<RGDS_ACT_COUNT;}
static int validate_speed(int preset){return preset>=0&&preset<=2;}
static void set_noop(int v){(void)v;}
static void set_fps(int preset){(void)preset;}
static void set_top_hud(int mode){gPortHudTop=mode;}
static void set_enemy_hp(int enabled){bound_panel->show_enemy_hp=enabled;}
static void set_map_zoom(int zoom){bound_panel->map_zoom=zoom;bound_panel->map_dirty=1;}
static int validate_resolution(int preset){
    int w,h,requested=preset,effective=preset;
    if(!rgds_settings_size(preset,&w,&h))return 0;
    /* Registration validates the loaded preference. If that mode is
     * unavailable or cannot be prepared, keep the preference but prepare
     * 320x240 as the effective session mode. Changed user choices do not
     * fall back silently: they must prepare the requested supported mode. */
    int initial=preset==rgds_settings_get(RGDS_RESOLUTION);
    int prepared=rgds_settings_resolution_available(preset)&&
        rgds_gles_prepare_resolution(preset,w,h);
    if(!prepared){
        if(!initial||preset==0||!rgds_settings_resolution_available(0)||
           !rgds_settings_size(0,&w,&h)||!rgds_gles_prepare_resolution(0,w,h)){
            return 0;
        }
        effective=0;
    }
    prepared_resolution_request=requested;prepared_resolution_effective=effective;
    return 1;
}
static void set_resolution(int preset){
    if(preset!=prepared_resolution_request){
        fprintf(stderr,"[settings] resolution commit has no prepared target: requested=%d prepared=%d\n",
            preset,prepared_resolution_request);return;
    }
    rgds_gles_select_resolution(prepared_resolution_effective);
    effective_resolution=prepared_resolution_effective;
}
int rgds_platform_effective_resolution(void){return effective_resolution;}
static void set_dither(int enabled){rgds_gles_set_dither_enabled(enabled);}
static int validate_filter_mode(int mode){return mode>=0&&mode<=2;}
static int validate_filter_intensity(int level){return level>=0&&level<=4;}
static void apply_filter(void){rgds_gles_set_presentation_filter(rgds_settings_get(RGDS_FILTER_MODE),rgds_settings_get(RGDS_FILTER_INTENSITY)*25);}
static void set_filter_mode(int mode){(void)mode;apply_filter();}
static void set_filter_intensity(int level){(void)level;apply_filter();}

int rgds_platform_register_settings(struct RgdsPanel *panel,int right_stick){
    if(!panel)return 0;
    bound_panel=panel;
    if(right_stick&&
       (!rgds_settings_register(RGDS_RIGHT_STICK_CAMERA,validate_toggle,set_noop)||
        !rgds_settings_register(RGDS_CAMERA_INVERT_X,validate_toggle,set_noop)||
        !rgds_settings_register(RGDS_CAMERA_INVERT_Y,validate_toggle,set_noop)||
        !rgds_settings_register(RGDS_CAMERA_SENS,validate_sens,set_noop)))return 0;
    if(!rgds_settings_register(RGDS_RESOLUTION,validate_resolution,set_resolution))return 0;
#ifdef RGDS_PRIVATE_AUTOSAVE
    if(!rgds_settings_register(RGDS_AUTOSAVE,validate_toggle,set_noop)||
       !rgds_settings_register(RGDS_AUTOSAVE_INTERVAL,validate_autosave_interval,set_noop)||
       !rgds_settings_register(RGDS_AUTOSAVE_ON_EXIT,validate_toggle,set_noop))return 0;
#endif
    return rgds_settings_register(RGDS_DITHER,validate_toggle,set_dither)&&
        rgds_settings_register(RGDS_OVERLAY,validate_speed,rgds_perf_overlay_set_mode)&&
        rgds_settings_register(RGDS_TOP_HUD,validate_top_hud,set_top_hud)&&
        rgds_settings_register(RGDS_FPS,validate_fps,set_fps)&&
        rgds_settings_register(RGDS_ENEMY_HP,validate_toggle,set_enemy_hp)&&
        rgds_settings_register(RGDS_MAP_ZOOM,validate_toggle,set_map_zoom)&&
        rgds_settings_register(RGDS_VOL_MASTER,validate_pct100,set_noop)&&
        rgds_settings_register(RGDS_VOL_MUSIC,validate_pct100,set_noop)&&
        rgds_settings_register(RGDS_VOL_SFX,validate_pct100,set_noop)&&
        rgds_settings_register(RGDS_DEADZONE,validate_deadzone,set_noop)&&
        rgds_settings_register(RGDS_SENSITIVITY,validate_sens,set_noop)&&
        rgds_settings_register(RGDS_INVERT_AIM_Y,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_BOW_RETICLE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_HOOKSHOT_RANGE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_LOW_HEALTH_ALARM,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_CRIT_HEALTH_SHAKE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_REMAP_A,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_REMAP_B,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_REMAP_X,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_REMAP_Y,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_REMAP_L,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_REMAP_R,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_REMAP_BACK,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_REMAP_RT,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_REMAP_LT,validate_remap,set_noop)&&
        rgds_settings_register(RGDS_TEXT_SPEED,validate_speed,set_noop)&&
        rgds_settings_register(RGDS_FAST_OCARINA,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_BETTER_OWL,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_SAVE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_CHESTS,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_PAUSE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_RUPEE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_INSTANT_PUTAWAY,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_BOTTLE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_CLIMB,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_BLOCK_PUSH,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_CRAWL,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_KING_ZORA,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_INSTANT_SCARECROW,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FAST_FARORE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FILTER_MODE,validate_filter_mode,set_filter_mode)&&
        rgds_settings_register(RGDS_FILTER_INTENSITY,validate_filter_intensity,set_filter_intensity)&&
        rgds_settings_register(RGDS_FIX_ZORA_HINT,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_WATER_SPAWNS,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_PAUSE_LR,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_ENTRANCE_ICONS,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_GERUDO_CLOTHES,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_TWO_HANDED_IDLE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_DEKU_NUT_UPGRADE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_FLOOR_SWITCHES,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_DARUNIA_DANCE,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_SLEEPING_EYES,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_CAMERA_DRIFT,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_CAMERA_SWING,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_LEDGE_SWING,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_VINE_FALL,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_SURFACE_HOP,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_GRAVEDIGGING_TOUR,validate_toggle,set_noop)&&
        rgds_settings_register(RGDS_FIX_VANISHING_PATHS,validate_toggle,rgds_gles_set_vanishing_paths);
}
