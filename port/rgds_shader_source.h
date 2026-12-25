#ifndef RGDS_SHADER_SOURCE_H
#define RGDS_SHADER_SOURCE_H
#include <stddef.h>
#include <stdint.h>
#include "gfx_rgds_gles.h"

/* Internal renderer API, not donor ABI. Source generation owns no GL
 * resources or mutable context state. The caller provides the buffer,
 * key and flags; it owns compile/link, cache, timing and sticky errors. */
/* Internal variant only; never set by the donor shader ABI. */
#define RGDS_SHADER_OPT_DEPTH_ONLY (1u << 28)
/* Internal, upper-presentation-only diagnostic variants. Never donor keys. */
#define RGDS_SHADER_OPT_PROBE_FLAT_RGB (1u << 29)
#define RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED (1u << 30)

extern const char rgds_shader_vertex_source[];
/* Opt-in exact source specializations (P3). The reference entry point
 * always uses profile 0; the GLES owner reads RGDS_P3_SHADER_EXACT once
 * per context and passes the same profile to every linked program. */
#define RGDS_SHADER_EXACT_POINT_CLAMP (1u<<0)
#define RGDS_SHADER_EXACT_FINAL_CLAMP (1u<<1)
#define RGDS_SHADER_EXACT_ALL (RGDS_SHADER_EXACT_POINT_CLAMP|RGDS_SHADER_EXACT_FINAL_CLAMP)
/* Returns 0 on source-buffer exhaustion. Callers supply a valid buffer. */
int rgds_shader_fragment_source(char *b,size_t cap,uint64_t key,uint32_t flags);
int rgds_shader_fragment_source_ex(char *b,size_t cap,uint64_t key,uint32_t flags,unsigned exact);
unsigned rgds_shader_late_tex_mask(uint64_t key,uint32_t flags);

/* These predicates are also used in per-batch render-state decisions.
 * Keep the one authoritative implementation inline; do not introduce
 * a call, allocation or state copy in the replay path. */
static inline int rgds_shader_cc9_combined(unsigned src){return src==CCS_COMB||src==CCS_COMBA;}

/* Only RDP5 fog and RGB555 accept exact integer colors. Keep the
 * normalized path for continuous/legacy fog. Alpha stays normalized
 * for every test and blender, regardless of RGB representation. */
static inline int rgds_shader_cc9_byte_color(uint32_t flags){
    return RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_COLOR&&(flags&RGDS_SHADER_OPT_CC9)&&
        (!(flags&SHADER_OPT_FOG)||(flags&RGDS_SHADER_OPT_FOG_RDP5))&&
        (flags&(RGDS_SHADER_OPT_RGB555|SHADER_OPT_FOG));
}

/* The final complementary RDP5 blender consumes rounded alpha bytes.
 * For CC9 the combiner already produces those exact integers. Keep
 * bytes through half-integer tests and ordered alpha pattern; exclude
 * the legacy edge comparison and any independently sourced blend
 * factor. The final bypass at 255 and /32 weights remain unchanged. */
static inline int rgds_shader_cc9_byte_alpha(uint32_t flags){
    return RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_ALPHA&&(flags&RGDS_SHADER_OPT_CC9)&&
        (flags&RGDS_SHADER_OPT_BLEND_RDP5)&&
        !(flags&(SHADER_OPT_TEXTURE_EDGE|RGDS_SHADER_OPT_BLEND_FOG_WEIGHT|RGDS_SHADER_OPT_BLEND_SHADE_ALPHA));
}

/* RDP5 fog: the primitive register is already a CPU byte; its
 * five-bit weight is invariant for a batch. Shade-derived weights
 * reuse the exact CC9/CC8 rounded byte or the ordered shade byte.
 * Continuous fog and final independent blend weights keep their
 * original normalized representation. */
static inline int rgds_shader_fog_register_weight(uint32_t flags){
    const uint32_t required=SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_FOG_PRIM;
    return RGDS_P2_FOG_WEIGHTS&&(flags&required)==required;
}

#endif
