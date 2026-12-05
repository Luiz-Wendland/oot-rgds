#ifndef RGDS_BANANA_PHYSICAL_INPUT_H
#define RGDS_BANANA_PHYSICAL_INPUT_H
#include <stdint.h>
#include <string.h>

/* BananaOS v0.6.0 mod_BananaOS.txt: the built-in pad has one stick.
 * The ADC exposes unconnected ABS_RX/RY; never interpret them as camera.
 * The exact GUID limits the policy to the built-in controller. */
#define RGDS_BUILTIN_PAD_GUID "190000004b4800000111000000010000"
#define RGDS_BUILTIN_PAD_CRC_GUID "19009b4d4b4800000111000000010000"
/* BananaLinux retroarch/retrogame_joypad.cfg binds F to raw button 10.
 * Expose it as SDL Guide for the same shortcuts used by Zelda3-rgds. */
#define RGDS_BUILTIN_PAD_BINDINGS ",retrogame_joypad,a:b1,b:b0,back:b8,guide:b10,dpdown:b14,dpleft:b15,dpright:b16,dpup:b13,leftshoulder:b4,leftstick:b11,lefttrigger:b6,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b12,righttrigger:b7,start:b9,x:b2,y:b3,platform:Linux,"
#define RGDS_BUILTIN_PAD_MAPPING RGDS_BUILTIN_PAD_GUID RGDS_BUILTIN_PAD_BINDINGS
#define RGDS_BUILTIN_PAD_CRC_MAPPING RGDS_BUILTIN_PAD_CRC_GUID RGDS_BUILTIN_PAD_BINDINGS
static inline int rgds_physical_is_builtin(const char *guid){
    return guid&&(strcmp(guid,RGDS_BUILTIN_PAD_GUID)==0||
                  strcmp(guid,RGDS_BUILTIN_PAD_CRC_GUID)==0);
}
static inline void rgds_physical_filter_camera(int builtin,signed char *x,signed char *y){
    if(builtin){*x=0;*y=0;}
}

/* Capture physical A/B/Start/C-button DOWN events between 20 Hz pad samples.
 * Only the selected controller contributes. A completed short tap is represented
 * as one held sample; held buttons remain held, never auto-repeat. Including B
 * and C-buttons prevents ocarina note loss on fast taps between 20 Hz ticks. */
#define RGDS_PHYSICAL_A 0x8000u
#define RGDS_PHYSICAL_B 0x4000u
#define RGDS_PHYSICAL_START 0x1000u
#define RGDS_PHYSICAL_CBUTTONS 0x000Fu
#define RGDS_PHYSICAL_LATCH_MASK (RGDS_PHYSICAL_A|RGDS_PHYSICAL_B|RGDS_PHYSICAL_START|RGDS_PHYSICAL_CBUTTONS)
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
