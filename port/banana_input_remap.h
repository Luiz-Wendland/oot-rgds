#ifndef RGDS_BANANA_INPUT_REMAP_H
#define RGDS_BANANA_INPUT_REMAP_H
#include <stdint.h>

/* Remappable N64 target actions. Index 0 is NONE; indices 1..10 map to N64
 * pad bitmasks. F1 (Guide) and F2 (evdev BTN_Z) are handled by banana_hotkeys.h
 * before remapping so F1+Start / F2+Start can never be blocked. */
enum RgdsN64Action {
    RGDS_ACT_NONE = 0,
    RGDS_ACT_A,
    RGDS_ACT_B,
    RGDS_ACT_Z,
    RGDS_ACT_L,
    RGDS_ACT_R,
    RGDS_ACT_CUP,
    RGDS_ACT_CDOWN,
    RGDS_ACT_CLEFT,
    RGDS_ACT_CRIGHT,
    RGDS_ACT_START,
    RGDS_ACT_COUNT
};

static inline uint16_t rgds_n64_action_mask(int action){
    static const uint16_t masks[RGDS_ACT_COUNT]={
        0x0000u, /* NONE */
        0x8000u, /* A */
        0x4000u, /* B */
        0x2000u, /* Z */
        0x0020u, /* L */
        0x0010u, /* R */
        0x0008u, /* C-UP */
        0x0004u, /* C-DOWN */
        0x0002u, /* C-LEFT */
        0x0001u, /* C-RIGHT */
        0x1000u  /* START */
    };
    return (action>=0&&action<RGDS_ACT_COUNT)?masks[action]:0u;
}

static inline const char *rgds_n64_action_name(int action){
    static const char *const names[RGDS_ACT_COUNT]={
        "NONE","A","B","Z","L","R","C-UP","C-DOWN","C-LEFT","C-RIGHT","START"
    };
    return (action>=0&&action<RGDS_ACT_COUNT)?names[action]:"NONE";
}

/* Analog stick conditioning: configurable deadzone (0..40%) and sensitivity (50..150%). */
static inline signed char rgds_condition_axis(int raw,int max_out,int deadzone_pct,int sensitivity_pct){
    if(deadzone_pct<0)deadzone_pct=0;
    if(deadzone_pct>40)deadzone_pct=40;
    if(sensitivity_pct<50)sensitivity_pct=50;
    if(sensitivity_pct>150)sensitivity_pct=150;
    int dz=(deadzone_pct*32767)/100;
    int a=raw<0?-raw:raw;
    if(a<=dz)return 0;
    int denom=32767-dz;
    if(denom<=0)return 0;
    int64_t scaled=(int64_t)(a-dz)*max_out*sensitivity_pct/((int64_t)denom*100);
    if(scaled>max_out)scaled=max_out;
    return (signed char)(raw<0?-scaled:scaled);
}
#endif
