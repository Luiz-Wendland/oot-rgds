#define _POSIX_C_SOURCE 200809L
#include "rgds_settings.h"
#include "rgds_settings_internal.h"
#include "rgds_menu_font.h"
#include "banana_input_remap.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const char *const sizes[]={"320x240","480x360","640x480","1024x768"};
static const char *const unavailable_sizes[]={
    "320x240 (N/A)","480x360 (N/A)","640x480 (N/A)","1024x768 (N/A)"
};
static const int widths[]={320,480,640,1024},heights[]={240,360,480,768};

#define DEFAULT_SETTINGS { .value={ \
    [RGDS_RESOLUTION]=1,[RGDS_DITHER]=1,[RGDS_TOP_HUD]=2,[RGDS_FPS]=2, \
    [RGDS_ENEMY_HP]=0,[RGDS_MAP_ZOOM]=0, \
    [RGDS_VOL_MASTER]=100,[RGDS_VOL_MUSIC]=100,[RGDS_VOL_SFX]=100, \
    [RGDS_DEADZONE]=0,[RGDS_SENSITIVITY]=100, \
    [RGDS_RIGHT_STICK_CAMERA]=1,[RGDS_CAMERA_SENS]=100, \
    [RGDS_LOW_HEALTH_ALARM]=1,[RGDS_CRIT_HEALTH_SHAKE]=1, \
    [RGDS_REMAP_A]=RGDS_ACT_A,[RGDS_REMAP_B]=RGDS_ACT_B, \
    [RGDS_REMAP_X]=RGDS_ACT_CRIGHT,[RGDS_REMAP_Y]=RGDS_ACT_CLEFT, \
    [RGDS_REMAP_L]=RGDS_ACT_Z,[RGDS_REMAP_R]=RGDS_ACT_R, \
    [RGDS_REMAP_BACK]=RGDS_ACT_L,[RGDS_REMAP_RT]=RGDS_ACT_CDOWN,[RGDS_REMAP_LT]=RGDS_ACT_NONE, \
    [RGDS_AUTOSAVE]=0,[RGDS_AUTOSAVE_INTERVAL]=120,[RGDS_AUTOSAVE_ON_EXIT]=0, \
    [RGDS_FILTER_MODE]=0,[RGDS_FILTER_INTENSITY]=2 \
}, .active_preset=RGDS_PRESET_RECOMMENDED, .custom_image={1,2,0,1} }

static struct RgdsSettings live=DEFAULT_SETTINGS;

static int sensitivity(int k){return k==RGDS_SENSITIVITY||k==RGDS_CAMERA_SENS;}
static int min_value(int k){return sensitivity(k)?50:k==RGDS_AUTOSAVE_INTERVAL?30:0;}
static int max_value(int k){
    if(k==RGDS_RESOLUTION)return 3;
    if(k==RGDS_FPS||k==RGDS_TOP_HUD||k==RGDS_TEXT_SPEED||k==RGDS_FILTER_MODE||k==RGDS_OVERLAY)return 2;
    if(k==RGDS_FILTER_INTENSITY)return 4;
    if(k==RGDS_AUTOSAVE_INTERVAL)return 3600;
    if(k==RGDS_VOL_MASTER||k==RGDS_VOL_MUSIC||k==RGDS_VOL_SFX)return 100;
    if(k==RGDS_DEADZONE)return 40;
    if(sensitivity(k))return 150;
    if(k>=RGDS_REMAP_A&&k<=RGDS_REMAP_LT)return RGDS_ACT_COUNT-1;
    return 1;
}
static int step_value(int k){
    if(k==RGDS_VOL_MASTER||k==RGDS_VOL_MUSIC||k==RGDS_VOL_SFX||sensitivity(k))return 10;
    if(k==RGDS_DEADZONE)return 4;
    if(k==RGDS_AUTOSAVE_INTERVAL)return 30;
    return 1;
}
static struct RgdsCapabilities available;
static uint32_t resolution_mask=UINT32_C(0x0f);
static RgdsSettingsValidateOption validators[RGDS_OPTION_COUNT];
static RgdsSettingsCommitOption consumers[RGDS_OPTION_COUNT];

int rgds_settings_value_valid(int k,int v){return k>=0&&k<RGDS_OPTION_COUNT&&v>=min_value(k)&&v<=max_value(k);}

/* Stable on-disk option IDs are retained. Only these four fields belong to
 * an image profile; all other preferences are independent. */
const int rgds_settings_image_keys[RGDS_IMAGE_FIELDS]={RGDS_RESOLUTION,RGDS_FPS,RGDS_FILTER_MODE,RGDS_DITHER};
static const int original_image[RGDS_IMAGE_FIELDS]={0,0,0,1};
static const int recommended_image[RGDS_IMAGE_FIELDS]={1,2,0,1};
static const int performance_image[RGDS_IMAGE_FIELDS]={0,2,0,1};
static const int quality_image[RGDS_IMAGE_FIELDS]={2,1,0,1};
static const char *const preset_names[RGDS_PRESET_COUNT]={"Original","Balanced","Custom","Performance","Quality"};
static int image_field(int k){
    for(int i=0;i<RGDS_IMAGE_FIELDS;i++)if(rgds_settings_image_keys[i]==k)return i;
    return -1;
}
static const int *preset_image(const struct RgdsSettings *s,int preset){
    return preset==RGDS_PRESET_ORIGINAL?original_image:
           preset==RGDS_PRESET_RECOMMENDED?recommended_image:
           preset==RGDS_PRESET_PERFORMANCE?performance_image:
           preset==RGDS_PRESET_QUALITY?quality_image:s->custom_image;
}
int rgds_settings_image_matches(const struct RgdsSettings *s,int preset){
    const int *image=preset_image(s,preset);
    for(int i=0;i<RGDS_IMAGE_FIELDS;i++)if(s->value[rgds_settings_image_keys[i]]!=image[i])return 0;
    return 1;
}
void rgds_settings_remember_image(struct RgdsSettings *s){
    for(int i=0;i<RGDS_IMAGE_FIELDS;i++)s->custom_image[i]=s->value[rgds_settings_image_keys[i]];
}
int rgds_settings_valid_image_state(const struct RgdsSettings *s){
    if(s->active_preset<0||s->active_preset>=RGDS_PRESET_COUNT)return 0;
    for(int i=0;i<RGDS_IMAGE_FIELDS;i++)if(!rgds_settings_value_valid(rgds_settings_image_keys[i],s->custom_image[i]))return 0;
    return rgds_settings_image_matches(s,s->active_preset);
}
static void select_image(struct RgdsSettings *s,int preset){
    const int *image=preset_image(s,preset);
    for(int i=0;i<RGDS_IMAGE_FIELDS;i++)s->value[rgds_settings_image_keys[i]]=image[i];
    s->active_preset=preset;
}
static void edit_value(struct RgdsSettings *s,int k,int v){
    if(s->value[k]==v)return;
    s->value[k]=v;
    if(image_field(k)>=0){
        if(rgds_settings_image_matches(s,RGDS_PRESET_ORIGINAL))s->active_preset=RGDS_PRESET_ORIGINAL;
        else if(rgds_settings_image_matches(s,RGDS_PRESET_RECOMMENDED))s->active_preset=RGDS_PRESET_RECOMMENDED;
        else{s->active_preset=RGDS_PRESET_CUSTOM;rgds_settings_remember_image(s);}
    }
}

