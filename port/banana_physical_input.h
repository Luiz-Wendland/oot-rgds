#ifndef RGDS_BANANA_PHYSICAL_INPUT_H
#define RGDS_BANANA_PHYSICAL_INPUT_H
#include <stdint.h>
#include <string.h>

/* Both models expose the same GUID and ADC channels. Only the Plus has
 * unconnected ABS_RX/RY; detect the board, not the pad or resolution.
 * BananaLinux 2c1db6816a3748a9da8fb6728ebad90555050818. */
enum { RGDS_BOARD_UNKNOWN, RGDS_BOARD_ORIGINAL, RGDS_BOARD_PLUS };
static inline int rgds_board_from_token(const char *s){
    if(!s)return RGDS_BOARD_UNKNOWN;
    if(!strcmp(s,"rgds-plus"))return RGDS_BOARD_PLUS;
    if(!strcmp(s,"rgds"))return RGDS_BOARD_ORIGINAL;
    return RGDS_BOARD_UNKNOWN;
}
static inline int rgds_board_from_model(const char *s){
    if(!s)return RGDS_BOARD_UNKNOWN;
    /* Accept firmware case and revision suffixes, retaining the vendor guard. */
    char model[128];
    size_t n=strlen(s);
    if(n>=sizeof model)return RGDS_BOARD_UNKNOWN;
    for(size_t i=0;i<=n;i++)
        model[i]=(s[i]>='A'&&s[i]<='Z')?(char)(s[i]+('a'-'A')):s[i];
    if(!strncmp(model,"anbernic rg ds plus",19)&&(model[19]==0||model[19]==' '))
        return RGDS_BOARD_PLUS;
    if(!strcmp(model,"anbernic rg ds")||!strncmp(model,"anbernic rg ds rev",18))
        return RGDS_BOARD_ORIGINAL;
    return RGDS_BOARD_UNKNOWN;
}
static inline int rgds_board_from_cmdline(const char *s){
    if(!s)return RGDS_BOARD_UNKNOWN;
    while(*s){
        s+=strspn(s," \t\r\n");
        size_t n=strcspn(s," \t\r\n");
        if(n==sizeof("banana.board=rgds-plus")-1&&!memcmp(s,"banana.board=rgds-plus",n))return RGDS_BOARD_PLUS;
        if(n==sizeof("banana.board=rgds")-1&&!memcmp(s,"banana.board=rgds",n))return RGDS_BOARD_ORIGINAL;
        s+=n;
    }
    return RGDS_BOARD_UNKNOWN;
}
static inline const char *rgds_board_name(int board){
    return board==RGDS_BOARD_PLUS?"rgds-plus":board==RGDS_BOARD_ORIGINAL?"rgds":"unknown";
}
#define RGDS_BUILTIN_PAD_GUID "190000004b4800000111000000010000"
#define RGDS_BUILTIN_PAD_CRC_GUID "19009b4d4b4800000111000000010000"
#define RGDS_BUILTIN_PAD_PREFIX ",retrogame_joypad,a:b1,b:b0,back:b8,guide:b10,dpdown:b14,dpleft:b15,dpright:b16,dpup:b13,leftshoulder:b4,leftstick:b11,lefttrigger:b6,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b12,righttrigger:b7,"
#define RGDS_BUILTIN_PAD_SUFFIX "start:b9,x:b2,y:b3,platform:Linux,"
#define RGDS_BUILTIN_PAD_BINDINGS RGDS_BUILTIN_PAD_PREFIX RGDS_BUILTIN_PAD_SUFFIX
#define RGDS_BUILTIN_PAD_DUAL_BINDINGS RGDS_BUILTIN_PAD_PREFIX "rightx:a2,righty:a3," RGDS_BUILTIN_PAD_SUFFIX
#define RGDS_BUILTIN_PAD_MAPPING RGDS_BUILTIN_PAD_GUID RGDS_BUILTIN_PAD_BINDINGS
#define RGDS_BUILTIN_PAD_CRC_MAPPING RGDS_BUILTIN_PAD_CRC_GUID RGDS_BUILTIN_PAD_BINDINGS
#define RGDS_BUILTIN_PAD_DUAL_MAPPING RGDS_BUILTIN_PAD_GUID RGDS_BUILTIN_PAD_DUAL_BINDINGS
#define RGDS_BUILTIN_PAD_CRC_DUAL_MAPPING RGDS_BUILTIN_PAD_CRC_GUID RGDS_BUILTIN_PAD_DUAL_BINDINGS
static inline const char *rgds_physical_mapping(int board,int crc){
    /* Like BananaOS, retain a possible real stick on an unknown board. */
    if(board==RGDS_BOARD_PLUS)return crc?RGDS_BUILTIN_PAD_CRC_MAPPING:RGDS_BUILTIN_PAD_MAPPING;
    return crc?RGDS_BUILTIN_PAD_CRC_DUAL_MAPPING:RGDS_BUILTIN_PAD_DUAL_MAPPING;
}
static inline int rgds_physical_is_builtin(const char *guid){
    return guid&&(strcmp(guid,RGDS_BUILTIN_PAD_GUID)==0||
                  strcmp(guid,RGDS_BUILTIN_PAD_CRC_GUID)==0);
}
static inline int rgds_physical_suppress_camera(int builtin,int board){
    return builtin&&board==RGDS_BOARD_PLUS;
}
static inline void rgds_physical_filter_camera(int suppress,signed char *x,signed char *y){
    if(suppress){*x=0;*y=0;}
}
/* The separate BTN_Z device is Home on the original and Back on the Plus. */
static inline int rgds_physical_is_f2_device(const char *name,int has_btn_z){
    return has_btn_z&&name&&(strstr(name,"adc-keys-home")||strstr(name,"adc-keys-back"));
}
/* SDL 2.32.10 Linux evdev uses the open fd as SDL_TouchID. Resolve that
 * fd to an event device, then its sysfs path; never guess event numbers. */
