#ifndef RGDS_ALPHA_PROOF_H
#define RGDS_ALPHA_PROOF_H
#include "rgds_shader_source.h"

/* CPU-only proofs for the precise subset already used by P2/R.5.
 * No texture, vertex or GL state is inspected or modified. Unknown is
 * not a proof; do not extrapolate to arbitrary RDP alpha equations. */
/* Conservative exact constant subset of the optimized CC9 alpha
 * emitter. Only direct D (A=B, zero C, or initial zero COMBINED).
 * Do not infer texture/shade values, or reassociate signed products.
 * Known raw D values are [0,256], already in ABD's [-128,383];
 * clamping to the threshold byte domain changes only ONE (256). */
static inline int rgds_constant_alpha_lane(uint64_t key,int cycle,int prev,const struct GfxCombineConsts *cc){
    unsigned a=CC_SRC(key,cycle,1,0),b=CC_SRC(key,cycle,1,1);
    unsigned c=CC_SRC(key,cycle,1,2),d=CC_SRC(key,cycle,1,3);
    /* A runtime-zero C from cycle 0 does not prove the generator
     * eliminated an unknown product (e.g. nonfinite interpolant).
     * Accept only the initial COMBINED=0 collapse, never infer that
     * multiplying an unknown runtime expression by zero is safe. */
    if(a!=b&&c!=CCS_0&&!(cycle==0&&rgds_shader_cc9_combined(c)))return -1;
    switch(d){
    case CCS_0:return 0;
    case CCS_1:return 256;
    case CCS_PRIM:case CCS_PRIMA:return cc->prim[3];
    case CCS_ENV:case CCS_ENVA:return cc->env[3];
    case CCS_LODF:return cc->lod_frac;
    case CCS_PRIMLODF:return cc->prim_lod_frac;
    case CCS_COMB:case CCS_COMBA:return prev;
    default:return -1;
    }
}
static inline int rgds_alpha_below(int raw,unsigned ref){
    return raw>=0&&(unsigned)(raw>255?255:raw)<ref;
}

static inline int rgds_alpha_proven_reject(uint64_t key,uint32_t f,const struct GfxCombineConsts *cc){
    const uint32_t need=RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD;
    /* Threshold tests occur before coverage replacement or blend
     * weights. An integer byte is below either ref or (ref-.5)/255
     * iff it is strictly below ref. Ordered alpha pattern can rescue
     * an otherwise rejected fragment; exclude it and COPY entirely. */
    if(!RGDS_P2_CC9_SPECIALIZE||(f&need)!=need||
       (f&(RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_COPY_ALPHA)))return 0;
    int first=rgds_constant_alpha_lane(key,0,0,cc);
    unsigned ref=cc->alpha_ref;
    if(f&RGDS_SHADER_OPT_ALPHA_CYCLE0){
        if(rgds_alpha_below(first,ref))return 1;
        if(!(f&RGDS_SHADER_OPT_COVERAGE32))return 0;
        return rgds_alpha_below(rgds_constant_alpha_lane(key,1,first,cc),32);
    }
    if((f&RGDS_SHADER_OPT_COVERAGE32)&&ref<32)ref=32;
    return rgds_alpha_below(rgds_constant_alpha_lane(key,1,first,cc),ref);
}

enum RgdsAlphaPassProof { RGDS_ALPHA_PASS_EXCLUDED, RGDS_ALPHA_PASS_UNKNOWN, RGDS_ALPHA_PASS_PROVEN };
/* Conservative pass proof: prove redundant threshold tests per immutable input
 * batch. Do not remove flags, create variants or change raster state
 * without separate qualification. Other discard causes
 * remain excluded, and the final coverage test must also pass. */
static inline enum RgdsAlphaPassProof rgds_alpha_pass_proof(uint64_t key,uint32_t f,
    const struct GfxCombineConsts *cc,int depthtest,int preview){
    const uint32_t need=RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD;
    const uint32_t exclude=SHADER_OPT_TEXTURE_EDGE|RGDS_SHADER_OPT_ALPHA_DITHER|
        RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_COPY_ALPHA|RGDS_SHADER_OPT_DECAL_COMPARE|
        RGDS_SHADER_OPT_DEPTH_ONLY|RGDS_SHADER_OPT_KEEP_COLOR;
    if(!RGDS_P2_CC9_SPECIALIZE||!depthtest||preview||
       (f&need)!=need||(f&exclude))return RGDS_ALPHA_PASS_EXCLUDED;
    int first=rgds_constant_alpha_lane(key,0,0,cc);
    unsigned ref=cc->alpha_ref;
    if(f&RGDS_SHADER_OPT_ALPHA_CYCLE0){
        if(first<0||rgds_alpha_below(first,ref))return RGDS_ALPHA_PASS_UNKNOWN;
        if(f&RGDS_SHADER_OPT_COVERAGE32){
            int final=rgds_constant_alpha_lane(key,1,first,cc);
            if(final<0||rgds_alpha_below(final,32))return RGDS_ALPHA_PASS_UNKNOWN;
        }
    }else{
        if((f&RGDS_SHADER_OPT_COVERAGE32)&&ref<32)ref=32;
        int final=rgds_constant_alpha_lane(key,1,first,cc);
        if(final<0||rgds_alpha_below(final,ref))return RGDS_ALPHA_PASS_UNKNOWN;
    }
    return RGDS_ALPHA_PASS_PROVEN;
}
#endif