int rgds_settings_register(enum RgdsOption k,RgdsSettingsValidateOption validate,RgdsSettingsCommitOption commit){
    if(k<0||k>=RGDS_OPTION_COUNT||!validate||!commit||!validate(live.value[k]))return 0;
    validators[k]=validate;consumers[k]=commit;available.enabled[k]=1;commit(live.value[k]);return 1;
}
int rgds_settings_validate_candidate(const struct RgdsSettings *s,void *ctx){
    (void)ctx;if(!s||!rgds_settings_valid_image_state(s))return 0;
    if(s->value[RGDS_RESOLUTION]!=live.value[RGDS_RESOLUTION]&&
       !rgds_settings_resolution_available(s->value[RGDS_RESOLUTION]))return 0;
    for(int k=0;k<RGDS_OPTION_COUNT;k++){
        if(!rgds_settings_value_valid(k,s->value[k]))return 0;
        if(s->value[k]!=live.value[k]&&(!rgds_settings_option_available(k)||
           (validators[k]&&!validators[k](s->value[k]))))return 0;
    }
    return 1;
}
int rgds_settings_native_default_active(void){
    const char *profile=getenv("RGDS_P3_PROFILE");
    if(profile&&*profile)return 1;
    const char *flag=getenv("RGDS_P3_NATIVE_DEFAULT");
    return flag&&!strcmp(flag,"1");
}
const char *rgds_settings_effective_profile_name(void){
    static const char *const known[]={"reference","optimized","experimental_gles","direct_kms","max_experimental","diagnostic"};
    const char *raw=getenv("RGDS_P3_PROFILE");
    if(!raw||!*raw)return rgds_settings_native_default_active()?"optimized":"legacy";
    for(unsigned i=0;i<sizeof known/sizeof known[0];i++)
        if(!strcmp(raw,known[i]))return known[i];
    return "optimized"; /* unknown requests fail closed to the recommended profile */
}
void rgds_settings_effective(struct RgdsSettingsEffective *out){
    if(!out)return;
    memset(out,0,sizeof *out);
    int preset=live.value[RGDS_RESOLUTION];
    int w=0,h=0;
    (void)rgds_settings_size(preset,&w,&h);
    out->resolution_preset=preset;
    out->resolution_width=w;out->resolution_height=h;
    out->target_hz=rgds_settings_fps(live.value[RGDS_FPS]);
    out->logic_hz=RGDS_P3_NATIVE_LOGIC_HZ;
    out->interpolation_poses=live.value[RGDS_FPS]==2?3:live.value[RGDS_FPS]==1?2:1;
    out->two_panels=RGDS_P3_NATIVE_TWO_PANELS;
    const char *audio=getenv("RGDS_P2R_AUDIO_FIRST");
    const char *budget=getenv("RGDS_P2R_BUDGET");
    const char *probe=getenv("RGDS_P2_GPU_PROBE");
    const char *shader=getenv("RGDS_P3_SHADER_EXACT");
    const char *texture=getenv("RGDS_P3_TEXTURE_CONST");
    out->audio_first=!audio||strcmp(audio,"0")!=0;
    out->budget_admission=budget&&!strcmp(budget,"1");
    out->effects_exact=(!probe||!strcmp(probe,"exact"))&&
        (!shader||!strcmp(shader,"1"))&&!(texture&&!strcmp(texture,"1"));
    /* This runtime has no automatic resolution, frame-skip or quality
     * reduction path; these fields make that policy explicit to callers. */
    out->dynamic_resolution=0;out->frameskip=0;out->auto_reduction=0;
    out->native_default=rgds_settings_native_default_active();
    const char *requested=getenv("RGDS_P3_PROFILE");
    out->profile_requested=(requested&&*requested)?requested:"unset";
    out->profile_effective=rgds_settings_effective_profile_name();
}
void rgds_settings_log_effective(void){
    if(!rgds_settings_native_default_active()&&
       (!getenv("RGDS_P3_PROFILE")||!*getenv("RGDS_P3_PROFILE")))return;
    struct RgdsSettingsEffective e;
    rgds_settings_effective(&e);
    fprintf(stderr,"[settings] effective profile=%s requested=%s resolution=%dx%d preset=%d target=%u logic_hz=%u interpolation_poses=%d two_panels=%d effects_exact=%d audio_first=%d budget_admission=%d dynamic_resolution=%d frameskip=%d auto_reduction=%d native_default=%d\n",
        e.profile_effective,e.profile_requested,e.resolution_width,e.resolution_height,
        e.resolution_preset,e.target_hz,e.logic_hz,e.interpolation_poses,e.two_panels,
        e.effects_exact,e.audio_first,e.budget_admission,e.dynamic_resolution,
        e.frameskip,e.auto_reduction,e.native_default);
}
void rgds_settings_defaults(struct RgdsSettings *s){
    *s=(struct RgdsSettings)DEFAULT_SETTINGS;
    if(rgds_settings_native_default_active()){
        /* NATIVE 1024 -- 60 FPS: recommended fresh-install image. It is
         * the remembered Custom image so existing preset labels and
         * Original/Balanced/Performance/Quality remain unchanged. */
        s->value[RGDS_RESOLUTION]=3;
        s->value[RGDS_FPS]=2;
        s->value[RGDS_FILTER_MODE]=0;
        s->value[RGDS_DITHER]=1;
        s->active_preset=RGDS_PRESET_CUSTOM;
        s->custom_image[0]=3;s->custom_image[1]=2;
        s->custom_image[2]=0;s->custom_image[3]=1;
    }
}
void rgds_settings_vanilla(struct RgdsSettings *s){
    rgds_settings_defaults(s);select_image(s,RGDS_PRESET_ORIGINAL);
}
int rgds_settings_size(int p,int *w,int *h){if(!rgds_settings_value_valid(RGDS_RESOLUTION,p)||!w||!h)return 0;*w=widths[p];*h=heights[p];return 1;}
void rgds_settings_set_resolution_mask(uint32_t mask){resolution_mask=mask&UINT32_C(0x0f);}
int rgds_settings_resolution_available(int preset){
    return rgds_settings_value_valid(RGDS_RESOLUTION,preset)&&
        !!(resolution_mask&(UINT32_C(1)<<(unsigned)preset));
}
unsigned rgds_settings_fps(int preset){
    static const unsigned rates[]={20,30,60};
    return rgds_settings_value_valid(RGDS_FPS,preset)?rates[preset]:60;
}
int rgds_settings_get(enum RgdsOption k){return (k>=0&&k<RGDS_OPTION_COUNT)?live.value[k]:0;}
int rgds_settings_set(enum RgdsOption k,int v){if(!rgds_settings_value_valid(k,v))return 0;edit_value(&live,k,v);return 1;}
void rgds_settings_set_capabilities(const struct RgdsCapabilities *caps){
    for(int k=0;k<RGDS_OPTION_COUNT;k++)available.enabled[k]=caps&&caps->enabled[k]?1:0;
}
struct RgdsCapabilities rgds_settings_get_capabilities(void){return available;}
int rgds_settings_option_available(enum RgdsOption k){
    return (unsigned)k<RGDS_OPTION_COUNT&&available.enabled[k];
}
void rgds_settings_capabilities(uint64_t caps){
    struct RgdsCapabilities next={0};
    for(int k=0;k<RGDS_OPTION_COUNT&&k<64;k++)next.enabled[k]=!!(caps&RGDS_CAP(k));
    rgds_settings_set_capabilities(&next);
}
uint64_t rgds_settings_available(void){
    uint64_t low=0;
    for(int k=0;k<RGDS_OPTION_COUNT&&k<64;k++)if(available.enabled[k])low|=RGDS_CAP(k);
    return low;
}
static int cap_on(enum RgdsOption k){return rgds_settings_option_available(k)&&live.value[k];}
int PortRgds_RightCameraEnabled(void){return cap_on(RGDS_RIGHT_STICK_CAMERA);}
int PortRgds_FastTextEnabled(void){return cap_on(RGDS_FAST_TEXT);}
int PortRgds_SkipCutsceneEnabled(void){return cap_on(RGDS_SKIP_CS);}
int PortRgds_InvertAimYEnabled(void){return cap_on(RGDS_INVERT_AIM_Y);}
int PortRgds_BowReticleEnabled(void){return cap_on(RGDS_BOW_RETICLE);}
int PortRgds_HookshotRangeEnabled(void){return cap_on(RGDS_HOOKSHOT_RANGE);}
int PortRgds_LowHealthAlarmEnabled(void){return !rgds_settings_option_available(RGDS_LOW_HEALTH_ALARM)||live.value[RGDS_LOW_HEALTH_ALARM];}
int PortRgds_CritHealthShakeEnabled(void){return !rgds_settings_option_available(RGDS_CRIT_HEALTH_SHAKE)||live.value[RGDS_CRIT_HEALTH_SHAKE];}
float PortRgds_AudioChannelGain(int is_sfx){
    int master=live.value[RGDS_VOL_MASTER];
    int chan=is_sfx?live.value[RGDS_VOL_SFX]:live.value[RGDS_VOL_MUSIC];
    if(master<0)master=0;
    if(master>100)master=100;
    if(chan<0)chan=0;
    if(chan>100)chan=100;
    return (float)(master*chan)/10000.0f;
}
int PortRgds_TextSpeed(void){return rgds_settings_option_available(RGDS_TEXT_SPEED)?live.value[RGDS_TEXT_SPEED]:0;}
int PortRgds_FastOcarinaEnabled(void){return cap_on(RGDS_FAST_OCARINA);}
int PortRgds_BetterOwlEnabled(void){return cap_on(RGDS_BETTER_OWL);}
int PortRgds_FastSaveEnabled(void){return cap_on(RGDS_FAST_SAVE);}
int PortRgds_FastChestsEnabled(void){return cap_on(RGDS_FAST_CHESTS);}
int PortRgds_FastPauseEnabled(void){return cap_on(RGDS_FAST_PAUSE);}
int PortRgds_FastRupeeEnabled(void){return cap_on(RGDS_FAST_RUPEE);}
int PortRgds_InstantPutawayEnabled(void){return cap_on(RGDS_INSTANT_PUTAWAY);}
int PortRgds_FastBottleEnabled(void){return cap_on(RGDS_FAST_BOTTLE);}
int PortRgds_FastClimbEnabled(void){return cap_on(RGDS_FAST_CLIMB);}
int PortRgds_FastBlockPushEnabled(void){return cap_on(RGDS_FAST_BLOCK_PUSH);}
int PortRgds_FastCrawlEnabled(void){return cap_on(RGDS_FAST_CRAWL);}
int PortRgds_FastKingZoraEnabled(void){return cap_on(RGDS_FAST_KING_ZORA);}
int PortRgds_InstantScarecrowEnabled(void){return cap_on(RGDS_INSTANT_SCARECROW);}
int PortRgds_FastFaroreEnabled(void){return cap_on(RGDS_FAST_FARORE);}
int PortRgds_FixZoraHintEnabled(void){return cap_on(RGDS_FIX_ZORA_HINT);}
int PortRgds_FixWaterSpawnsEnabled(void){return cap_on(RGDS_FIX_WATER_SPAWNS);}
int PortRgds_FixPauseLREnabled(void){return cap_on(RGDS_FIX_PAUSE_LR);}
int PortRgds_FixEntranceIconsEnabled(void){return cap_on(RGDS_FIX_ENTRANCE_ICONS);}
int PortRgds_FixGerudoClothesEnabled(void){return cap_on(RGDS_FIX_GERUDO_CLOTHES);}
int PortRgds_FixTwoHandedIdleEnabled(void){return cap_on(RGDS_FIX_TWO_HANDED_IDLE);}
int PortRgds_FixDekuNutUpgradeEnabled(void){return cap_on(RGDS_FIX_DEKU_NUT_UPGRADE);}
int PortRgds_FixFloorSwitchesEnabled(void){return cap_on(RGDS_FIX_FLOOR_SWITCHES);}
int PortRgds_FixDaruniaDanceEnabled(void){return cap_on(RGDS_FIX_DARUNIA_DANCE);}
int PortRgds_FixSleepingEyesEnabled(void){return cap_on(RGDS_FIX_SLEEPING_EYES);}
int PortRgds_FixCameraDriftEnabled(void){return cap_on(RGDS_FIX_CAMERA_DRIFT);}
int PortRgds_FixCameraSwingEnabled(void){return cap_on(RGDS_FIX_CAMERA_SWING);}
int PortRgds_FixLedgeSwingEnabled(void){return cap_on(RGDS_FIX_LEDGE_SWING);}
int PortRgds_FixVineFallEnabled(void){return cap_on(RGDS_FIX_VINE_FALL);}
int PortRgds_FixSurfaceHopEnabled(void){return cap_on(RGDS_FIX_SURFACE_HOP);}
int PortRgds_FixGravediggingTourEnabled(void){return cap_on(RGDS_FIX_GRAVEDIGGING_TOUR);}
int PortRgds_FixVanishingPathsEnabled(void){return cap_on(RGDS_FIX_VANISHING_PATHS);}
int rgds_settings_load(const char *path){
    int ok=rgds_settings_store_load(path,&live);
    if(ok)rgds_settings_log_effective();
    return ok;
}
int rgds_settings_save(const char *path){return rgds_settings_store_save(path,&live)!=RGDS_STORE_FAILED;}
static const char *const labels[RGDS_OPTION_COUNT]={
    "Resolution","RDP dithering","A reveals text","Skip cutscenes",
    "Performance overlay","Upper HUD","Frame rate target",
    "Enemy health","Map zoom",
    "Master volume","Music volume","Sound effects",
    "Stick deadzone","Analog sensitivity","Invert aim Y","Bow reticle","Hookshot range",
    "Low health alarm","Crit health shake",
    "Remap A","Remap B","Remap X","Remap Y","Remap L","Remap R","Remap Select","Remap R2","Remap L2",
    "Dialogue speed","Fast ocarina","Better owl","Fast save confirm",
    "Fast chests","Fast pause menu","Fast rupee counter","Instant putaway",
    "Fast bottle empty","Fast climbing","Fast block push","Fast crawl",
    "Fast king zora","Instant scarecrow","Fast farore wind",
    "Autosave (safe points)","Autosave interval","Autosave on exit",
    "Screen filter","Filter intensity",
    "Zora hint","Enemies near water","Pause L R colors","Dungeon entrance icons","Gerudo clothing","Two handed idle",
    "Deku nut upgrade","Raised floor switches","Darunia dance","Link sleeping eyes",
    "Camera drift","Camera swing","Ledge camera swing","Vine climb collision",
    "Water surface camera",
    "Dampe heart piece",
    "Vanishing paths",
    "Right stick camera","Invert camera X","Invert camera Y","Camera sensitivity"
};
static const char *const categories[RGDS_CAT_COUNT]={
    "Presets","Image","Controls","Audio","Game","Advanced",
    "Button mapping","Extra enhancements","Gameplay fixes","Visual fixes","Camera fixes"
};
/* Curated pages: no duplicated All list, empty Saves tab, or hidden engine
 * diagnostics. Old option IDs/keys remain readable and writable. */
