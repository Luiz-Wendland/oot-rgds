#ifndef RGDS_SETTINGS_H
#define RGDS_SETTINGS_H
#include <stdint.h>
/* Plain C ABI usable by the freestanding donor. All calls on game owner thread. */
enum RgdsOption {
    RGDS_RESOLUTION, RGDS_DITHER, RGDS_FAST_TEXT, RGDS_SKIP_CS, RGDS_OVERLAY, RGDS_TOP_HUD, RGDS_FPS,
    RGDS_ENEMY_HP, RGDS_MAP_ZOOM,
    RGDS_VOL_MASTER, RGDS_VOL_MUSIC, RGDS_VOL_SFX,
    RGDS_DEADZONE, RGDS_SENSITIVITY, RGDS_INVERT_AIM_Y, RGDS_BOW_RETICLE, RGDS_HOOKSHOT_RANGE,
    RGDS_LOW_HEALTH_ALARM, RGDS_CRIT_HEALTH_SHAKE,
    RGDS_REMAP_A, RGDS_REMAP_B, RGDS_REMAP_X, RGDS_REMAP_Y,
    RGDS_REMAP_L, RGDS_REMAP_R, RGDS_REMAP_BACK, RGDS_REMAP_RT, RGDS_REMAP_LT,
    RGDS_TEXT_SPEED, RGDS_FAST_OCARINA, RGDS_BETTER_OWL, RGDS_FAST_SAVE,
    RGDS_FAST_CHESTS, RGDS_FAST_PAUSE, RGDS_FAST_RUPEE, RGDS_INSTANT_PUTAWAY,
    RGDS_FAST_BOTTLE, RGDS_FAST_CLIMB, RGDS_FAST_BLOCK_PUSH, RGDS_FAST_CRAWL,
    RGDS_FAST_KING_ZORA, RGDS_INSTANT_SCARECROW, RGDS_FAST_FARORE,
    RGDS_AUTOSAVE, RGDS_AUTOSAVE_INTERVAL, RGDS_AUTOSAVE_ON_EXIT,
    RGDS_FILTER_MODE, RGDS_FILTER_INTENSITY,
    RGDS_FIX_ZORA_HINT,
    RGDS_FIX_WATER_SPAWNS,
    RGDS_FIX_PAUSE_LR,
    RGDS_FIX_ENTRANCE_ICONS,
    RGDS_FIX_GERUDO_CLOTHES,
    RGDS_FIX_TWO_HANDED_IDLE,
    RGDS_FIX_DEKU_NUT_UPGRADE,
    RGDS_FIX_FLOOR_SWITCHES,
    RGDS_FIX_DARUNIA_DANCE,
    RGDS_FIX_SLEEPING_EYES,
    RGDS_FIX_CAMERA_DRIFT,
    RGDS_FIX_CAMERA_SWING,
    RGDS_FIX_LEDGE_SWING,
    RGDS_FIX_VINE_FALL,
    RGDS_FIX_SURFACE_HOP,
    RGDS_FIX_GRAVEDIGGING_TOUR,
    RGDS_FIX_VANISHING_PATHS,
    RGDS_RIGHT_STICK_CAMERA, RGDS_CAMERA_INVERT_X, RGDS_CAMERA_INVERT_Y, RGDS_CAMERA_SENS,
    RGDS_OPTION_COUNT
};
/* Only the first six pages are tabs. Subpages belong to Controls/Advanced. */
enum RgdsCategory {
    RGDS_CAT_PRESETS, RGDS_CAT_DISPLAY, RGDS_CAT_CONTROLS,
    RGDS_CAT_AUDIO, RGDS_CAT_GAME, RGDS_CAT_ADVANCED,
    RGDS_CAT_MENU_COUNT,
    RGDS_CAT_MAPPING=RGDS_CAT_MENU_COUNT, RGDS_CAT_ENHANCEMENTS,
    RGDS_CAT_FIX_GAMEPLAY, RGDS_CAT_FIX_VISUAL, RGDS_CAT_FIX_CAMERA,
    RGDS_CAT_COUNT
};
enum RgdsPreset {
    RGDS_PRESET_ORIGINAL, RGDS_PRESET_RECOMMENDED, RGDS_PRESET_CUSTOM,
    RGDS_PRESET_PERFORMANCE, RGDS_PRESET_QUALITY, RGDS_PRESET_COUNT
};
enum { RGDS_IMAGE_FIELDS=4 };
/* UI actions are not persisted option IDs. */
enum RgdsMenuRowAction {
    RGDS_ROW_ORIGINAL=RGDS_OPTION_COUNT, RGDS_ROW_RECOMMENDED, RGDS_ROW_CUSTOM,
    RGDS_ROW_MAPPING, RGDS_ROW_RESTORE_CONTROLS, RGDS_ROW_EXTRAS,
    RGDS_ROW_FIX_GAMEPLAY, RGDS_ROW_FIX_VISUAL, RGDS_ROW_FIX_CAMERA,
    RGDS_ROW_PERFORMANCE, RGDS_ROW_QUALITY
};
enum RgdsSettingsFeedback {
    RGDS_SETTINGS_FEEDBACK_NONE, RGDS_SETTINGS_FEEDBACK_REJECTED,
    RGDS_SETTINGS_FEEDBACK_SAVE_FAILED, RGDS_SETTINGS_FEEDBACK_SAVED,
    RGDS_SETTINGS_FEEDBACK_SYNC_PENDING
};
/* Low-word compatibility for existing callers. Never shift by >=64.
 * The actual capability set is indexed independently of integer width. */
