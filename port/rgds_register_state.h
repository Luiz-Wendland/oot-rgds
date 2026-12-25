#ifndef RGDS_REGISTER_STATE_H
#define RGDS_REGISTER_STATE_H
#include "rgds_shader_source.h"
#include "rgds_shader_program.h"
#include <string.h>

/* Shared effective register contract: independent of record storage,
 * render targets, and pass sequencing. */
/* The recorder and ordered replay use the same quantized-register
 * comparisons. Inline avoids extra per-batch calls on the hot path. */
/* The first passing rounded byte is max(blend alpha, 32) when
 * coverage-times-alpha is also active. A zero reference accepts zero. */
/* One integer normalization for both uploaded state and comparison.
 * Never clamp the independent cycle-0 threshold. */
static inline uint8_t rgds_effective_alpha_ref(uint32_t flags,uint8_t ref){
    return (flags&RGDS_SHADER_OPT_COVERAGE32)&&!(flags&RGDS_SHADER_OPT_ALPHA_CYCLE0)&&ref<32?32:ref;
}

/* Linked GLSL uniform locations describe the actual register inputs of
 * this program. Keep every live register, including independent blend
 * weight and alpha threshold. Only ignore registers optimized out by
 * the linker. Texture generations and fixed-function state are still
 * compared strictly, and only adjacent batches may coalesce. */
/* Exactly the values uniform_fog_color and alpha_cutoff upload.
 * Fog RGB is never rounded here. Independent blend weight below
 * still compares raw fog alpha, including on a merged batch. */
static inline int rgds_effective_fog_equal(const struct ShaderProgram *p,const uint8_t *a,const uint8_t *b,int raw_registers){
    if(!memcmp(a,b,4))return 1;
    return RGDS_P2_EFFECTIVE_STATE&&!raw_registers&&rgds_shader_fog_register_weight(p->flags)&&
           !memcmp(a,b,3)&&(a[3]>>3)==(b[3]>>3);
}
static inline int rgds_effective_ref_equal(const struct ShaderProgram *p,uint8_t a,uint8_t b,int raw_registers){
    return a==b||(RGDS_P2_EFFECTIVE_STATE&&!raw_registers&&
           rgds_effective_alpha_ref(p->flags,a)==rgds_effective_alpha_ref(p->flags,b));
}

#endif