static const int presets_page[]={RGDS_ROW_PERFORMANCE,RGDS_ROW_RECOMMENDED,RGDS_ROW_QUALITY,RGDS_ROW_ORIGINAL,RGDS_ROW_CUSTOM,-1};
static const int display_page[]={RGDS_RESOLUTION,RGDS_FPS,RGDS_FILTER_MODE,RGDS_FILTER_INTENSITY,RGDS_DITHER,-1};
static const int controls_page[]={RGDS_DEADZONE,RGDS_ROW_MAPPING,RGDS_SENSITIVITY,RGDS_INVERT_AIM_Y,
    RGDS_RIGHT_STICK_CAMERA,RGDS_CAMERA_INVERT_X,RGDS_CAMERA_INVERT_Y,RGDS_CAMERA_SENS,RGDS_ROW_RESTORE_CONTROLS,-1};
static const int audio_page[]={RGDS_VOL_MASTER,RGDS_VOL_MUSIC,RGDS_VOL_SFX,-1};
static const int game_page[]={RGDS_TOP_HUD,RGDS_ENEMY_HP,RGDS_TEXT_SPEED,RGDS_FAST_TEXT,RGDS_SKIP_CS,
    RGDS_BOW_RETICLE,RGDS_HOOKSHOT_RANGE,RGDS_LOW_HEALTH_ALARM,RGDS_CRIT_HEALTH_SHAKE,-1};
static const int advanced_page[]={RGDS_OVERLAY,RGDS_ROW_EXTRAS,RGDS_ROW_FIX_GAMEPLAY,RGDS_ROW_FIX_VISUAL,RGDS_ROW_FIX_CAMERA,-1};
static const int mapping_page[]={RGDS_REMAP_A,RGDS_REMAP_B,RGDS_REMAP_X,RGDS_REMAP_Y,RGDS_REMAP_L,RGDS_REMAP_R,
    RGDS_REMAP_BACK,RGDS_REMAP_RT,RGDS_REMAP_LT,-1};
static const int extra_page[]={RGDS_FAST_OCARINA,RGDS_BETTER_OWL,RGDS_FAST_SAVE,RGDS_FAST_CHESTS,RGDS_FAST_PAUSE,
    RGDS_FAST_RUPEE,RGDS_INSTANT_PUTAWAY,RGDS_FAST_BOTTLE,RGDS_FAST_CLIMB,RGDS_FAST_BLOCK_PUSH,
    RGDS_FAST_CRAWL,RGDS_FAST_KING_ZORA,RGDS_INSTANT_SCARECROW,RGDS_FAST_FARORE,-1};
static const int gameplay_fixes[]={RGDS_FIX_ZORA_HINT,RGDS_FIX_WATER_SPAWNS,RGDS_FIX_DEKU_NUT_UPGRADE,
    RGDS_FIX_FLOOR_SWITCHES,RGDS_FIX_VINE_FALL,RGDS_FIX_GRAVEDIGGING_TOUR,-1};
static const int visual_fixes[]={RGDS_FIX_PAUSE_LR,RGDS_FIX_ENTRANCE_ICONS,RGDS_FIX_GERUDO_CLOTHES,
    RGDS_FIX_TWO_HANDED_IDLE,RGDS_FIX_DARUNIA_DANCE,RGDS_FIX_SLEEPING_EYES,RGDS_FIX_VANISHING_PATHS,-1};
