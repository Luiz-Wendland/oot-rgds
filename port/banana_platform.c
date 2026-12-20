#define _POSIX_C_SOURCE 200809L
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
#include "banana_hotkeys.h"
#include "banana_input_remap.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>
#include <errno.h>
#include <limits.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <linux/input.h>
static SDL_Window *window;
static SDL_GLContext ctx;
static SDL_GameController *pad;
static struct RgdsPhysicalLatch physical_latch;
static struct RgdsBananaHotkeys hotkeys;
static int handheld_input,pad_builtin,input_suspended,input_trace;
static int input_board;
static struct RgdsPanel panel;
static struct RgdsTouch touch;
static struct RgdsSettingsPanel settings_panel;
static uint16_t buttons;
static signed char sx,sy;
static int quit,swap_ready,platform_failed,probe_active;
static int f2_fd=-1,f2_available,f2_down;
static int f2_chord_seen;
static uint64_t f2_rescan_after;
static int lid_fd=-1,lid_closed,system_suspended,system_resumed,platform_desktop;
static volatile sig_atomic_t sigcont_seen;
static uint64_t boot_mono_delta_ns;
static int64_t settings_touch_contact=-1;
static int settings_button_drawn;
static int menu_needs_present;
static unsigned prev_menu_btns;
static int menu_input_armed,menu_release_pending;
static uint64_t menu_repeat_at;
static void open_settings(void){
    if(!settings_panel.menu.open){rgds_settings_menu_open(&settings_panel.menu);menu_input_armed=0;menu_release_pending=1;prev_menu_btns=0;menu_repeat_at=0;rgds_physical_latch_reset(&physical_latch);settings_panel.swallow_contact=touch.held;touch.queued=0;menu_needs_present=1;fprintf(stderr,"[settings-menu] opened\n");}
}
static void scan_f2(void){
    DIR *d=opendir("/dev/input");if(!d)return;struct dirent *de;
    while((de=readdir(d))){if(strncmp(de->d_name,"event",5))continue;
        char path[512],name[256]={0};snprintf(path,sizeof path,"/dev/input/%s",de->d_name);
        int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
        unsigned long keys[(KEY_MAX+sizeof(long)*8)/(sizeof(long)*8)];
        memset(keys,0,sizeof keys);
        if(ioctl(fd,EVIOCGNAME(sizeof name),name)<0||
           ioctl(fd,EVIOCGBIT(EV_KEY,sizeof keys),keys)<0||
           !rgds_physical_is_f2_device(name,!!((keys[BTN_Z/(sizeof(long)*8)]>>(BTN_Z%(sizeof(long)*8)))&1))){close(fd);continue;}
        f2_fd=fd;f2_available=1;
        fprintf(stderr,"[physical-input] F2/Home/Back device=%s path=%s\n",name,path);
        unsigned long state[(KEY_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
        if(ioctl(fd,EVIOCGKEY(sizeof state),state)>=0)
            f2_down=!!((state[BTN_Z/(sizeof(long)*8)]>>(BTN_Z%(sizeof(long)*8)))&1);
        break;
    }closedir(d);
}
static void poll_f2(void){
    if(!handheld_input)return;
    if(f2_fd<0){
        struct timespec now;if(!clock_gettime(CLOCK_MONOTONIC,&now)){
            uint64_t ns=(uint64_t)now.tv_sec*1000000000u+(uint64_t)now.tv_nsec;
            if(ns>=f2_rescan_after){
                f2_rescan_after=ns+1000000000u;scan_f2();
                if(f2_fd>=0){
                    rgds_hotkeys_f2_event(&hotkeys,f2_down,SDL_CONTROLLER_BUTTON_START,0);
                    f2_chord_seen=f2_down&&pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START);
                }
            }
        }
        if(f2_fd<0)return;
    }
    struct input_event e;ssize_t n;
    while((n=read(f2_fd,&e,sizeof e))==(ssize_t)sizeof e)
        if(e.type==EV_KEY&&e.code==BTN_Z&&e.value!=2){
            f2_down=e.value!=0;
            rgds_hotkeys_f2_event(&hotkeys,f2_down,SDL_CONTROLLER_BUTTON_START,
                !input_suspended&&pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START));
        }else if(e.type==EV_SYN&&e.code==SYN_DROPPED){
            unsigned long state[(KEY_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
            if(ioctl(f2_fd,EVIOCGKEY(sizeof state),state)>=0){
                f2_down=!!((state[BTN_Z/(sizeof(long)*8)]>>(BTN_Z%(sizeof(long)*8)))&1);
                rgds_hotkeys_f2_event(&hotkeys,f2_down,SDL_CONTROLLER_BUTTON_START,
                    !input_suspended&&pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START));
            }
        }
    if(n==0||(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK)){
        close(f2_fd);f2_fd=-1;f2_available=0;f2_down=0;f2_chord_seen=0;f2_rescan_after=0;
        rgds_hotkeys_f2_event(&hotkeys,0,SDL_CONTROLLER_BUTTON_START,0);
        fprintf(stderr,"[input] F2 evdev unavailable; touch SETTINGS enabled\n");
    }
    int chord=!input_suspended&&f2_down&&pad&&
        SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START);
    if(chord&&!f2_chord_seen){
        rgds_hotkeys_f2_event(&hotkeys,1,SDL_CONTROLLER_BUTTON_START,1);
        rgds_physical_latch_reset(&physical_latch);
    }
    f2_chord_seen=chord;
}
static uint64_t swaps;
static struct RgdsPanelStats panel_stats;
static struct RgdsPoseHostStats pose_host_stats;
static void poll_events(void);
static uint64_t mono_ns(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;}
static uint64_t boottime_ns(void){
#ifdef CLOCK_BOOTTIME
    struct timespec t;if(!clock_gettime(CLOCK_BOOTTIME,&t))return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;
#endif
    return mono_ns();
}
static void on_sigcont(int sig){(void)sig;sigcont_seen=1;}
static void scan_lid(void){
    if(!handheld_input||lid_fd>=0)return;
    DIR *d=opendir("/dev/input");if(!d)return;struct dirent *de;
    while((de=readdir(d))){if(strncmp(de->d_name,"event",5))continue;
        char path[512];snprintf(path,sizeof path,"/dev/input/%s",de->d_name);
        int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(fd<0)continue;
        unsigned long sws[(SW_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
        if(ioctl(fd,EVIOCGBIT(EV_SW,sizeof sws),sws)<0||
           !((sws[SW_LID/(sizeof(long)*8)]>>(SW_LID%(sizeof(long)*8)))&1)){close(fd);continue;}
        lid_fd=fd;
        unsigned long state[(SW_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
        if(ioctl(fd,EVIOCGSW(sizeof state),state)>=0)
            lid_closed=!!((state[SW_LID/(sizeof(long)*8)]>>(SW_LID%(sizeof(long)*8)))&1);
        system_suspended=lid_closed;
        fprintf(stderr,"[platform] lid switch detected on %s (closed=%d)\n",path,lid_closed);
        break;
    }closedir(d);
}
static void poll_lid(void){
    if(lid_fd<0)return;
    struct input_event e;ssize_t n;
    while((n=read(lid_fd,&e,sizeof e))==(ssize_t)sizeof e){
        if(e.type==EV_SW&&e.code==SW_LID){
            int closed=e.value!=0;
            if(closed!=lid_closed){
                lid_closed=closed;
                if(closed){system_suspended=1;fprintf(stderr,"[platform] lid closed; suspending\n");}
                else{system_suspended=0;system_resumed=1;fprintf(stderr,"[platform] lid opened; resuming\n");}
            }
        }else if(e.type==EV_SYN&&e.code==SYN_DROPPED){
            unsigned long state[(SW_MAX+sizeof(long)*8)/(sizeof(long)*8)]={0};
            if(ioctl(lid_fd,EVIOCGSW(sizeof state),state)>=0){
                int closed=!!((state[SW_LID/(sizeof(long)*8)]>>(SW_LID%(sizeof(long)*8)))&1);
                if(closed!=lid_closed){
                    lid_closed=closed;
                    if(closed)system_suspended=1;
                    else{system_suspended=0;system_resumed=1;}
                }
            }
        }
    }
    if(n==0||(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK)){close(lid_fd);lid_fd=-1;}
}
static void check_system_resume(void){
    uint64_t b=boottime_ns(),m=mono_ns();
    uint64_t delta=b>=m?b-m:0;
    int jumped=boot_mono_delta_ns&&delta>boot_mono_delta_ns+500000000ULL;
    if(sigcont_seen||jumped){
        sigcont_seen=0;
        boot_mono_delta_ns=delta;
        if(!lid_closed){
            system_suspended=0;
            system_resumed=1;
            fprintf(stderr,"[platform] system resume detected (jumped=%d)\n",jumped);
        }
    }
}
struct RgdsPanelStats rgds_platform_panel_stats(void){return panel_stats;}
struct RgdsPoseHostStats rgds_platform_pose_host_stats(void){return pose_host_stats;}
static struct RgdsInputScript desktop_script;
static int scripted;
/* These symbols used to live in 3ds_main.c. The donor game exports their
 * values directly. They do not replace game-side handling. */
int gPortInCutscene,gPortMenuInput;
unsigned gPortPlaySerial;
signed char gPortCamX,gPortCamY;
static int reject(const char *why){fprintf(stderr,"[platform] %s: %s\n",why,SDL_GetError());platform_failed=quit=1;return 0;}
static int read_identity(const char *path,char *v,size_t size){
    FILE *f=fopen(path,"rb");if(!f)return 0;
    size_t n=fread(v,1,size-1,f);
    int ok=!ferror(f);fclose(f);v[n]=0;v[strcspn(v,"\r\n")]=0;
    return ok&&n>0;
}
static int detect_input_board(void){
    char v[4096];int board;
    if(read_identity("/etc/banana/board",v,sizeof v)&&
       (board=rgds_board_from_token(v))!=RGDS_BOARD_UNKNOWN)return board;
    if(read_identity("/proc/device-tree/model",v,sizeof v)&&
       (board=rgds_board_from_model(v))!=RGDS_BOARD_UNKNOWN)return board;
    if(read_identity("/sys/firmware/devicetree/base/model",v,sizeof v)&&
       (board=rgds_board_from_model(v))!=RGDS_BOARD_UNKNOWN)return board;
    if(read_identity("/proc/cmdline",v,sizeof v))return rgds_board_from_cmdline(v);
    return RGDS_BOARD_UNKNOWN;
}
static int version_ok(void){
    char v[64];
    return read_identity("/etc/banana/version",v,sizeof v)&&
        (!strcmp(v,"0.6.0")||!strncmp(v,"0.6.0.",6))&&input_board!=RGDS_BOARD_UNKNOWN;
}
/* SDL2 loads SDL_GAMECONTROLLERCONFIG at USER priority, above AddMapping
 * at API priority. Append our built-in mappings before SDL_Init, so an
 * inherited 0.6.0.1 one-stick mapping cannot mask the original's stick
 * or Guide. Preserve external mappings; this is process-local. */
static void install_builtin_mappings(void){
    const char *old=getenv("SDL_GAMECONTROLLERCONFIG");
    const char *a=rgds_physical_mapping(input_board,0),*b=rgds_physical_mapping(input_board,1);
    size_t n=old?strlen(old):0,extra=strlen(a)+strlen(b)+3;
    if(n>SIZE_MAX-extra)return;
    char *config=malloc(n+extra);
    if(!config)return;
    snprintf(config,n+extra,"%s%s%s\n%s",old?old:"",n?"\n":"",a,b);
    if(SDL_setenv("SDL_GAMECONTROLLERCONFIG",config,1)<0)
        fprintf(stderr,"[physical-input] could not install user-priority built-in mapping\n");
    free(config);
}
/* BananaOS maps both evdev touches onto the lower stacked rectangle.
 * Reject only the proven upper I2C3 device; unknown/non-evdev IDs retain
 * the existing SDL behavior rather than disabling the lower panel. */
static int physical_touch_source(int64_t id){
    if(id<0||id>INT_MAX)return RGDS_TOUCH_SOURCE_UNKNOWN;
    char link[128],target[1024];
    snprintf(link,sizeof link,"/proc/self/fd/%d",(int)id);
    ssize_t n=readlink(link,target,sizeof target-1);
    if(n<=0||(size_t)n>=sizeof target-1)return RGDS_TOUCH_SOURCE_UNKNOWN;
    target[n]=0;
    const char *name=rgds_physical_event_name(target);
    if(!name)return RGDS_TOUCH_SOURCE_UNKNOWN;
    int len=snprintf(link,sizeof link,"/sys/class/input/%s",name);
    if(len<0||(size_t)len>=sizeof link)return RGDS_TOUCH_SOURCE_UNKNOWN;
    n=readlink(link,target,sizeof target-1);
    if(n<=0||(size_t)n>=sizeof target-1)return RGDS_TOUCH_SOURCE_UNKNOWN;
    target[n]=0;
    return rgds_physical_touch_source(target);
}
static int builtin_guid(SDL_JoystickGUID guid){
    char name[33];SDL_JoystickGetGUIDString(guid,name,sizeof name);
    return rgds_physical_is_builtin(name);
}
static void controller_close(void){
    rgds_hotkeys_reset(&hotkeys);
    if(f2_down)rgds_hotkeys_f2_event(&hotkeys,1,SDL_CONTROLLER_BUTTON_START,0);
    rgds_physical_latch_bind(&physical_latch,0,0);
    if(pad)SDL_GameControllerClose(pad);
    pad=NULL;pad_builtin=0;
}
static void controller_scan(void){
    if(pad&&!SDL_GameControllerGetAttached(pad))controller_close();
    if(pad&&(!handheld_input||pad_builtin))return;
    int count=SDL_NumJoysticks(),preferred=-1;
    if(handheld_input)for(int i=0;i<count;i++)
        if(builtin_guid(SDL_JoystickGetDeviceGUID(i))&&SDL_IsGameController(i)){preferred=i;break;}
    if(pad&&preferred<0)return;
    SDL_GameController *selected=NULL;
    if(preferred>=0)selected=SDL_GameControllerOpen(preferred);
    if(!selected&&!pad)for(int i=0;i<count;i++)
        if(i!=preferred&&SDL_IsGameController(i)&&(selected=SDL_GameControllerOpen(i)))break;
    if(!selected)return;
    controller_close();pad=selected;
    SDL_Joystick *joy=SDL_GameControllerGetJoystick(pad);
    SDL_JoystickGUID guid=SDL_JoystickGetGUID(joy);
    char guid_text[33];SDL_JoystickGetGUIDString(guid,guid_text,sizeof guid_text);
    pad_builtin=handheld_input&&rgds_physical_is_builtin(guid_text);
    SDL_JoystickID instance=SDL_JoystickInstanceID(joy);
    rgds_physical_latch_bind(&physical_latch,instance>=0,instance);
    char *mapping=SDL_GameControllerMapping(pad);
    const char *name=SDL_GameControllerName(pad);
    fprintf(stderr,"[physical-input] selected=%s guid=%s instance=%d builtin=%d mapping=%s\n",
        name?name:"unknown",guid_text,(int)instance,pad_builtin,mapping?mapping:"unavailable");
    SDL_free(mapping);
}
#ifdef RGDS_PRIVATE_AUTOSAVE
static int validate_autosave_interval(int seconds){return seconds>=30&&seconds<=3600;}
#endif
int PortRgds_AutosavePlatformBlocked(void){
    return !window||lid_closed||system_suspended||input_suspended||
        settings_panel.menu.open||platform_failed||probe_active;
}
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
static void set_enemy_hp(int enabled){panel.show_enemy_hp=enabled;}
static void set_map_zoom(int zoom){panel.map_zoom=zoom;panel.map_dirty=1;}
static int validate_resolution(int preset){
    int w,h;
    return rgds_settings_size(preset,&w,&h)&&rgds_gles_prepare_resolution(preset,w,h);
}
static void set_resolution(int preset){rgds_gles_select_resolution(preset);}
static void set_dither(int enabled){rgds_gles_set_dither_enabled(enabled);}
static int validate_filter_mode(int mode){return mode>=0&&mode<=2;}
static int validate_filter_intensity(int level){return level>=0&&level<=4;}
static void apply_filter(void){rgds_gles_set_presentation_filter(rgds_settings_get(RGDS_FILTER_MODE),rgds_settings_get(RGDS_FILTER_INTENSITY)*25);}
static void set_filter_mode(int mode){(void)mode;apply_filter();}
static void set_filter_intensity(int level){(void)level;apply_filter();}
static void settings_button_pixels(uint8_t *rgba){
    static const unsigned char font[6][7]={
        {14,17,16,14,1,17,14},{31,16,16,30,16,16,31},{31,4,4,4,4,4,4},
        {14,4,4,4,4,4,14},{17,25,21,19,17,17,17},{14,17,16,23,17,17,14}
    };
    for(int y=0;y<20;y++)for(int x=0;x<82;x++){
        uint8_t *p=rgba+((size_t)y*320+x)*4;p[0]=32;p[1]=50;p[2]=61;p[3]=255;
    }
    const char *label="SETTINGS";
    for(int c=0;label[c];c++){
        int glyph=label[c]=='S'?0:label[c]=='E'?1:label[c]=='T'?2:
            label[c]=='I'?3:label[c]=='N'?4:5;
        for(int y=0;y<7;y++)for(int x=0;x<5;x++)if(font[glyph][y]&(1u<<(4-x))){
            uint8_t *p=rgba+((size_t)(6+y)*320+7+c*8+x)*4;p[0]=242;p[1]=237;p[2]=216;p[3]=255;
        }
    }
}
static int settings_button_hit(int x,int y){return x>=0&&x<82&&y>=0&&y<20;}
static int settings_button_visible(void){return !settings_panel.menu.open&&(!f2_available||!handheld_input);}
static int register_settings(void){
    if(input_board==RGDS_BOARD_ORIGINAL&&
       (!rgds_settings_register(RGDS_RIGHT_STICK_CAMERA,validate_toggle,set_noop)||
        !rgds_settings_register(RGDS_CAMERA_INVERT_X,validate_toggle,set_noop)||
        !rgds_settings_register(RGDS_CAMERA_INVERT_Y,validate_toggle,set_noop)||
        !rgds_settings_register(RGDS_CAMERA_SENS,validate_sens,set_noop)))return 0;
    if(!rgds_settings_register(RGDS_RESOLUTION,validate_resolution,set_resolution)){
        fprintf(stderr,"[settings] selected render size unavailable; falling back to 320X240\n");
        rgds_settings_set(RGDS_RESOLUTION,0);
        if(!rgds_settings_save(rgds_settings_default_path()))
            fprintf(stderr,"[settings] could not persist 320X240 fallback\n");
        if(!rgds_settings_register(RGDS_RESOLUTION,validate_resolution,set_resolution))return 0;
    }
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
int rgds_platform_open(int desktop){
    if(window)return 0;
    platform_failed=quit=0;swaps=0;swap_ready=0;probe_active=0;scripted=0;
    f2_available=f2_down=f2_chord_seen=0;settings_button_drawn=0;
    lid_closed=system_suspended=system_resumed=0;sigcont_seen=0;platform_desktop=desktop;
    settings_touch_contact=-1;menu_needs_present=0;menu_input_armed=menu_release_pending=0;
    handheld_input=!desktop;input_suspended=0;input_trace=0;
    input_board=desktop?RGDS_BOARD_UNKNOWN:detect_input_board();
    rgds_hotkeys_reset(&hotkeys);
    rgds_physical_latch_bind(&physical_latch,0,0);
    {
        struct sigaction sa={0};
        sa.sa_handler=on_sigcont;
        sa.sa_flags=SA_RESTART;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGCONT,&sa,NULL);
    }
    {
        uint64_t b=boottime_ns(),m=mono_ns();
        boot_mono_delta_ns=b>=m?b-m:0;
    }
    const char *trace=getenv("RGDS_INPUT_TRACE");input_trace=trace&&!strcmp(trace,"1");
    memset(&panel_stats,0,sizeof panel_stats);
    memset(&pose_host_stats,0,sizeof pose_host_stats);
    const char *script=desktop?getenv("RGDS_DESKTOP_INPUT"):NULL;
    if(script){
        if(!rgds_input_load(&desktop_script,script))return reject("invalid private desktop input script");
        scripted=1;
        fprintf(stderr,"[desktop] loaded %u input intervals\n",desktop_script.count);
    }
    if(!desktop&&!version_ok())
        fprintf(stderr,"[platform] warning: unrecognized BananaOS version/board; continuing\n");
    if(!desktop){
        if(getenv("EGL_PLATFORM")){fprintf(stderr,"[platform] clearing inherited EGL_PLATFORM\n");unsetenv("EGL_PLATFORM");}
        SDL_setenv("SDL_VIDEODRIVER","offscreen",1);SDL_setenv("SDL_BANANA_PANELS","stack",1);
        SDL_setenv("SDL_BANANA_TRACE","1",0);
        fprintf(stderr,"[physical-input] board=%s right_axes=%s\n",rgds_board_name(input_board),
            input_board==RGDS_BOARD_PLUS?"masked":"enabled (original or unknown board)");
        install_builtin_mappings();
    }
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0");SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS,"0");
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER|SDL_INIT_EVENTS)<0)return reject("SDL_Init");
    if(handheld_input&&SDL_GameControllerAddMapping(rgds_physical_mapping(input_board,0))<0)
        fprintf(stderr,"[physical-input] built-in mapping registration failed: %s\n",SDL_GetError());
    if(handheld_input&&SDL_GameControllerAddMapping(rgds_physical_mapping(input_board,1))<0)
        fprintf(stderr,"[physical-input] built-in CRC mapping registration failed: %s\n",SDL_GetError());
    int w=640,h=960;SDL_DisplayMode mode;
    if(!desktop){if(SDL_GetCurrentDisplayMode(0,&mode)<0||!dobra_stacked_4_3(mode.w,mode.h)){reject("expected two vertically stacked 4:3 panels");goto error;}w=mode.w;h=mode.h;}
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);SDL_GL_SetAttribute(SDL_GL_RED_SIZE,8);SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE,8);SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,8);SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE,8);SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,0);SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
    window=SDL_CreateWindow("OoT RGDS native (development)",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,w,h,SDL_WINDOW_OPENGL|SDL_WINDOW_SHOWN|(desktop?0:SDL_WINDOW_FULLSCREEN));
    if(!window){reject("SDL_CreateWindow");goto error;}
    ctx=SDL_GL_CreateContext(window);if(!ctx){reject("SDL_GL_CreateContext");goto error;}
    int dw,dh;SDL_GL_GetDrawableSize(window,&dw,&dh);if(!desktop&&(dw!=w||dh!=h)){reject("unexpected drawable geometry");goto error;}
    if(!rgds_gles_open(SDL_GL_GetProcAddress)){reject(rgds_gles_error());goto error;}
    if(!register_settings()){reject("graphics settings registration");goto error;}
    if(!desktop&&!rgds_banana_enable_panels("/run/banana/panel-off","/sys/class/backlight")){platform_failed=quit=1;goto error;}
    if(!desktop&&SDL_GL_SetSwapInterval(1)<0)fprintf(stderr,"[platform] swap interval unavailable; native pacing must be measured\n");
    rgds_panel_init(&panel);rgds_touch_reset(&touch);rgds_settings_panel_reset(&settings_panel);
    panel.show_enemy_hp=rgds_settings_get(RGDS_ENEMY_HP);
    panel.map_zoom=rgds_settings_get(RGDS_MAP_ZOOM);
    controller_scan();if(handheld_input){scan_f2();scan_lid();}
    fprintf(stderr,"[platform] stacked drawable %dx%d renderer=%s\n",dw,dh,rgds_gles_renderer());return 1;
