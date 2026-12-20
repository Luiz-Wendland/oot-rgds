#ifndef GFX_CC_H
#define GFX_CC_H
#include <stdint.h>

/* Four-bit inputs in the shared RDP shader key. */
enum {
    CCS_0 = 0, CCS_1, CCS_TEX0, CCS_TEX1,
    CCS_TEX0A, CCS_TEX1A, CCS_SHADE, CCS_SHADEA,
    CCS_PRIM, CCS_PRIMA, CCS_ENV, CCS_ENVA,
    CCS_LODF, CCS_PRIMLODF, CCS_COMB, CCS_COMBA
};
#define CC_SRC(key, cycle, channel, slot) \
    ((uint8_t)(((key) >> (32*(cycle) + 16*(channel) + 4*(slot))) & 15))
#define SHADER_OPT_ALPHA 1
#define SHADER_OPT_FOG 2
#define SHADER_OPT_TEXTURE_EDGE 4
#define SHADER_OPT_TEX0 8
#define SHADER_OPT_TEX1 16

/* Replay snapshots the blend threshold together with both LOD fractions. */
struct GfxCombineConsts {
    uint8_t prim[4], env[4], fog[4];
    uint8_t prim_lod_frac, lod_frac, alpha_ref;
};
_Static_assert(sizeof(struct GfxCombineConsts) == 15, "combiner replay layout");
#endif