static const int camera_fixes[]={RGDS_FIX_CAMERA_DRIFT,RGDS_FIX_CAMERA_SWING,RGDS_FIX_LEDGE_SWING,RGDS_FIX_SURFACE_HOP,-1};
static const int *const pages[RGDS_CAT_COUNT]={
    presets_page,display_page,controls_page,audio_page,game_page,advanced_page,
    mapping_page,extra_page,gameplay_fixes,visual_fixes,camera_fixes
};
static const char *const fps_caps[]={"20 FPS","30 FPS","60 FPS"};
static const char *const overlay_modes[]={"Off","Simple","Detailed"};
static const char *const hud_modes[]={"Off","Reduced","Full"};
static const char *const filter_modes[]={"None","Scanlines","Light CRT"};
static const char *const filter_intensities[]={"0%","25%","50%","75%","100%"};
static const char *const help[RGDS_OPTION_COUNT]={
    "Choose a render size. Larger sizes can reduce performance.",
    "Enable RDP dithering for a more authentic image.",
    "Press A to reveal the current box. Press A again to advance.",
    "Press Start to skip supported scenes.",
    "Simple: host presentation and logic. Detailed: available metrics.",
    "Choose full, reduced, or bottom-only HUD.",
    "Target host presentation rate. Logic stays at 20 Hz.",
    "Show targeted enemy health on the bottom HUD.",
    "Default map view zoom on the bottom panel.",
    "Overall game audio volume.",
    "Background music and fanfare volume.",
    "Sound effects and ocarina volume.",
    "Analog stick center deadzone.",
    "Analog stick response sensitivity.",
    "Invert vertical first-person aiming.",
    "Show an aiming reticle for bow and slingshot.",
    "Show in-range and out-of-range hookshot reticle.",
    "Play the low-health warning beep.",
    "Allow camera shake at critical health.",
    "Remap physical a button. F1/F2 chords stay active.",
    "Remap physical b button. F1/F2 chords stay active.",
    "Remap physical x button. F1/F2 chords stay active.",
    "Remap physical y button. F1/F2 chords stay active.",
    "Remap physical l shoulder. F1/F2 chords stay active.",
    "Remap physical r shoulder. F1/F2 chords stay active.",
    "Remap physical select button. F1/F2 chords stay active.",
    "Remap physical r2 trigger. F1/F2 chords stay active.",
    "Remap physical l2 trigger. F1/F2 chords stay active.",
    "Adjust dialogue text speed.",
    "Shorten the wait after recognizing a learned song.",
    "Default owl choice to continue.",
    "Speed up save confirmation.",
    "Open chests faster.",
    "Open and close pause menu faster.",
    "Count rupees faster.",
    "Put away items instantly.",
    "Empty bottles faster.",
    "Climb ladders and vines faster.",
    "Push blocks faster.",
    "Crawl through tunnels faster.",
    "Speed up king zora moving aside.",
    "Use free-play ocarina near Pierre after learning his song.",
    "Shorten the arrival after using Farore wind.",
    "Experimental private-build feature; disabled by default.",
    "Minimum time between automatic save attempts.",
    "Save on normal exit only when the same safe-state gate passes.",
    "Lightweight top-screen presentation filter.",
    "Adjust scanline or light CRT filter strength.",
    "Update hint after finding the letter.",
    "Use correct water surface for spawn checks.",
    "Match unselected left and right button colors.",
    "Hide entrance icons with no map position.",
    "Use the later retail clothing color fix.",
    "Allow two handed fidgets and require a shield.",
    "Prevent saw flag overlap and recover missing nut upgrade.",
    "Lower only the two affected floor switch parameters.",
    "Match dance animation speed to the music.",
    "Close link's eyes only in the two sleeping cues.",
    "Smooth camera distance and use accurate camera trig.",
    "Use the collision swing helper in normal camera mode.",
    "Correct hanging ledge camera yaw step.",
    "Recheck climbable walls before starting to climb.",
    "Soften the camera transition when link surfaces.",
    "Mark the digging prize on collection not on spawn.",
    "Scale read only decal depth tolerance with resolution.",
    "Rotate the normal follow camera with the right stick.",
    "Reverse horizontal camera movement.",
    "Reverse vertical camera movement.",
    "Adjust right stick response independently of movement."
};
static char detail_bufs[RGDS_OPTION_COUNT][16];
static const char *format_detail(int k,int v,int slot){
    if(k==RGDS_RESOLUTION){
        return rgds_settings_resolution_available(v)?sizes[v]:unavailable_sizes[v];
    }
    if(k==RGDS_FPS)return fps_caps[v];
    if(k==RGDS_OVERLAY)return overlay_modes[v];
    if(k==RGDS_TOP_HUD)return hud_modes[v];
    if(k==RGDS_FILTER_MODE)return filter_modes[v];
    if(k==RGDS_FILTER_INTENSITY)return filter_intensities[v];
    if(k==RGDS_AUTOSAVE_INTERVAL){
        snprintf(detail_bufs[slot%RGDS_OPTION_COUNT],sizeof detail_bufs[0],"%ds",v);
        return detail_bufs[slot%RGDS_OPTION_COUNT];
    }
    if(k==RGDS_TEXT_SPEED)return (v==0?"Normal":v==1?"Fast":"Instant");
    if(k>=RGDS_REMAP_A&&k<=RGDS_REMAP_LT)return rgds_n64_action_name(v);
    if(k==RGDS_VOL_MASTER||k==RGDS_VOL_MUSIC||k==RGDS_VOL_SFX||k==RGDS_DEADZONE||sensitivity(k)){
        snprintf(detail_bufs[slot%RGDS_OPTION_COUNT],sizeof detail_bufs[0],"%d%%",v);
        return detail_bufs[slot%RGDS_OPTION_COUNT];
    }
    return (v?"On":"Off");
}
const char *rgds_settings_category_name(int cat){
    return cat>=0&&cat<RGDS_CAT_COUNT?categories[cat]:"Unknown";
}
static int parent_page(int cat){
    return cat==RGDS_CAT_MAPPING?RGDS_CAT_CONTROLS:
           cat>=RGDS_CAT_MENU_COUNT?RGDS_CAT_ADVANCED:cat;
}
static int action_page(int k){
    switch(k){
        case RGDS_ROW_MAPPING:return RGDS_CAT_MAPPING;
        case RGDS_ROW_EXTRAS:return RGDS_CAT_ENHANCEMENTS;
        case RGDS_ROW_FIX_GAMEPLAY:return RGDS_CAT_FIX_GAMEPLAY;
        case RGDS_ROW_FIX_VISUAL:return RGDS_CAT_FIX_VISUAL;
        case RGDS_ROW_FIX_CAMERA:return RGDS_CAT_FIX_CAMERA;
        default:return -1;
    }
}
static int preset_action(int k){return k>=RGDS_ROW_ORIGINAL&&k<=RGDS_ROW_CUSTOM;}
static int image_action(int k){return preset_action(k)||k==RGDS_ROW_PERFORMANCE||k==RGDS_ROW_QUALITY;}
static int action_preset(int k){
    if(k==RGDS_ROW_ORIGINAL)return RGDS_PRESET_ORIGINAL;
    if(k==RGDS_ROW_RECOMMENDED)return RGDS_PRESET_RECOMMENDED;
    if(k==RGDS_ROW_CUSTOM)return RGDS_PRESET_CUSTOM;
    if(k==RGDS_ROW_PERFORMANCE)return RGDS_PRESET_PERFORMANCE;
    if(k==RGDS_ROW_QUALITY)return RGDS_PRESET_QUALITY;
    return -1;
}
static int image_available(void){
    for(int i=0;i<RGDS_IMAGE_FIELDS;i++)if(!rgds_settings_option_available(rgds_settings_image_keys[i]))return 0;
    return 1;
}
static int remap_option(int k){return k>=RGDS_REMAP_A&&k<=RGDS_REMAP_LT;}
static int controls_available(void){
    if(rgds_settings_option_available(RGDS_RIGHT_STICK_CAMERA))return 1;
    if(rgds_settings_option_available(RGDS_DEADZONE)||rgds_settings_option_available(RGDS_SENSITIVITY)||
       rgds_settings_option_available(RGDS_INVERT_AIM_Y))return 1;
    for(int k=RGDS_REMAP_A;k<=RGDS_REMAP_LT;k++)if(rgds_settings_option_available(k))return 1;
    return 0;
}
static int page_available(int cat){
    for(const int *k=pages[cat];*k>=0;k++)if(*k<RGDS_OPTION_COUNT&&rgds_settings_option_available(*k))return 1;
    return 0;
}
static int row_available(const struct RgdsSettingsMenu *m,int k){
    if(k<RGDS_OPTION_COUNT)return rgds_settings_option_available(k)&&
        (k!=RGDS_FILTER_INTENSITY||m->draft.value[RGDS_FILTER_MODE]!=0);
    if(image_action(k)){
        int preset=k==RGDS_ROW_PERFORMANCE?RGDS_PRESET_PERFORMANCE:
            k==RGDS_ROW_QUALITY?RGDS_PRESET_QUALITY:
            k==RGDS_ROW_ORIGINAL?RGDS_PRESET_ORIGINAL:
            k==RGDS_ROW_RECOMMENDED?RGDS_PRESET_RECOMMENDED:RGDS_PRESET_CUSTOM;
        if(!image_available())return 0;
        /* Keep a remembered Custom profile visible when it came from a
         * larger board. It is still useful as a route to edit Image. */
        if(preset==RGDS_PRESET_CUSTOM)return 1;
        return rgds_settings_resolution_available(preset_image(&m->draft,preset)[0]);
    }
    if(k==RGDS_ROW_RESTORE_CONTROLS)return controls_available();
    int page=action_page(k);return page>=0&&page_available(page);
}
static int visible_preset_index(const struct RgdsSettingsMenu *m,int preset){
    int index=0;
    for(const int *k=presets_page;*k>=0;k++){
        if(!row_available(m,*k))continue;
        if(action_preset(*k)==preset)return index;
        index++;
    }
    return 0;
}
static const char *action_label(int k){
    if(k==RGDS_ROW_PERFORMANCE)return "Performance";
    if(k==RGDS_ROW_QUALITY)return "Quality";
    if(preset_action(k))return preset_names[k-RGDS_ROW_ORIGINAL];
    if(k==RGDS_ROW_RESTORE_CONTROLS)return "Restore controls";
    return rgds_settings_category_name(action_page(k));
}
static int has_custom(const struct RgdsSettings *s){
    return memcmp(s->custom_image,original_image,sizeof original_image)!=0&&
           memcmp(s->custom_image,recommended_image,sizeof recommended_image)!=0;
}
static const char *action_detail(const struct RgdsSettingsMenu *m,int k){
    (void)m;static char personal[24];
    if(k==RGDS_ROW_PERFORMANCE)return "320x240/60";
    if(k==RGDS_ROW_QUALITY)return "640x480/30";
    if(preset_action(k)){
        int profile=k-RGDS_ROW_ORIGINAL;
        if(profile==RGDS_PRESET_CUSTOM){
            if(!has_custom(&live))return "Not saved";
            const char *size=rgds_settings_resolution_available(live.custom_image[0])?
                sizes[live.custom_image[0]]:unavailable_sizes[live.custom_image[0]];
            snprintf(personal,sizeof personal,"%s/%u",size,rgds_settings_fps(live.custom_image[1]));
            return personal;
        }
        return profile==RGDS_PRESET_ORIGINAL?"320x240/20":"480x360/60";
    }
    return k==RGDS_ROW_RESTORE_CONTROLS?"Restore":k==RGDS_ROW_MAPPING?"Configure":">";
}
void rgds_settings_menu_open(struct RgdsSettingsMenu *m){
    *m=(struct RgdsSettingsMenu){.open=1,.category=RGDS_CAT_PRESETS,.draft=live};
    m->selected=visible_preset_index(m,live.active_preset);
}
int rgds_settings_menu_rows(const struct RgdsSettingsMenu *m,struct RgdsSettingsRow *rows,int capacity){
    if(!m||!m->open||!rows||capacity<=0||m->category<0||m->category>=RGDS_CAT_COUNT)return 0;
    int n=0;
    for(const int *item=pages[m->category];*item>=0&&n<capacity;item++){
        int k=*item;if(!row_available(m,k))continue;
        int v=k<RGDS_OPTION_COUNT?m->draft.value[k]:0;
        rows[n]=(struct RgdsSettingsRow){RGDS_MENU_LIST_X,RGDS_MENU_LIST_Y+n*RGDS_MENU_ROW_H,
            RGDS_MENU_LIST_W,RGDS_MENU_ROW_H,k,v,1,
            k<RGDS_OPTION_COUNT?labels[k]:action_label(k),
            k<RGDS_OPTION_COUNT?format_detail(k,v,n):action_detail(m,k)};
        n++;
    }
    return n;
}
static int count_rows(const struct RgdsSettingsMenu *m,int cat){
    int n=0;
    for(const int *k=pages[cat];*k>=0;k++)if(row_available(m,*k))n++;
    return n;
}
static int hit(int x,int y,int l,int t,int w,int h){return x>=l&&x<l+w&&y>=t&&y<t+h;}
static int clamp_int(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
static int max_scroll(int n){return n>RGDS_MENU_VISIBLE_ROWS?n-RGDS_MENU_VISIBLE_ROWS:0;}
static void normalize_menu(struct RgdsSettingsMenu *m,int n){
    if(n<=0){m->selected=m->scroll=0;return;}
    m->selected=clamp_int(m->selected,0,n-1);
    m->scroll=clamp_int(m->scroll,0,max_scroll(n));
    if(m->selected<m->scroll)m->scroll=m->selected;
    if(m->selected>=m->scroll+RGDS_MENU_VISIBLE_ROWS)m->scroll=m->selected-RGDS_MENU_VISIBLE_ROWS+1;
}
static void scroll_to(struct RgdsSettingsMenu *m,int n,int first){
    m->scroll=clamp_int(first,0,max_scroll(n));
    m->selected=clamp_int(m->selected,m->scroll,m->scroll+RGDS_MENU_VISIBLE_ROWS-1);
    normalize_menu(m,n);
}
static void select_category(struct RgdsSettingsMenu *m,int cat){
    if(cat<0||cat>=RGDS_CAT_COUNT||m->category==cat)return;
    m->tab_selected[m->category]=m->selected;m->tab_scroll[m->category]=m->scroll;
    m->category=cat;m->selected=m->tab_selected[cat];m->scroll=m->tab_scroll[cat];
    normalize_menu(m,count_rows(m,cat));
}
static int numeric_option(int k){
    return k==RGDS_VOL_MASTER||k==RGDS_VOL_MUSIC||k==RGDS_VOL_SFX||
        k==RGDS_DEADZONE||sensitivity(k);
}
void rgds_settings_menu_scroll_to(struct RgdsSettingsMenu *m,int first){
    if(m&&m->open&&!m->mapping_active&&!m->restore_pending)scroll_to(m,count_rows(m,m->category),first);
}
int rgds_settings_menu_slider_at(const struct RgdsSettingsMenu *m,int x,int y){
    if(!m||!m->open||m->mapping_active||m->restore_pending||x<168||x>=240||y<RGDS_MENU_LIST_Y||
       y>=RGDS_MENU_LIST_Y+RGDS_MENU_VISIBLE_ROWS*RGDS_MENU_ROW_H)return 0;
    struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];
    int index=m->scroll+(y-RGDS_MENU_LIST_Y)/RGDS_MENU_ROW_H;
    int n=rgds_settings_menu_rows(m,rows,RGDS_OPTION_COUNT);
    return index>=0&&index<n&&numeric_option(rows[index].option);
}
static int step_option(int k,int cur,int dir){
    if(k==RGDS_RESOLUTION){
        int next=cur;
        for(int tries=0;tries<4;tries++){
            next=(next+(dir>0?1:3))%4;
            if(rgds_settings_resolution_available(next))return next;
        }
        return cur;
    }
    int lo=min_value(k),hi=max_value(k),st=step_value(k);
    int span=(hi-lo)/st+1,idx=(cur-lo)/st;
    if(numeric_option(k))return clamp_int(lo+(idx+(dir>0?1:(cur-lo)%st?0:-1))*st,lo,hi);
    idx=(idx+(dir>0?1:span-1))%span;
    return lo+idx*st;
}
static void mark_dirty(struct RgdsSettingsMenu *m){
    m->dirty=memcmp(&live,&m->draft,sizeof live)!=0;m->error=0;
    normalize_menu(m,count_rows(m,m->category));
}
static void restore_controls(struct RgdsSettingsMenu *m){
    struct RgdsSettings defaults;rgds_settings_defaults(&defaults);
    for(int k=0;k<RGDS_OPTION_COUNT;k++)
        if((k==RGDS_DEADZONE||k==RGDS_SENSITIVITY||k==RGDS_INVERT_AIM_Y||remap_option(k)||
            (k>=RGDS_RIGHT_STICK_CAMERA&&k<=RGDS_CAMERA_SENS))&&rgds_settings_option_available(k))
            m->draft.value[k]=defaults.value[k];
    mark_dirty(m);
}
static void edit_menu_value(struct RgdsSettingsMenu *m,int k,int v){
    edit_value(&m->draft,k,v);
    /* Only an applied custom image is remembered across factory presets.
     * Returning to a built-in discards any uncommitted image experiment. */
    if(image_field(k)>=0&&m->draft.active_preset!=RGDS_PRESET_CUSTOM)
        memcpy(m->draft.custom_image,live.custom_image,sizeof live.custom_image);
}
static void activate_row(struct RgdsSettingsMenu *m,int k,int dir){
    if(k==RGDS_ROW_PERFORMANCE||k==RGDS_ROW_QUALITY){
        const int *image=k==RGDS_ROW_PERFORMANCE?performance_image:quality_image;
        memcpy(m->draft.custom_image,live.custom_image,sizeof live.custom_image);
        for(int i=0;i<RGDS_IMAGE_FIELDS;i++)m->draft.value[rgds_settings_image_keys[i]]=image[i];
        select_image(&m->draft,k==RGDS_ROW_PERFORMANCE?RGDS_PRESET_PERFORMANCE:RGDS_PRESET_QUALITY);
        mark_dirty(m);return;
    }
    if(preset_action(k)){
        int profile=k-RGDS_ROW_ORIGINAL;
        if(profile==RGDS_PRESET_CUSTOM&&
           (!has_custom(&live)||!rgds_settings_resolution_available(live.custom_image[0]))){
            select_category(m,RGDS_CAT_DISPLAY);return;
        }
        memcpy(m->draft.custom_image,live.custom_image,sizeof live.custom_image);
        select_image(&m->draft,profile);mark_dirty(m);return;
    }
    if(k==RGDS_ROW_RESTORE_CONTROLS){m->restore_pending=1;return;}
    int page=action_page(k);
    if(page>=0){select_category(m,page);return;}
    if(remap_option(k)){
        m->mapping_active=1;m->mapping_option=k;m->mapping_value=m->draft.value[k];
        if(dir)m->mapping_value=step_option(k,m->mapping_value,dir);
        return;
    }
    edit_menu_value(m,k,step_option(k,m->draft.value[k],dir?dir:1));mark_dirty(m);
}
/* NONE can be shared. A legacy profile with duplicate non-NONE bindings
 * remains untouched until the player explicitly edits it. Never silently
 * steal an action, nor resolve ambiguous multiple matches. */