static inline const char *rgds_physical_event_name(const char *path){
    const char prefix[]="/dev/input/";
    if(!path||strncmp(path,prefix,sizeof prefix-1))return NULL;
    const char *name=path+sizeof prefix-1;
    if(strncmp(name,"event",5)||!name[5]||strspn(name+5,"0123456789")!=strlen(name+5))return NULL;
    return name;
}
enum { RGDS_TOUCH_SOURCE_UNKNOWN=-1, RGDS_TOUCH_SOURCE_UPPER=0, RGDS_TOUCH_SOURCE_LOWER=1 };
static inline int rgds_physical_touch_source(const char *sysfs_path){
    if(sysfs_path&&strstr(sysfs_path,"/fe5c0000.i2c/"))return RGDS_TOUCH_SOURCE_UPPER;
    if(sysfs_path&&strstr(sysfs_path,"/fe5e0000.i2c/"))return RGDS_TOUCH_SOURCE_LOWER;
    return RGDS_TOUCH_SOURCE_UNKNOWN;
}

/* Capture remappable physical button DOWN events between 20 Hz pad samples.
 * Only the selected controller contributes. A completed short tap is represented
 * as one held sample; held buttons remain held, never auto-repeat. Including B
 * and C-buttons prevents ocarina note loss on fast taps between 20 Hz ticks.
 * Z/L/R cover the other remappable N64 actions. */
#define RGDS_PHYSICAL_A 0x8000u
#define RGDS_PHYSICAL_B 0x4000u
#define RGDS_PHYSICAL_Z 0x2000u
#define RGDS_PHYSICAL_START 0x1000u
#define RGDS_PHYSICAL_CBUTTONS 0x000Fu
#define RGDS_PHYSICAL_L 0x0020u
#define RGDS_PHYSICAL_R 0x0010u
#define RGDS_PHYSICAL_LATCH_MASK (RGDS_PHYSICAL_A|RGDS_PHYSICAL_B|RGDS_PHYSICAL_Z|RGDS_PHYSICAL_START|RGDS_PHYSICAL_CBUTTONS|RGDS_PHYSICAL_L|RGDS_PHYSICAL_R)
struct RgdsPhysicalLatch { int32_t instance; uint16_t pending; int active; };
static inline void rgds_physical_latch_reset(struct RgdsPhysicalLatch *s){
    s->pending=0;
}
static inline void rgds_physical_latch_bind(struct RgdsPhysicalLatch *s,int active,int32_t instance){
    if(!active||!s->active||instance!=s->instance)s->pending=0;
    s->active=active;s->instance=instance;
}
static inline void rgds_physical_latch_down(struct RgdsPhysicalLatch *s,int32_t instance,uint16_t action){
    if(s->active&&s->instance==instance)s->pending|=action&RGDS_PHYSICAL_LATCH_MASK;
}
static inline uint16_t rgds_physical_latch_commit(struct RgdsPhysicalLatch *s,uint16_t held){
    uint16_t out=held|(s->active?s->pending:0);
    s->pending=0;
    return out;
}
#endif