error:rgds_platform_close();return 0;
}
void rgds_platform_close(void){swap_ready=0;rgds_audio_close();rgds_gles_set_menu_visible(0);if(f2_fd>=0)close(f2_fd);f2_fd=-1;f2_available=f2_down=0;if(lid_fd>=0)close(lid_fd);lid_fd=-1;lid_closed=system_suspended=system_resumed=0;if(ctx){if(window)rgds_gles_close();SDL_GL_DeleteContext(ctx);ctx=NULL;}controller_close();if(window){SDL_DestroyWindow(window);window=NULL;}SDL_Quit();}
int rgds_platform_should_quit(void){return quit;}
int rgds_platform_failed(void){return platform_failed;}
int rgds_platform_is_suspended(void){return window&&!quit&&(lid_closed||system_suspended);}
int rgds_platform_take_resumed(void){int r=system_resumed;system_resumed=0;return r;}
void rgds_platform_poll_presentation_state(void){
    if(!window||quit)return;
    poll_lid();check_system_resume();
    if(lid_closed||system_suspended||system_resumed||input_suspended||scripted||probe_active)return;
    /* F2 lives on a separate nonblocking evdev descriptor. SDL
     * events alone cannot discover this chord during a pose wait.
     * Only open the menu owner here; no N64 input commit, settings
     * application, GL work or direct swap. The sealed record still
     * finishes its mandatory canonical in the clock. */
    poll_f2();
    if(rgds_hotkeys_take_settings(&hotkeys))open_settings();
}
#ifdef RGDS_PLATFORM_TESTING
void rgds_platform_test_pending_resume(void){system_resumed=1;}
void rgds_platform_test_f2_chord(void){
    /* Inject the existing detector's output, not a different menu
     * path. Real evdev/SDL chord recognition still needs a device. */
    rgds_hotkeys_f2_event(&hotkeys,1,SDL_CONTROLLER_BUTTON_START,1);
    rgds_hotkeys_f2_event(&hotkeys,0,SDL_CONTROLLER_BUTTON_START,0);
}
#endif
int rgds_platform_presentation_blocked(void){
    return !window||quit||lid_closed||system_suspended||system_resumed||settings_panel.menu.open;
}
void rgds_platform_on_suspend(void){
    swap_ready=0; /* a pre-suspend backbuffer must never be presented later */
    buttons=0;sx=sy=gPortCamX=gPortCamY=0;
    rgds_touch_reset(&touch);rgds_settings_panel_cancel_touch(&settings_panel);settings_touch_contact=-1;
    menu_input_armed=0;prev_menu_btns=0;menu_repeat_at=0;
    rgds_physical_latch_reset(&physical_latch);
    rgds_hotkeys_reset(&hotkeys);
    rgds_audio_set_paused(1);
    fflush(NULL);
    fprintf(stderr,"[platform] suspended: input neutralized, audio paused, buffers flushed\n");
}
int rgds_platform_suspend_tick(void){
    if(!window||quit)return 0;
    poll_events();poll_f2();poll_lid();check_system_resume();
    return !quit;
}
int rgds_platform_restore_after_resume(int present_now){
    if(!window||quit)return 0;
    swap_ready=0; /* resume owns a fresh complete composition */
    system_resumed=0;
    buttons=0;sx=sy=gPortCamX=gPortCamY=0;
    rgds_touch_reset(&touch);rgds_settings_panel_cancel_touch(&settings_panel);settings_touch_contact=-1;
    menu_input_armed=0;prev_menu_btns=0;menu_repeat_at=0;
    rgds_physical_latch_reset(&physical_latch);
    rgds_hotkeys_reset(&hotkeys);
    if(f2_down)rgds_hotkeys_f2_event(&hotkeys,1,SDL_CONTROLLER_BUTTON_START,0);
    f2_chord_seen=f2_down&&pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START);
    rgds_audio_resync();
    rgds_audio_set_paused(settings_panel.menu.open);
    if(SDL_GL_MakeCurrent(window,ctx)!=0||!rgds_gles_verify_state())
        return reject("GLES state invalid after resume");
    if(!platform_desktop&&!rgds_banana_enable_panels("/run/banana/panel-off","/sys/class/backlight"))
        return reject("panel restore failed after resume");
    int w,h;SDL_GL_GetDrawableSize(window,&w,&h);
    (void)rgds_panel_draw(&panel);
    (void)rgds_settings_panel_draw(&settings_panel,panel.rgba,1);
    settings_button_drawn=settings_button_visible();
    if(settings_button_drawn)settings_button_pixels(settings_panel.rgba);
    if(!rgds_gles_bottom(settings_panel.rgba))return reject("bottom restore failed after resume");
    if(present_now){
        if(rgds_gles_compose(w,h)){SDL_GL_SwapWindow(window);swaps++;}
        else return reject("compose failed after resume");
    }else if(settings_panel.menu.open)menu_needs_present=1;
    uint64_t b=boottime_ns(),m=mono_ns();
    boot_mono_delta_ns=b>=m?b-m:0;
    fprintf(stderr,"[platform] resumed: audio resynced, GLES verified, dual-screen restored; direct_swap=%d\n",!!present_now);
    return 1;
}
int rgds_platform_on_resume(void){return rgds_platform_restore_after_resume(1);}
int rgds_platform_menu_open(void){
    return window&&!quit&&settings_panel.menu.open;
}
static int pressed(int id);
static unsigned menu_buttons(int raw){
    static const int ids[]={SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
        SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
        SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_START,
        SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_Y};
    unsigned out=0;
    if(pad)for(unsigned i=0;i<sizeof ids/sizeof ids[0];i++)
        if(raw?SDL_GameControllerGetButton(pad,ids[i]):pressed(ids[i]))out|=1u<<i;
    return out;
}
void rgds_platform_menu_tick(void){
    if(!window||quit)return;
    poll_events();poll_f2();controller_scan();poll_lid();check_system_resume();
    if(quit){rgds_gles_set_menu_visible(0);return;}
    /* The owner loop handles resume before any more menu input or swaps. */
    if(lid_closed||system_suspended||system_resumed)return;
    unsigned actions=rgds_hotkeys_take(&hotkeys);
    if(actions&RGDS_HOTKEY_QUIT){rgds_gles_set_menu_visible(0);quit=1;return;}
    if(actions&RGDS_HOTKEY_SETTINGS)open_settings();
    if(settings_panel.menu.open&&pad&&!input_suspended){
        unsigned now_btns=menu_buttons(0);
        uint64_t now=mono_ns();
        unsigned edge=0;
        /* Opening chord includes START: require neutral before accepting actions. */
        if(!menu_input_armed){
            if(!menu_buttons(1)&&!hotkeys.f1&&!hotkeys.f2){menu_input_armed=1;prev_menu_btns=0;}
        }else{
            edge=now_btns&~prev_menu_btns;
            unsigned repeat=now_btns&63u;
            if(edge&63u)menu_repeat_at=now+UINT64_C(350000000);
            else if(repeat&&menu_repeat_at&&now>=menu_repeat_at){
                edge|=repeat;menu_repeat_at=now+UINT64_C(90000000);
            }
            if(!repeat)menu_repeat_at=0;
            prev_menu_btns=now_btns;
        }
        if(edge){
            /* Physical input wins arbitration: never release a stale touch on
             * a newly selected tab or a newly staged preset. */
            if(touch.held||touch.queued||settings_panel.gesture_active){
                rgds_settings_panel_cancel_touch(&settings_panel);
                settings_panel.swallow_contact=touch.held;
                touch.queued=0;
            }
            int cat_d=(edge&32u)?1:(edge&16u)?-1:0;
            int row_d=(edge&2u)?1:(edge&1u)?-1:0;
            int val_d=(edge&8u)?1:(edge&4u)?-1:0;
            int act=(edge&256u)?1:(edge&128u)?2:(edge&64u)?5:0;
            rgds_settings_menu_nav(&settings_panel.menu,cat_d,row_d,val_d,act,rgds_settings_default_path(),rgds_settings_validate_candidate,NULL);
        }
    }
    if(!pad||input_suspended){menu_input_armed=0;prev_menu_btns=0;menu_repeat_at=0;}
    rgds_physical_latch_reset(&physical_latch);
    if(input_suspended){rgds_touch_reset(&touch);rgds_settings_panel_cancel_touch(&settings_panel);}
    int owned=rgds_settings_panel_input(&settings_panel,&touch,rgds_settings_default_path());
    int game_changed=rgds_panel_draw(&panel);
    int changed=rgds_settings_panel_draw(&settings_panel,panel.rgba,game_changed);
    if(settings_button_visible()!=settings_button_drawn){changed=1;settings_button_drawn=settings_button_visible();}
    if(settings_button_drawn)settings_button_pixels(settings_panel.rgba);
    if(changed&&!rgds_gles_bottom(settings_panel.rgba)){reject("menu bottom upload failed");return;}
    if(changed||menu_needs_present){
        /* Direct menu composition consumes the backbuffer; never leave
         * a prior native-pose token available for a second swap. */
        swap_ready=0;
        int w,h;SDL_GL_GetDrawableSize(window,&w,&h);
        rgds_gles_set_menu_visible(settings_panel.menu.open);
        if(rgds_gles_compose(w,h)){SDL_GL_SwapWindow(window);swaps++;menu_needs_present=0;}
        else reject("menu presentation failed");
    }
    (void)owned;touch.queued=0;
}
void rgds_platform_discard_pose(void){swap_ready=0;}
uint64_t rgds_platform_swap_requests(void){return swaps;}
static uint16_t remap_sdl_button(unsigned key){
    switch(key){
    case SDL_CONTROLLER_BUTTON_A: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_A));
    case SDL_CONTROLLER_BUTTON_B: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_B));
    case SDL_CONTROLLER_BUTTON_X: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_X));
    case SDL_CONTROLLER_BUTTON_Y: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_Y));
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_L));
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_R));
    case SDL_CONTROLLER_BUTTON_BACK: return rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_BACK));
    case SDL_CONTROLLER_BUTTON_START: return RGDS_PHYSICAL_START;
    default: return 0;
    }
}
static void poll_events(void){
    SDL_Event e;
    while(SDL_PollEvent(&e)){
        if(e.type==SDL_QUIT){fprintf(stderr,"[platform] SDL_QUIT received\n");quit=1;}
        else if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){
            fprintf(stderr,"[platform] focus lost; clearing input\n");rgds_touch_reset(&touch);rgds_settings_panel_cancel_touch(&settings_panel);settings_touch_contact=-1;menu_input_armed=0;prev_menu_btns=0;menu_repeat_at=0;buttons=0;sx=sy=0;
            input_suspended=1;rgds_physical_latch_reset(&physical_latch);rgds_hotkeys_reset(&hotkeys);
            if(f2_down)rgds_hotkeys_f2_event(&hotkeys,1,SDL_CONTROLLER_BUTTON_START,0);
        }else if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED){
            input_suspended=0;rgds_physical_latch_reset(&physical_latch);rgds_hotkeys_reset(&hotkeys);
            if(f2_down)rgds_hotkeys_f2_event(&hotkeys,1,SDL_CONTROLLER_BUTTON_START,0);
            f2_chord_seen=f2_down&&pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START);
        }else if(e.type==SDL_CONTROLLERDEVICEADDED||e.type==SDL_CONTROLLERDEVICEREMOVED)controller_scan();
        else if(e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT&&e.button.which!=(Uint32)-1){
            int w,h,ww,wh,lx,ly;
            SDL_GL_GetDrawableSize(window,&w,&h);SDL_GetWindowSize(window,&ww,&wh);
            DobraLayout layout;const DobraLayer layer={1,320,240,0};
            if(ww>0&&wh>0&&e.button.x>=0&&e.button.x<ww&&e.button.y>=0&&e.button.y<wh&&
               dobra_layout(w,h,w,h/2,&layer,&layer,&layout)&&
               dobra_touch_map(layout.lower,e.button.x*w/ww,e.button.y*h/wh,320,240,0,&lx,&ly)){
                if(settings_button_visible()&&settings_button_hit(lx,ly))open_settings();
                else if(settings_panel.menu.open){
                    rgds_touch_bottom(&touch,RGDS_TOUCH_DOWN,-2,lx,ly);
                    rgds_touch_bottom(&touch,RGDS_TOUCH_UP,-2,lx,ly);
                }
            }
        }
        else if((e.type==SDL_JOYBUTTONDOWN||e.type==SDL_JOYBUTTONUP)&&input_trace){
            fprintf(stderr,"[physical-raw] instance=%d button=%u down=%d\n",(int)e.jbutton.which,
                (unsigned)e.jbutton.button,e.type==SDL_JOYBUTTONDOWN);
        }
        else if((e.type==SDL_CONTROLLERBUTTONDOWN||e.type==SDL_CONTROLLERBUTTONUP)&&
                !input_suspended&&!probe_active&&!scripted&&physical_latch.active&&
                e.cbutton.which==physical_latch.instance){
            int down=e.type==SDL_CONTROLLERBUTTONDOWN;
            unsigned key=e.cbutton.button;
            if(input_trace)fprintf(stderr,"[physical-button] instance=%d sdl=%u down=%d\n",
                (int)e.cbutton.which,key,down);
            if(pad_builtin){
                rgds_hotkeys_event(&hotkeys,key,down,SDL_CONTROLLER_BUTTON_GUIDE,SDL_CONTROLLER_BUTTON_START);
                if(key==SDL_CONTROLLER_BUTTON_GUIDE&&down)rgds_physical_latch_reset(&physical_latch);
            }
            if(down&&!settings_panel.menu.open&&!menu_release_pending&&!rgds_hotkeys_blocks(&hotkeys,key)){
                uint16_t action=remap_sdl_button(key);
                rgds_physical_latch_down(&physical_latch,e.cbutton.which,action);
            }
        }
        else if(e.type==SDL_FINGERDOWN||e.type==SDL_FINGERMOTION||e.type==SDL_FINGERUP){
            if(handheld_input){
                int source=physical_touch_source(e.tfinger.touchId);
                if(input_trace&&e.type==SDL_FINGERDOWN)
                    fprintf(stderr,"[physical-touch] id=%lld source=%s\n",(long long)e.tfinger.touchId,
                        source==RGDS_TOUCH_SOURCE_UPPER?"upper ignored":source==RGDS_TOUCH_SOURCE_LOWER?"lower":"unknown SDL fallback");
                if(source==RGDS_TOUCH_SOURCE_UPPER)continue;
            }
            int w,h,x,y,accepted=0;
            SDL_GL_GetDrawableSize(window,&w,&h);
            if(settings_touch_contact==e.tfinger.fingerId){
                if(e.type==SDL_FINGERUP)settings_touch_contact=-1;
                continue;
            }
            if(dobra_touch_pixel((DobraRect){0,0,w,h},e.tfinger.x,e.tfinger.y,&x,&y)){
                accepted=rgds_touch_stacked(&touch,e.type==SDL_FINGERDOWN?RGDS_TOUCH_DOWN:e.type==SDL_FINGERUP?RGDS_TOUCH_UP:RGDS_TOUCH_MOVE,e.tfinger.fingerId,x,y,w,h);
                if(accepted&&e.type==SDL_FINGERDOWN&&settings_button_visible()&&settings_button_hit(touch.tap_x,touch.tap_y)){
                    open_settings();settings_touch_contact=e.tfinger.fingerId;
                    rgds_touch_reset(&touch);rgds_settings_panel_cancel_touch(&settings_panel);continue;
                }
            }else if(e.type==SDL_FINGERUP)accepted=rgds_touch_bottom(&touch,RGDS_TOUCH_UP,e.tfinger.fingerId,-1,-1);
            else if(e.type==SDL_FINGERMOTION)accepted=rgds_touch_bottom(&touch,RGDS_TOUCH_MOVE,e.tfinger.fingerId,-1,-1);
            if(probe_active&&e.type!=SDL_FINGERMOTION)
                fprintf(stderr,"[panel-probe] touch type=%u raw=%.5f,%.5f accepted=%d logical=%d,%d\n",(unsigned)e.type,e.tfinger.x,e.tfinger.y,accepted,touch.x,touch.y);
        }
    }
}
int rgds_platform_probe_frame(void){
    if(!window||quit)return 0;
    probe_active=1;poll_events();
    if(quit)return 0;
    int w,h;SDL_GL_GetDrawableSize(window,&w,&h);
    rgds_panel_probe(&panel,&touch);touch.queued=0;
    if(!rgds_gles_probe_top()||!rgds_gles_bottom(panel.rgba)||!rgds_gles_compose(w,h))return reject("panel probe rendering");
    SDL_GL_SwapWindow(window);swaps++;
    return 1;
}
static signed char axis(int v,int max){
    return rgds_condition_axis(v,max,rgds_settings_get(RGDS_DEADZONE),rgds_settings_get(RGDS_SENSITIVITY));
}
static int pressed(int id){return pad&&!rgds_hotkeys_blocks(&hotkeys,(unsigned)id)&&SDL_GameControllerGetButton(pad,id);}
void rgds_platform_logic_input(void){
    poll_events();controller_scan();poll_f2();poll_lid();check_system_resume();buttons=0;sx=sy=gPortCamX=gPortCamY=0;
    /* Logic entry can itself discover a new suspend/resume. In this
     * state the owner must restore the context before any HUD upload,
     * touch action, map setting write or game input commit. The native
     * loop calls pause_for_suspend immediately after this function. */
    if(quit||lid_closed||system_suspended||system_resumed){
        rgds_physical_latch_reset(&physical_latch);
        rgds_touch_reset(&touch);rgds_settings_panel_cancel_touch(&settings_panel);
        settings_touch_contact=-1;
        gPortTouchOcarina=gPortTouchBoots=0;gPortTouchPage=-1;gPortFloorReq=-1;
        gPortTouchAssignC=-1;gPortTouchAssignSlot=-1;gPortTouchEquip=-1;
        return;
    }
    if(pad&&!input_suspended&&!hotkeys.f1&&!hotkeys.f2){
        if(pressed(SDL_CONTROLLER_BUTTON_A))buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_A);
        if(pressed(SDL_CONTROLLER_BUTTON_B))buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_B);
        if(pressed(SDL_CONTROLLER_BUTTON_X))buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_X);
        if(pressed(SDL_CONTROLLER_BUTTON_Y))buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_Y);
        if(pressed(SDL_CONTROLLER_BUTTON_START))buttons|=RGDS_PHYSICAL_START;
        if(pressed(SDL_CONTROLLER_BUTTON_BACK))buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_BACK);
        if(pressed(SDL_CONTROLLER_BUTTON_LEFTSHOULDER))buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        if(pressed(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))buttons|=remap_sdl_button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        if(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>16384)
            buttons|=rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_RT));
        if(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>16384)
            buttons|=rgds_n64_action_mask(rgds_settings_get(RGDS_REMAP_LT));
        sx=axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX),80);
        sy=axis(-SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY),80);
        if(gPortMenuInput>0){if(pressed(SDL_CONTROLLER_BUTTON_DPAD_UP))sy=80;if(pressed(SDL_CONTROLLER_BUTTON_DPAD_DOWN))sy=-80;if(pressed(SDL_CONTROLLER_BUTTON_DPAD_LEFT))sx=-80;if(pressed(SDL_CONTROLLER_BUTTON_DPAD_RIGHT))sx=80;}
        else {if(pressed(SDL_CONTROLLER_BUTTON_DPAD_UP))buttons|=0x0008;if(pressed(SDL_CONTROLLER_BUTTON_DPAD_DOWN))buttons|=0x0004;if(pressed(SDL_CONTROLLER_BUTTON_DPAD_LEFT))buttons|=0x0002;if(pressed(SDL_CONTROLLER_BUTTON_DPAD_RIGHT))buttons|=0x0001;}
        if(input_board==RGDS_BOARD_ORIGINAL&&PortRgds_RightCameraEnabled()){
            int dz=rgds_settings_get(RGDS_DEADZONE),sens=rgds_settings_get(RGDS_CAMERA_SENS);
            int x=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTX);
            int y=-SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTY);
            /* Ignore the small idle drift observed on the original. */
            if(dz<4)dz=4;
            gPortCamX=rgds_condition_axis(rgds_settings_get(RGDS_CAMERA_INVERT_X)?-x:x,127,dz,sens);
            gPortCamY=rgds_condition_axis(rgds_settings_get(RGDS_CAMERA_INVERT_Y)?-y:y,127,dz,sens);
        }
    }
    rgds_physical_filter_camera(rgds_physical_suppress_camera(pad_builtin,input_board),&gPortCamX,&gPortCamY);
    buttons=rgds_physical_latch_commit(&physical_latch,buttons);
    unsigned actions=rgds_hotkeys_take(&hotkeys);
    int hotkey_owned=hotkeys.f1||hotkeys.f2||actions!=0;
    if(actions&RGDS_HOTKEY_QUIT){quit=1;buttons=0;}
    if(actions&RGDS_HOTKEY_SETTINGS)open_settings();
    if(menu_release_pending&&!settings_panel.menu.open){
        hotkey_owned=1;rgds_physical_latch_reset(&physical_latch);
        if(!menu_buttons(1)&&!hotkeys.f1&&!hotkeys.f2)menu_release_pending=0;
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
        rgds_touch_reset(&touch);
        if(e.tap_x>=0){
            rgds_touch_bottom(&touch,RGDS_TOUCH_DOWN,1,e.tap_x,e.tap_y);
            rgds_touch_bottom(&touch,RGDS_TOUCH_UP,1,e.tap_x,e.tap_y);
        }
        if(e.first&&e.first==desktop_script.tick)
            fprintf(stderr,"[desktop-input] tick=%u mask=%04x stick=%d,%d tap=%d,%d\n",
                desktop_script.tick,(unsigned)buttons,e.x,e.y,e.tap_x,e.tap_y);
    }
    if(gPortMenuInput>0)gPortMenuInput--;
    uint64_t start=mono_ns();
    unsigned redraws=panel.hud_redraws;
    int owned=hotkey_owned;
    if(owned)rgds_touch_reset(&touch);
    else owned=rgds_settings_panel_input(&settings_panel,&touch,rgds_settings_default_path());
    if(owned){
        struct RgdsTouch neutral;rgds_touch_reset(&neutral);
        buttons=0;sx=sy=gPortCamX=gPortCamY=0;
        (void)rgds_panel_poll(&panel,&neutral,0);
        gPortTouchOcarina=gPortTouchBoots=0;gPortTouchPage=-1;gPortFloorReq=-1;
        gPortTouchAssignC=-1;gPortTouchAssignSlot=-1;gPortTouchEquip=-1;
    }else buttons=rgds_panel_poll(&panel,&touch,buttons);
    if(panel.map_zoom_dirty){
        panel.map_zoom_dirty=0;
        rgds_settings_set(RGDS_MAP_ZOOM,panel.map_zoom);
        (void)rgds_settings_save(rgds_settings_default_path());
    }
    int game_changed=rgds_panel_draw(&panel);
    int changed=rgds_settings_panel_draw(&settings_panel,panel.rgba,game_changed);
    if(settings_button_visible()!=settings_button_drawn){changed=1;settings_button_drawn=settings_button_visible();}
    if(settings_button_drawn)settings_button_pixels(settings_panel.rgba);
    uint64_t drawn=mono_ns();
    panel_stats.updates++;
    panel_stats.hud_redraws+=panel.hud_redraws-redraws;
    if(start&&drawn>=start)panel_stats.cpu_ns+=drawn-start;
    if(changed){
        uint64_t uploads=rgds_gles_stats().bottom_uploads;
        if(!rgds_gles_bottom(settings_panel.rgba))reject("bottom upload failed");
        else panel_stats.uploads+=rgds_gles_stats().bottom_uploads-uploads;
        uint64_t end=mono_ns();
        if(drawn&&end>=drawn)panel_stats.upload_ns+=end-drawn;
    }
}
/* Clear borrowed game pointers before the owning gamestate is destroyed. */
void PortRgds_ResetGameUI(void){
    gPortMinimap.tex=NULL;gPortHudIconSeg=NULL;gPortInCutscene=0;gPortMenuInput=0;
    gPortTouchOcarina=gPortTouchBoots=0;gPortTouchPage=-1;
    gPortTouchAssignC=-1;gPortTouchAssignSlot=-1;gPortTouchEquip=-1;
    gPortFloorReq=-1;gPortFloorMap.numFloors=0;gPortFloorMap.mapSlot=-1;gPortFloorMap.tex=NULL;
    rgds_panel_init(&panel);rgds_touch_reset(&touch);
    rgds_settings_panel_reset(&settings_panel);
    int game_changed=rgds_panel_draw(&panel);
    if(rgds_settings_panel_draw(&settings_panel,panel.rgba,game_changed)){
        settings_button_drawn=settings_button_visible();
        if(settings_button_drawn)settings_button_pixels(settings_panel.rgba);
        if(!rgds_gles_bottom(settings_panel.rgba))reject("bottom upload failed");
    }
}
unsigned short PortInput_GetPad(signed char *x,signed char *y){if(x)*x=sx;if(y)*y=sy;return buttons;}
static void wm_init(void){if(!window&&!rgds_platform_open(0))quit=1;}
static void wm_loop(void(*run)(void)){while(!quit)run();}
static void wm_size(uint32_t *w,uint32_t *h){*w=320;*h=240;}
static bool wm_start(void){return !quit;}
static int finish_and_compose(int measured,uint64_t start,uint64_t drawn){
    int w,h;SDL_GL_GetDrawableSize(window,&w,&h);
    int ok=rgds_gles_finish_top();
    uint64_t finished=measured?mono_ns():0;
    swap_ready=ok&&rgds_gles_compose(w,h);
    uint64_t composed=measured?mono_ns():0;
    if(!swap_ready)reject("frame composition failed");
    if(measured&&swap_ready&&!quit){
        pose_host_stats.composed++;
        if(start&&drawn>=start&&finished>=drawn&&composed>=finished){
            pose_host_stats.geometry_ns+=drawn-start;
            pose_host_stats.finish_ns+=finished-drawn;
            pose_host_stats.compose_ns+=composed-finished;
            pose_host_stats.timed++;
        }else pose_host_stats.clock_invalid++;
    }
    return swap_ready&&!quit;
}
static void wm_begin(void){(void)finish_and_compose(0,0,0);}
static void wm_end(void){
    if(!swap_ready)return;
    swap_ready=0; /* consume exactly once, before requesting the swap */
    if(window&&!quit){SDL_GL_SwapWindow(window);swaps++;}
}
/* The 20 Hz loop records once, then calls these at presentation deadlines. */
int rgds_platform_draw_pose(unsigned pose){
    if(quit||swap_ready)return 0;
    uint64_t start=mono_ns();
    if(!rgds_gles_draw_recorded(pose))return 0;
    return finish_and_compose(1,start,mono_ns());
}
int rgds_platform_draw_hidden_canonical(void){
    if(quit||swap_ready)return 0;
    uint64_t start=mono_ns();
    if(!rgds_gles_draw_hidden_canonical())return 0;
    uint64_t drawn=mono_ns();
    if(!rgds_gles_finish_top()||quit)return 0;
    uint64_t finished=mono_ns();
    pose_host_stats.hidden++;
    if(start&&drawn>=start&&finished>=drawn){
        pose_host_stats.geometry_ns+=drawn-start;
        pose_host_stats.finish_ns+=finished-drawn;pose_host_stats.timed++;
    }else pose_host_stats.clock_invalid++;
    /* No composition, no pending swap. Canonical game depth remains. */
    return 1;
}
int rgds_platform_present_pose(void){
    if(!swap_ready)return 0;
    /* Final defense: the native clock checks ownership immediately
     * before this call. No polling or GL work is nested in this test. */
    if(rgds_platform_presentation_blocked()){swap_ready=0;return 0;}
    wm_end();return !quit;
}
uint8_t *rgds_platform_debug_capture_stack(int *w,int *h){
    if(!window||quit||!swap_ready||!w||!h)return NULL;
    SDL_GL_GetDrawableSize(window,w,h);
    if(*w<=0||*h<=0||*w>4096||*h>4096)return NULL;
    size_t bytes=(size_t)*w**h*4u;
    uint8_t *rgba=malloc(bytes);
    if(rgba&&!rgds_gles_debug_capture_stacked(*w,*h,rgba,bytes)){free(rgba);return NULL;}
    return rgba;
}
static double wm_time(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (double)t.tv_sec+t.tv_nsec/1e9;}
struct GfxWindowManagerAPI gfx_rgds_window_api={wm_init,wm_loop,wm_size,poll_events,wm_start,wm_begin,wm_end,wm_time};