static int mapping_conflict(const struct RgdsSettingsMenu *m){
    int result=-1;
    if(m->mapping_value==RGDS_ACT_NONE||m->mapping_value==m->draft.value[m->mapping_option])return result;
    for(int k=RGDS_REMAP_A;k<=RGDS_REMAP_LT;k++)if(k!=m->mapping_option&&
       rgds_settings_option_available(k)&&m->draft.value[k]==m->mapping_value){
        if(result>=0)return -2;
        result=k;
    }
    return result;
}
static void confirm_mapping(struct RgdsSettingsMenu *m){
    int k=m->mapping_option,other=mapping_conflict(m);
    if(other==-2)return;
    if(other>=0)m->draft.value[other]=m->draft.value[k];
    m->draft.value[k]=m->mapping_value;m->mapping_active=0;mark_dirty(m);
}
static int apply_menu(struct RgdsSettingsMenu *m,const char *path,RgdsSettingsApply apply,void *ctx){
    if(!m->dirty&&m->error==RGDS_SETTINGS_FEEDBACK_SYNC_PENDING){
        if(path&&*path&&rgds_settings_sync_parent(path))m->error=RGDS_SETTINGS_FEEDBACK_SAVED;
        return 1;
    }
    if(!m->dirty){m->open=0;m->error=0;return 1;}
    if(!apply||!apply(&m->draft,ctx)){m->error=RGDS_SETTINGS_FEEDBACK_REJECTED;return 1;}
    int result=rgds_settings_store_save(path,&m->draft);
    if(result==RGDS_STORE_FAILED){m->error=RGDS_SETTINGS_FEEDBACK_SAVE_FAILED;fprintf(stderr,"[settings-menu] save failed; live unchanged\n");return 1;}
    struct RgdsSettings previous=live;
    live=m->draft;m->dirty=0;
    for(int k=0;k<RGDS_OPTION_COUNT;k++)if(consumers[k]&&previous.value[k]!=live.value[k])consumers[k](live.value[k]);
    fprintf(stderr,"[settings-menu] applied preset=%s fast_text=%d skip_cutscenes=%d capabilities=%02llx\n",
        preset_names[live.active_preset],PortRgds_FastTextEnabled(),PortRgds_SkipCutsceneEnabled(),
        (unsigned long long)rgds_settings_available());
    rgds_settings_log_effective();
    /* Keep the panel open so the positive status is observable. */
    m->error=result==RGDS_STORE_SYNCED?RGDS_SETTINGS_FEEDBACK_SAVED:RGDS_SETTINGS_FEEDBACK_SYNC_PENDING;
    return 1;
}
static int back_menu(struct RgdsSettingsMenu *m){
    if(m->restore_pending)m->restore_pending=0;
    else if(m->mapping_active)m->mapping_active=0;
    else if(m->category>=RGDS_CAT_MENU_COUNT)select_category(m,parent_page(m->category));
    else{m->open=0;fprintf(stderr,"[settings-menu] cancelled\n");}
    return 1;
}
int rgds_settings_menu_tap(struct RgdsSettingsMenu *m,int x,int y,const char *path,RgdsSettingsApply apply,void *ctx){
    if(!m||!m->open||!hit(x,y,0,0,320,240))return 0;
    if(m->restore_pending){
        if(y>=RGDS_MENU_FOOTER_Y){if(x<160)m->restore_pending=0;else{m->restore_pending=0;restore_controls(m);}}
        return 1;
    }
    if(m->mapping_active){
        if(y>=RGDS_MENU_FOOTER_Y){if(x<160)back_menu(m);else confirm_mapping(m);}
        else if(y>=88&&y<134){
            int dir=x<100?-1:x>=220?1:0;
            if(dir)m->mapping_value=step_option(m->mapping_option,m->mapping_value,dir);
        }
        return 1;
    }
    if(m->category<RGDS_CAT_MENU_COUNT)
        for(int i=0;i<RGDS_CAT_MENU_COUNT;i++)
            if(hit(x,y,RGDS_MENU_TAB_X(i),RGDS_MENU_TAB_Y,RGDS_MENU_TAB_W,17)){select_category(m,i);return 1;}
    if(hit(x,y,4,RGDS_MENU_FOOTER_Y,102,23))return back_menu(m);
    if(hit(x,y,214,RGDS_MENU_FOOTER_Y,102,23))return apply_menu(m,path,apply,ctx);
    struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];int n=rgds_settings_menu_rows(m,rows,RGDS_OPTION_COUNT);
    normalize_menu(m,n);
    if(n>RGDS_MENU_VISIBLE_ROWS&&x>=286){
        if(y>=50&&y<78)scroll_to(m,n,m->scroll-RGDS_MENU_VISIBLE_ROWS);
        else if(y>=150&&y<178)scroll_to(m,n,m->scroll+RGDS_MENU_VISIBLE_ROWS);
        else if(y>=78&&y<150)scroll_to(m,n,((y-78)*max_scroll(n)+35)/71);
        return 1;
    }
    if(hit(x,y,RGDS_MENU_LIST_X,RGDS_MENU_LIST_Y,RGDS_MENU_LIST_W,RGDS_MENU_VISIBLE_ROWS*RGDS_MENU_ROW_H)){
        int index=m->scroll+(y-RGDS_MENU_LIST_Y)/RGDS_MENU_ROW_H;
        if(index>=n)return 1;
        m->selected=index;
        int k=rows[index].option,v=rows[index].value;
        if(k>=RGDS_OPTION_COUNT||remap_option(k)){
            activate_row(m,k,0);
            return 1;
        }
        if(max_value(k)==1){
            if(x<208)return 1;
            edit_menu_value(m,k,!v);
        }else if(numeric_option(k)){
            if(x<168||x>=240)return 1;
            int lo=min_value(k),hi=max_value(k),step=step_value(k);
            int pos=clamp_int(x-174,0,62),count=(hi-lo)/step;
            edit_menu_value(m,k,lo+((pos*count+31)/62)*step);
        }else if(x>=168&&x<187)edit_menu_value(m,k,step_option(k,v,-1));
        else if(x>=265)edit_menu_value(m,k,step_option(k,v,1));
        else return 1;
        mark_dirty(m);
    }
    return 1;
}
int rgds_settings_menu_nav(struct RgdsSettingsMenu *m,int cat_delta,int row_delta,int val_delta,int action,const char *path,RgdsSettingsApply apply,void *ctx){
    if(!m||!m->open)return 0;
    if(action==2)return back_menu(m);
    if(m->restore_pending){
        if(action==5){m->restore_pending=0;restore_controls(m);}
        return 1;
    }
    if(m->mapping_active){
        if(action==5)confirm_mapping(m);
        else if(val_delta||row_delta)m->mapping_value=step_option(m->mapping_option,m->mapping_value,val_delta?val_delta:row_delta);
        return 1;
    }
    if(action==1)return apply_menu(m,path,apply,ctx);
    if(cat_delta){
        if(m->category>=RGDS_CAT_MENU_COUNT)return 1;
        int next=parent_page(m->category);
        for(int i=0;i<RGDS_CAT_MENU_COUNT;i++){
            next=(next+(cat_delta>0?1:RGDS_CAT_MENU_COUNT-1))%RGDS_CAT_MENU_COUNT;
            if(count_rows(m,next)>0)break;
        }
        select_category(m,next);return 1;
    }
    struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];int n=rgds_settings_menu_rows(m,rows,RGDS_OPTION_COUNT);
    normalize_menu(m,n);
    if(n<=0)return 1;
    if(row_delta){
        m->selected=(m->selected+(row_delta>0?1:n-1))%n;
        normalize_menu(m,n);return 1;
    }
    if(val_delta||action==5)activate_row(m,rows[m->selected].option,val_delta);
    return 1;
}
/* Visual reference: cacuracaptors/oot-miyoomini menu_miyoo.c at 2a7f3799.
 * Dark Miyoo palette, pill tabs, list card, switches, choice pills, sliders.
 * This integer scanline implementation avoids a floating point pixel loop. */
