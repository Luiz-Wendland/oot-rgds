#ifndef RGDS_ALPHA_PASS_LAB_H
#define RGDS_ALPHA_PASS_LAB_H
#include "rgds_alpha_proof.h"

/* Laboratory only. Not used by production renderer dispatch. Callers
 * must supply the constants that will actually be installed for this
 * draw, not those of a previous batch. An accepted proof removes only
 * the three linked compare bits. ALPHA, CVG_ONE, blend factors, fog,
 * combiner key and all texture flags remain identical. The explicit
 * base-LOD gate avoids moving an implicit derivative across a test.
 * Do not promote before physical census and bounded cache policy. */
static inline int rgds_alpha_pass_lab_flags(uint64_t key,uint32_t flags,
    const struct GfxCombineConsts *cc,int depthtest,int preview,uint32_t *out){
    if(!out||!RGDS_P2_EXPLICIT_LOD||
       (flags&(RGDS_SHADER_OPT_PROBE_FLAT_RGB|RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED))||
       rgds_alpha_pass_proof(key,flags,cc,depthtest,preview)!=RGDS_ALPHA_PASS_PROVEN)return 0;
    *out=flags&~(RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_COVERAGE32);
    return 1;
}
#endif
