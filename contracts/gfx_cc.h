#ifndef GFX_CC_H
#define GFX_CC_H
#include <stdint.h>
enum { CCS_0, CCS_1, CCS_TEX0, CCS_TEX1, CCS_TEX0A, CCS_TEX1A, CCS_SHADE, CCS_SHADEA, CCS_PRIM, CCS_PRIMA, CCS_ENV, CCS_ENVA, CCS_LODF, CCS_PRIMLODF, CCS_COMB, CCS_COMBA };
#define CC_SRC(id0, cycle, ch, slot) ((uint8_t)(((id0) >> ((cycle) * 32 + (ch) * 16 + (slot) * 4)) & 0xF))
#define SHADER_OPT_ALPHA (1 << 0)
#define SHADER_OPT_FOG (1 << 1)
#define SHADER_OPT_TEXTURE_EDGE (1 << 2)
#define SHADER_OPT_TEX0 (1 << 3)
#define SHADER_OPT_TEX1 (1 << 4)
struct GfxCombineConsts { uint8_t prim[4], env[4], fog[4]; uint8_t prim_lod_frac, lod_frac, alpha_ref; };
#endif