enum { MENU_BG=0x06140c, MENU_CARD=0x10301c, MENU_TEXT=0xf2f0dc,
       MENU_DIM=0x9cb496, MENU_HELP=0x0a2214, MENU_HELP_TEXT=0xd6e4cc,
       MENU_ACCENT=0xe6c25a, MENU_SEL=0x2c6a36, MENU_TRACK=0x284a32,
       MENU_OFF=0x3a4a3e, MENU_WARN=0xffb060 };
static void rounded(const struct RgdsSettingsPainter *p,void *ctx,int x,int y,int w,int h,int r,unsigned color){
    if(r>h/2)r=h/2;
    if(r>w/2)r=w/2;
    for(int i=0;i<r;i++){
        int dx=0,dy=r-i-1;
        while(dx<r&&(r-dx)*(r-dx)+dy*dy>r*r)dx++;
        p->rect(ctx,x+dx,y+i,w-2*dx,1,color);
        p->rect(ctx,x+dx,y+h-i-1,w-2*dx,1,color);
    }
    if(h>2*r)p->rect(ctx,x,y+r,w,h-2*r,color);
}
static void centered(const struct RgdsSettingsPainter *p,void *ctx,int x,int y,int w,const char *text,unsigned rgb){
    int left=x+(w-rgds_menu_text_width(text))/2;
    p->text(ctx,left<x?x:left,y,text,rgb,1);
}
static void draw_help(const struct RgdsSettingsPainter *p,void *ctx,const char *text){
    for(int line=0;*text&&line<2;line++){
        char row[128];size_t len=0,last=0;int width=0;
        while(text[len]&&len<sizeof row-1){
            int advance=rgds_menu_width[rgds_menu_char((unsigned char)text[len])];
            if(width+advance>300)break;
            width+=advance;if(text[len]==' ')last=len;len++;
        }
        if(text[len]&&last)len=last;
        if(!len)return;
        memcpy(row,text,len);row[len]=0;
        p->text(ctx,10,179+line*12,row,MENU_HELP_TEXT,1);
        text+=len;while(*text==' ')text++;
    }
}
static void draw_footer(const struct RgdsSettingsPainter *p,void *ctx,const char *left,const char *right){
    rounded(p,ctx,4,RGDS_MENU_FOOTER_Y,154,23,11,MENU_TRACK);
    rounded(p,ctx,162,RGDS_MENU_FOOTER_Y,154,23,11,MENU_ACCENT);
    centered(p,ctx,4,221,154,left,MENU_TEXT);
    centered(p,ctx,162,221,154,right,0x10200f);
}
static void draw_mapping(const struct RgdsSettingsMenu *m,const struct RgdsSettingsPainter *p,void *ctx){
    int k=m->mapping_option,other=mapping_conflict(m);
    p->rect(ctx,0,0,320,240,MENU_BG);
    centered(p,ctx,4,12,312,"Button mapping",MENU_ACCENT);
    rounded(p,ctx,4,40,312,134,8,MENU_CARD);
    centered(p,ctx,4,48,312,labels[k],MENU_TEXT);
    char current[48];snprintf(current,sizeof current,"Current: %s",rgds_n64_action_name(m->draft.value[k]));
    centered(p,ctx,4,68,312,current,MENU_DIM);
    rounded(p,ctx,20,88,280,46,8,MENU_TRACK);
    centered(p,ctx,20,104,76,"<",MENU_ACCENT);
    centered(p,ctx,96,104,128,rgds_n64_action_name(m->mapping_value),MENU_TEXT);
    centered(p,ctx,224,104,76,">",MENU_ACCENT);
    centered(p,ctx,4,146,312,"D-pad: choose action",MENU_DIM);
    rounded(p,ctx,4,179,312,35,5,MENU_HELP);
    char msg[96];
    if(other>=0){
        snprintf(msg,sizeof msg,"%s is already assigned to %s. Confirm to swap.",rgds_n64_action_name(m->mapping_value),labels[other]+6);
        draw_help(p,ctx,msg);
    }else if(other==-2)draw_help(p,ctx,"Action is assigned to multiple buttons. Choose another or restore controls.");
    else draw_help(p,ctx,"Confirm to stage this binding. Start applies all settings.");
    draw_footer(p,ctx,"B Cancel",other>=0?"A Swap":"A Confirm");
}
void rgds_settings_menu_draw(const struct RgdsSettingsMenu *m,const struct RgdsSettingsPainter *p,void *ctx){
    if(!m||!m->open||!p||!p->rect||!p->text)return;
    if(m->mapping_active){draw_mapping(m,p,ctx);return;}
    if(m->restore_pending){
        p->rect(ctx,0,0,320,240,MENU_BG);
        centered(p,ctx,4,12,312,"Restore controls?",MENU_ACCENT);
        rounded(p,ctx,9,42,302,168,10,MENU_CARD);
        centered(p,ctx,12,72,296,"Restore mappings, deadzone and aim.",MENU_TEXT);
        centered(p,ctx,12,96,296,"Other preferences stay unchanged.",MENU_TEXT);
        centered(p,ctx,12,120,296,"Start applies after confirmation.",MENU_DIM);
        draw_footer(p,ctx,"B Cancel","A Restore");
        return;
    }
    struct RgdsSettingsMenu view=*m;
    struct RgdsSettingsRow rows[RGDS_OPTION_COUNT];int n=rgds_settings_menu_rows(&view,rows,RGDS_OPTION_COUNT);
    normalize_menu(&view,n);
    p->rect(ctx,0,0,320,240,MENU_BG);
    p->text(ctx,8,3,view.category<RGDS_CAT_MENU_COUNT?"Settings":categories[view.category],MENU_TEXT,1);
    char status[48];snprintf(status,sizeof status,"Preset: %s",preset_names[view.draft.active_preset]);
    p->text(ctx,312-rgds_menu_text_width(status),3,status,MENU_ACCENT,1);
    if(view.category<RGDS_CAT_MENU_COUNT){
        for(int i=0;i<RGDS_CAT_MENU_COUNT;i++){
            int x=RGDS_MENU_TAB_X(i),y=RGDS_MENU_TAB_Y,count=count_rows(&view,i);
            int selected=i==view.category;
            rounded(p,ctx,x,y,RGDS_MENU_TAB_W,17,8,selected?MENU_ACCENT:MENU_CARD);
            centered(p,ctx,x,y+2,RGDS_MENU_TAB_W,categories[i],selected?0x10200f:count?MENU_HELP_TEXT:0x77877a);
        }
    }else p->text(ctx,8,23,view.category==RGDS_CAT_MAPPING?"Choose a physical button":"Choose an option",MENU_DIM,1);
    char range[48];int last=clamp_int(view.scroll+RGDS_MENU_VISIBLE_ROWS,0,n);
    snprintf(range,sizeof range,"%d-%d/%d",n?view.scroll+1:0,last,n);
    p->text(ctx,8,38,range,MENU_DIM,1);
    p->text(ctx,250,38,view.category<RGDS_CAT_MENU_COUNT?"L/R tabs":"B Back",MENU_DIM,1);
    rounded(p,ctx,3,49,313,129,7,MENU_CARD);
    if(!n)p->text(ctx,10,62,"Not available in this build",MENU_DIM,1);
    for(int vis=0;vis<RGDS_MENU_VISIBLE_ROWS&&view.scroll+vis<n;vis++){
        const struct RgdsSettingsRow *r=&rows[view.scroll+vis];
        int k=r->option,y=RGDS_MENU_LIST_Y+vis*RGDS_MENU_ROW_H,selected=view.scroll+vis==view.selected;
        if(selected)rounded(p,ctx,5,y,279,15,5,MENU_SEL);
        p->text(ctx,10,y+1,r->label,selected?0xffffff:MENU_TEXT,1);
        if(k<RGDS_OPTION_COUNT&&r->value!=live.value[k])p->text(ctx,158,y+1,"*",MENU_ACCENT,1);
        if(image_action(k)){
            if(action_preset(k)==view.draft.active_preset)p->text(ctx,145,y+1,"*",MENU_ACCENT,1);
            p->text(ctx,282-rgds_menu_text_width(r->detail),y+1,r->detail,MENU_TEXT,1);
        }else if(k>=RGDS_OPTION_COUNT||remap_option(k)){
            rounded(p,ctx,168,y+1,116,14,7,MENU_TRACK);
            centered(p,ctx,168,y+1,116,r->detail,MENU_TEXT);
        }else if(max_value(k)==1){
            p->text(ctx,208,y+1,r->detail,r->value?MENU_ACCENT:MENU_DIM,1);
            rounded(p,ctx,245,y+1,37,13,6,r->value?MENU_ACCENT:MENU_OFF);
            rounded(p,ctx,r->value?270:247,y+3,10,9,4,0xffffff);
        }else if(numeric_option(k)){
            int lo=min_value(k),hi=max_value(k),f=(r->value-lo)*62/(hi-lo);
            rounded(p,ctx,174,y+6,62,4,2,MENU_TRACK);
            if(f>0)rounded(p,ctx,174,y+6,f,4,2,MENU_ACCENT);
            rounded(p,ctx,170+f,y+3,8,10,4,MENU_ACCENT);
            p->text(ctx,282-rgds_menu_text_width(r->detail),y+1,r->detail,MENU_TEXT,1);
        }else{
            rounded(p,ctx,168,y+1,116,14,7,MENU_TRACK);
            centered(p,ctx,168,y+1,19,"<",MENU_ACCENT);
            centered(p,ctx,187,y+1,78,r->detail,MENU_TEXT);
            centered(p,ctx,265,y+1,19,">",MENU_ACCENT);
        }
    }
    if(n>RGDS_MENU_VISIBLE_ROWS){
        rounded(p,ctx,286,50,30,28,7,view.scroll?MENU_SEL:MENU_HELP);
        rounded(p,ctx,286,150,30,28,7,view.scroll<max_scroll(n)?MENU_SEL:MENU_HELP);
        centered(p,ctx,286,57,30,"Up",MENU_ACCENT);
        centered(p,ctx,286,157,30,"Dn",MENU_ACCENT);
        rounded(p,ctx,298,78,6,72,3,MENU_TRACK);
        int thumb=72*RGDS_MENU_VISIBLE_ROWS/n;if(thumb<8)thumb=8;
        rounded(p,ctx,298,78+(72-thumb)*view.scroll/max_scroll(n),6,thumb,3,MENU_ACCENT);
    }
    rounded(p,ctx,4,179,312,35,5,MENU_HELP);
    if(n>0){
        int k=rows[view.selected].option;
        if(k<RGDS_OPTION_COUNT)draw_help(p,ctx,help[k]);
        else if(k==RGDS_ROW_ORIGINAL)draw_help(p,ctx,"Original: 320x240/20. Other preferences stay unchanged.");
        else if(k==RGDS_ROW_PERFORMANCE)draw_help(p,ctx,"Performance: 320x240/60. Other preferences stay unchanged.");
        else if(k==RGDS_ROW_RECOMMENDED)draw_help(p,ctx,"Balanced: 480x360/60 recommended. Other preferences stay unchanged.");
        else if(k==RGDS_ROW_QUALITY)draw_help(p,ctx,"Quality: 640x480/30. Other preferences stay unchanged.");
        else if(k==RGDS_ROW_CUSTOM){
            if(has_custom(&live)&&!rgds_settings_resolution_available(live.custom_image[0]))
                draw_help(p,ctx,"Saved Custom size is unavailable. Choose a supported size in Image before applying.");
            else draw_help(p,ctx,has_custom(&live)?"Recall your last applied custom image settings.":"Change Image and apply to remember your own setup.");
        }else if(k==RGDS_ROW_RESTORE_CONTROLS)draw_help(p,ctx,"Stage factory button mapping, deadzone, sensitivity and aim.");
        else draw_help(p,ctx,"Open submenu. B returns without discarding staged changes.");
    }
    if(view.error==RGDS_SETTINGS_FEEDBACK_REJECTED)p->text(ctx,10,202,"Apply rejected",MENU_WARN,1);
    else if(view.error==RGDS_SETTINGS_FEEDBACK_SAVE_FAILED)p->text(ctx,10,202,"Save failed - retry",MENU_WARN,1);
    else if(view.error==RGDS_SETTINGS_FEEDBACK_SYNC_PENDING)p->text(ctx,10,202,"Applied, sync failed - Start to retry",MENU_WARN,1);
    else if(view.error==RGDS_SETTINGS_FEEDBACK_SAVED)p->text(ctx,10,202,"Settings saved",MENU_ACCENT,1);
    else if(view.dirty)p->text(ctx,10,202,"* Unsaved changes - Start applies",MENU_ACCENT,1);
    else p->text(ctx,10,202,"D-pad: navigate   A: edit",MENU_DIM,1);
    rounded(p,ctx,4,RGDS_MENU_FOOTER_Y,102,23,11,MENU_TRACK);
    centered(p,ctx,4,221,102,view.category>=RGDS_CAT_MENU_COUNT?"B Back":"B Cancel",MENU_TEXT);
    centered(p,ctx,110,221,100,view.category>=RGDS_CAT_MENU_COUNT?"A Edit":"L/R Tabs",MENU_DIM);
    rounded(p,ctx,214,RGDS_MENU_FOOTER_Y,102,23,11,MENU_ACCENT);
    centered(p,ctx,214,221,102,"Start Apply",0x10200f);
}