#define RGDS_CAP(option) ((unsigned)(option)<64u ? (UINT64_C(1)<<((unsigned)(option)&63u)) : UINT64_C(0))
struct RgdsCapabilities { uint8_t enabled[RGDS_OPTION_COUNT]; };
struct RgdsSettings {
    int value[RGDS_OPTION_COUNT];
    int active_preset,custom_image[RGDS_IMAGE_FIELDS]; /* resolution, fps, filter, dither */
};
void rgds_settings_defaults(struct RgdsSettings *s);
void rgds_settings_vanilla(struct RgdsSettings *s);
const char *rgds_settings_default_path(void);
int rgds_settings_load(const char *path);
/* 0 means not published. A successful rename is visible; a failed
 * parent directory fsync warns about durability but does not roll live
 * settings back to an older value than the visible file. */
int rgds_settings_save(const char *path);
#ifdef RGDS_SETTINGS_TESTING
enum RgdsSettingsTestFault {
    RGDS_SETTINGS_FAIL_NONE,RGDS_SETTINGS_FAIL_CREATE,RGDS_SETTINGS_FAIL_WRITE,
    RGDS_SETTINGS_FAIL_FILE_SYNC,RGDS_SETTINGS_FAIL_RENAME,RGDS_SETTINGS_FAIL_DIR_SYNC
};
void rgds_settings_test_fault(enum RgdsSettingsTestFault fault);
#endif
int rgds_settings_get(enum RgdsOption option);
int rgds_settings_set(enum RgdsOption option,int value);
int rgds_settings_size(int preset,int *w,int *h);
unsigned rgds_settings_fps(int preset);
/* Platform supplies its probed model-specific render-size mask (bit N =
 * size index N). Omit the call to retain the all-modes host/test default. */
void rgds_settings_set_resolution_mask(uint32_t mask);
int rgds_settings_resolution_available(int preset);
/* Legacy low-word replacement/query; upper entries are cleared on replacement.
 * New code uses the full set and per-option availability. */
void rgds_settings_capabilities(uint64_t caps);
uint64_t rgds_settings_available(void);
void rgds_settings_set_capabilities(const struct RgdsCapabilities *caps);
struct RgdsCapabilities rgds_settings_get_capabilities(void);
int rgds_settings_option_available(enum RgdsOption option);
const char *rgds_settings_category_name(int cat);
/* Menu presents only registered options; caller owns lower-screen composition.
 * Apply callback must atomically accept/reject candidate at a safe frame
 * boundary, before persistence. No renderer/pad calls in this module. */
typedef int (*RgdsSettingsApply)(const struct RgdsSettings *candidate,void *ctx);
/* Shared layout for painting, touch and controller navigation. */
#define RGDS_MENU_VISIBLE_ROWS 8
#define RGDS_MENU_LIST_Y 50
#define RGDS_MENU_ROW_H 16
#define RGDS_MENU_LIST_X 4
#define RGDS_MENU_LIST_W 280
#define RGDS_MENU_FOOTER_Y 216
#define RGDS_MENU_TAB_X(cat) (4+(cat)*52)
#define RGDS_MENU_TAB_Y 22
#define RGDS_MENU_TAB_W 50
struct RgdsSettingsMenu {
    int open,category,dirty,error,selected,scroll;
    int tab_selected[RGDS_CAT_COUNT],tab_scroll[RGDS_CAT_COUNT];
    int mapping_active,mapping_option,mapping_value,restore_pending;
    struct RgdsSettings draft;
};
struct RgdsSettingsRow { int x,y,w,h,option,value,enabled; const char *label; const char *detail; };
/* Optional renderer owners register only implemented controls; validation is
 * side-effect-free, commit cannot fail and runs after successful persistence.
 * Callbacks run on the game/render owner at the beginning of a logic tick. */
typedef int (*RgdsSettingsValidateOption)(int value);
typedef void (*RgdsSettingsCommitOption)(int value);
int rgds_settings_register(enum RgdsOption option,RgdsSettingsValidateOption validate,RgdsSettingsCommitOption commit);
int rgds_settings_validate_candidate(const struct RgdsSettings *candidate,void *ctx);
void PortRgds_SettingsTrace(const char *,unsigned,unsigned,unsigned,unsigned);
void PortRgds_InputTrace(const char *,unsigned,unsigned);
void rgds_settings_menu_open(struct RgdsSettingsMenu *m);
int rgds_settings_menu_rows(const struct RgdsSettingsMenu *m,struct RgdsSettingsRow *rows,int capacity);
/* Touch scroll and numeric slider gestures use the same geometry as taps. */
void rgds_settings_menu_scroll_to(struct RgdsSettingsMenu *m,int first);
int rgds_settings_menu_slider_at(const struct RgdsSettingsMenu *m,int x,int y);
int rgds_settings_menu_tap(struct RgdsSettingsMenu *m,int x,int y,const char *path,RgdsSettingsApply apply,void *ctx);
/* Button navigation: cat_delta (-1/+1), row_delta (-1/+1), val_delta (-1/+1),
 * action: 1=apply, 2=back/cancel, 5=A edit/confirm. */
