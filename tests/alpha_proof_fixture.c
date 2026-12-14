#include "rgds_alpha_pass_lab.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint64_t src(unsigned c,unsigned ch,unsigned s,unsigned v){return (uint64_t)v<<(32*c+16*ch+4*s);}
static uint64_t alpha(unsigned first,unsigned last){return src(0,1,3,first)|src(1,1,3,last);}
int main(void){
    const uint32_t base=RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|RGDS_SHADER_OPT_ALPHA_THRESHOLD;
    const uint32_t remove=RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_COVERAGE32;
    struct GfxCombineConsts cc={0};
    unsigned long cases=0,accepted=0;
    /* Independent byte oracle: first=prim, final=env. Every primitive
     * alpha and threshold value, plus a varied final byte. Four
     * combinations of first/final threshold and coverage. */
    const uint64_t key=alpha(CCS_PRIMA,CCS_ENVA);
    for(unsigned a=0;a<256;a++)for(unsigned ref=0;ref<256;ref++){
        unsigned final=(a*37u+ref*73u)&255u;
        cc.prim[3]=a;cc.env[3]=final;cc.alpha_ref=ref;
        for(unsigned mode=0;mode<4;mode++){
            int cycle0=mode&1,coverage=mode&2;
            uint32_t f=base|(cycle0?RGDS_SHADER_OPT_ALPHA_CYCLE0:0)|(coverage?RGDS_SHADER_OPT_COVERAGE32:0);
            int pass=(cycle0?a:final)>=ref&&(!coverage||final>=32);
            uint32_t variant=UINT32_MAX;
            assert(rgds_alpha_proven_reject(key,f,&cc)==!pass);
            assert(rgds_alpha_pass_proof(key,f,&cc,1,0)==(pass?RGDS_ALPHA_PASS_PROVEN:RGDS_ALPHA_PASS_UNKNOWN));
            assert(rgds_alpha_pass_lab_flags(key,f,&cc,1,0,&variant)==pass);
            assert(variant==(pass?(f&~remove):UINT32_MAX));
            accepted+=pass;cases++;
        }
    }
    /* Direct D values across aliases, including ONE=256 before clamp.
     * Initial COMBINED is zero. A known first-cycle alpha may flow
     * to cycle 1, but a nonconstant texture/shade never proves a pass. */
    const unsigned inputs[]={CCS_0,CCS_1,CCS_PRIM,CCS_PRIMA,CCS_ENV,CCS_ENVA,
        CCS_LODF,CCS_PRIMLODF,CCS_COMB,CCS_COMBA,CCS_TEX0,CCS_TEX1A,CCS_SHADEA};
    cc.prim[3]=23;cc.env[3]=181;cc.lod_frac=57;cc.prim_lod_frac=92;
    const int bytes[]={0,255,23,23,181,181,57,92,0,0,-1,-1,-1};
    for(unsigned i=0;i<sizeof inputs/sizeof inputs[0];i++)for(unsigned r=0;r<256;r++){
        cc.alpha_ref=r;uint64_t k=alpha(inputs[i],CCS_COMBA);
        int pass=bytes[i]>=0&&bytes[i]>=(int)r,fail=bytes[i]>=0&&bytes[i]<(int)r;
        assert(rgds_alpha_proven_reject(k,base,&cc)==fail);
        assert((rgds_alpha_pass_proof(k,base,&cc,1,0)==RGDS_ALPHA_PASS_PROVEN)==pass);
        cases++;
    }
    cc.prim[3]=128;cc.env[3]=31;cc.alpha_ref=128;
    uint32_t f=base|RGDS_SHADER_OPT_ALPHA_CYCLE0;
    uint32_t variant=0;
    assert(rgds_alpha_pass_lab_flags(alpha(CCS_PRIMA,CCS_TEX0A),f,&cc,1,0,&variant));
    assert(!rgds_alpha_pass_lab_flags(alpha(CCS_PRIMA,CCS_TEX0A),f|RGDS_SHADER_OPT_COVERAGE32,&cc,1,0,&variant));
    assert(!rgds_alpha_pass_lab_flags(key,f|RGDS_SHADER_OPT_COVERAGE32,&cc,1,0,&variant));
    const uint32_t excluded[]={SHADER_OPT_TEXTURE_EDGE,RGDS_SHADER_OPT_ALPHA_DITHER,RGDS_SHADER_OPT_ALPHA_PATTERN,
        RGDS_SHADER_OPT_COPY_ALPHA,RGDS_SHADER_OPT_DECAL_COMPARE,RGDS_SHADER_OPT_DEPTH_ONLY,RGDS_SHADER_OPT_KEEP_COLOR};
    for(unsigned i=0;i<sizeof excluded/sizeof excluded[0];i++){
        assert(rgds_alpha_pass_proof(key,f|excluded[i],&cc,1,0)==RGDS_ALPHA_PASS_EXCLUDED);
        assert(!rgds_alpha_pass_lab_flags(key,f|excluded[i],&cc,1,0,&variant));
    }
    assert(!rgds_alpha_pass_lab_flags(key,f,&cc,0,0,&variant));
    assert(!rgds_alpha_pass_lab_flags(key,f,&cc,1,1,&variant));
    assert(!rgds_alpha_pass_lab_flags(key,f,&cc,1,0,NULL));
    /* Runtime COMBINED=0 is deliberately not accepted as a proof of
     * source collapse; an initial COMBINED multiplier and identical
     * operands are emitted as D and are safe. */
    cc.prim[3]=128;cc.alpha_ref=128;
    uint64_t k=alpha(CCS_PRIMA,CCS_COMBA)|src(0,1,0,CCS_SHADEA)|src(0,1,2,CCS_COMBA);
    assert(rgds_alpha_pass_lab_flags(k,base,&cc,1,0,&variant));
    k=alpha(CCS_PRIMA,CCS_COMBA)|src(0,1,0,CCS_SHADEA)|src(0,1,1,CCS_SHADEA)|src(0,1,2,CCS_ENVA);
    assert(rgds_alpha_pass_lab_flags(k,base,&cc,1,0,&variant));
    k=alpha(CCS_0,CCS_PRIMA)|src(1,1,0,CCS_SHADEA)|src(1,1,2,CCS_COMBA);
    assert(!rgds_alpha_pass_lab_flags(k,base,&cc,1,0,&variant));
    printf("PASS: %lu independent alpha proof cases (%lu threshold-matrix passes), coverage, unknown and excluded sources\n",cases,accepted);
    return 0;
}