/* Speed up only ordinary printable runs. Control bytes (including arguments)
 * are consumed by the original game at its original timing. end is inclusive. */
unsigned PortRgds_TextAdvance(const unsigned char *buf,unsigned end,unsigned next){
    int speed=PortRgds_TextSpeed();
    if(!speed||!buf||!next||end>=200||next>end)return next;
    unsigned i=0;int last_printable=0;
    while(i<next){
        unsigned op=buf[i++],args=0;
        if(op<0x20){
            switch(op){
                case 0x05:case 0x06:case 0x13:case 0x14:args=1;break;
                case 0x12:args=2;break;
                case 0x01:case 0x08:case 0x09:case 0x0d:case 0x1a:case 0x1b:case 0x1c:break;
                default:return next; /* page, wait, song or unknown control */
            }
            if(args>next-i)return next;
            i+=args;last_printable=0;
        }else last_printable=1;
    }
    if(!last_printable)return next;
    unsigned budget=speed==1?2:200;
    while(budget--&&next<end&&buf[next]>=0x20)next++;
    return next;
}

/* Decoded message opcodes, checked against pinned donor message_data_fmt.h. */
unsigned PortRgds_RevealText(const void *decoded,unsigned end,unsigned current,int wide){
    if(!decoded||end>=(wide?100u:200u)||current>end+1u)return 0;
    unsigned limit=0;
    for(unsigned i=0;i<=end;){
        unsigned op=wide?((const uint16_t*)decoded)[i]:((const uint8_t*)decoded)[i];
        unsigned args=0;
        if(wide){
            switch(op){
            case 0x81a3: case 0x819e: case 0x81f4: case 0x81f0: case 0x86b3: return 0;
            case 0x000b: case 0x86c7: case 0x81f3: case 0x819a: case 0x86c9: args=1;break;
            case 0x81cb: args=1; /* fall through */
            case 0x8170: case 0x81a5: case 0x819f: case 0x86c8:
                if(i+args>end)return 0;
                if(!limit)limit=i+1;
                return limit>current?limit:0;
            case 0x81a4: if(i+1>=current&&!limit)limit=i+1;break;
            case 0x8199: case 0x000a: case 0x8189: case 0x818a: case 0x81bc: case 0x81b8: break;
            default: if(op<0x20)return 0;break;
            }
        }else{
            switch(op){
            case 0x0c: case 0x0e: case 0x11: case 0x10: case 0x15: return 0;
            case 0x05: case 0x06: case 0x13: case 0x14: args=1;break;
            case 0x12: args=2;break;
            case 0x07: args=2; /* fall through */
            case 0x02: case 0x04: case 0x0b: case 0x0a:
                if(i+args>end)return 0;
                if(!limit)limit=i+1;
                return limit>current?limit:0;
            case 0x0d: if(i+1>=current&&!limit)limit=i+1;break;
            case 0x1a: case 0x01: case 0x08: case 0x09: case 0x1b: case 0x1c: break;
            default: if(op<0x20)return 0;break;
            }
        }
        if(i+args>end)return 0;
        i+=args+1;
    }
    return 0;
}

void PortRgds_SettingsTrace(const char *event,unsigned a,unsigned b,unsigned c,unsigned d){
    const char *trace=getenv("RGDS_SETTINGS_TRACE");
    if((trace&&strcmp(trace,"1")==0)||strcmp(event,"A revealed")==0||strcmp(event,"START accepted")==0)
        fprintf(stderr,"[settings-game] %s a=%u b=%u c=%u d=%u\n",event,a,b,c,d);
}

void PortRgds_InputTrace(const char *event,unsigned a,unsigned b){
    const char *trace=getenv("RGDS_INPUT_TRACE");
    if(!trace||strcmp(trace,"1")!=0)return;
    if(strcmp(event,"N64 pad")==0)
        fprintf(stderr,"[input-trace] n64-pad buttons=%04x start=%u\n",a,b);
    else if(strncmp(event,"START consumed ",15)==0)
        fprintf(stderr,"[input-trace] %s scene=%u\n",event,a);
}