int rgds_settings_menu_nav(struct RgdsSettingsMenu *m,int cat_delta,int row_delta,int val_delta,int action,const char *path,RgdsSettingsApply apply,void *ctx);
/* Draw using the owner's primitives. Fixed lower logical space 320x240. */
struct RgdsSettingsPainter {
    void (*rect)(void *,int,int,int,int,unsigned);
    void (*text)(void *,int,int,const char *,unsigned,int);
};
void rgds_settings_menu_draw(const struct RgdsSettingsMenu *m,const struct RgdsSettingsPainter *p,void *ctx);
/* End is inclusive, as in donor decodedTextLen. Return exclusive draw limit
 * or zero for an unsafe, malformed, timed, or already revealed segment. */
unsigned PortRgds_RevealText(const void *decoded,unsigned end,unsigned current,int wide);
int PortRgds_FastTextEnabled(void);
int PortRgds_SkipCutsceneEnabled(void);
int PortRgds_InvertAimYEnabled(void);
int PortRgds_BowReticleEnabled(void);
int PortRgds_HookshotRangeEnabled(void);
int PortRgds_LowHealthAlarmEnabled(void);
int PortRgds_CritHealthShakeEnabled(void);
float PortRgds_AudioChannelGain(int is_sfx);
int PortRgds_TextSpeed(void);
unsigned PortRgds_TextAdvance(const unsigned char *decoded,unsigned end,unsigned next);
int PortRgds_FastOcarinaEnabled(void);
int PortRgds_BetterOwlEnabled(void);
int PortRgds_FastSaveEnabled(void);
int PortRgds_FastChestsEnabled(void);
int PortRgds_FastPauseEnabled(void);
int PortRgds_FastRupeeEnabled(void);
int PortRgds_InstantPutawayEnabled(void);
int PortRgds_FastBottleEnabled(void);
int PortRgds_FastClimbEnabled(void);
int PortRgds_FastBlockPushEnabled(void);
int PortRgds_FastCrawlEnabled(void);
int PortRgds_FastKingZoraEnabled(void);
int PortRgds_InstantScarecrowEnabled(void);
int PortRgds_FastFaroreEnabled(void);
int PortRgds_FixZoraHintEnabled(void);
int PortRgds_FixWaterSpawnsEnabled(void);
int PortRgds_FixPauseLREnabled(void);
int PortRgds_FixEntranceIconsEnabled(void);
int PortRgds_FixGerudoClothesEnabled(void);
int PortRgds_FixTwoHandedIdleEnabled(void);
int PortRgds_FixDekuNutUpgradeEnabled(void);
int PortRgds_FixFloorSwitchesEnabled(void);
int PortRgds_FixDaruniaDanceEnabled(void);
int PortRgds_FixSleepingEyesEnabled(void);
int PortRgds_FixCameraDriftEnabled(void);
int PortRgds_FixCameraSwingEnabled(void);
int PortRgds_RightCameraEnabled(void);
int PortRgds_FixLedgeSwingEnabled(void);
int PortRgds_FixVineFallEnabled(void);
int PortRgds_FixSurfaceHopEnabled(void);
int PortRgds_FixGravediggingTourEnabled(void);
int PortRgds_FixVanishingPathsEnabled(void);
/* Phase 3 NATIVE 1024 -- 60 FPS fresh-install default and effective query.
 * A fresh options file selects 1024x768 at 60 Hz (three interpolated poses
 * per 20 Hz logic update) when a Phase 3 launcher exports RGDS_P3_PROFILE
 * (or RGDS_P3_NATIVE_DEFAULT=1). Existing options files still win. */
#define RGDS_P3_NATIVE_WIDTH 1024
#define RGDS_P3_NATIVE_HEIGHT 768
#define RGDS_P3_NATIVE_TARGET_HZ 60
#define RGDS_P3_NATIVE_LOGIC_HZ 20
#define RGDS_P3_NATIVE_INTERPOLATION_POSES 3
#define RGDS_P3_NATIVE_TWO_PANELS 1
struct RgdsSettingsEffective {
    int resolution_preset;
    int resolution_width, resolution_height;
    unsigned target_hz, logic_hz;
    int interpolation_poses, two_panels;
    int audio_first, budget_admission, effects_exact;
    int dynamic_resolution, frameskip, auto_reduction;
    int native_default;
    const char *profile_requested;
    const char *profile_effective;
};
void rgds_settings_effective(struct RgdsSettingsEffective *out);
void rgds_settings_log_effective(void);
int rgds_settings_native_default_active(void);
const char *rgds_settings_effective_profile_name(void);
#endif
