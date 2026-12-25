#include "rgds_material_key_lab.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static unsigned changed,checked;
static uint64_t word(uint64_t *s){*s^=*s<<13;*s^=*s>>7;*s^=*s<<17;return *s;}
static uint64_t compare(uint64_t key,uint32_t flags,char *before,size_t cap){
    char after[8192];
    uint64_t normalized=rgds_material_source_key(key,flags);
    assert(rgds_material_source_key(normalized,flags)==normalized);
    assert(!((key^normalized)&UINT64_C(0xf000f000f000f000)));
    if(!RGDS_P2_CC9_SPECIALIZE||!(flags&RGDS_SHADER_OPT_CC9))assert(normalized==key);
    assert(rgds_shader_fragment_source(before,cap,key,flags));
    assert(rgds_shader_fragment_source(after,sizeof after,normalized,flags));
    if(strcmp(before,after)||rgds_shader_late_tex_mask(key,flags)!=rgds_shader_late_tex_mask(normalized,flags)){
        fprintf(stderr,"source mismatch: %016" PRIx64 " %08" PRIx32 " -> %016" PRIx64 "\n",key,flags,normalized);
        assert(0);
    }
    checked++;changed+=normalized!=key;return normalized;
}
/* Read observed identities; emit verified original source bytes as hex
 * so the audit also checks its inventory against this exact generator.
 * No GL context, code generation from input or program cache mutation. */
static int stream(void){
    uint64_t key;uint32_t flags;int rc;char source[8192];
    while((rc=scanf("%" SCNx64 " %" SCNx32,&key,&flags))==2){
        uint64_t normalized=compare(key,flags,source,sizeof source);
        printf("%016" PRIx64 " %08" PRIx32 " %016" PRIx64 " %u ",key,flags,normalized,rgds_shader_late_tex_mask(key,flags));
        for(size_t i=0;source[i];i++)printf("%02x",(unsigned)(unsigned char)source[i]);
        putchar('\n');
    }
    assert(rc==EOF&&!ferror(stdin));
    return ferror(stdout)?1:0;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--stream"))return stream();
    assert(argc==1);
    const uint32_t f=RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|SHADER_OPT_TEX0|SHADER_OPT_TEX1;
    const uint32_t profiles[]={f,f|RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_ALPHA_CYCLE0,
        f|RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_COVERAGE32|RGDS_SHADER_OPT_BLEND_RDP5,
        f|RGDS_SHADER_OPT_RGB555|SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5,
        f|RGDS_SHADER_OPT_DECAL_COMPARE|RGDS_SHADER_OPT_MID_TEXEL|RGDS_SHADER_OPT_AFFINE_UV,
        f|RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_SHADE_PATTERN,
        f|RGDS_SHADER_OPT_DEPTH_ONLY|RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        f|RGDS_SHADER_OPT_COPY_ALPHA|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        f|RGDS_SHADER_OPT_PROBE_FLAT_RGB,f|RGDS_SHADER_OPT_KEEP_COLOR,
        f&~RGDS_SHADER_OPT_CC9,RGDS_SHADER_OPT_CC8_REFERENCE|SHADER_OPT_TEX0};
    uint64_t seed=UINT64_C(0xc09d1206723a541e);
    char source[8192];
    /* Exhaust every A/B/C triple in each of the four lanes, with varying
     * D, other lanes and real emitter profiles; then random whole keys. */
    for(unsigned lane=0;lane<4;lane++)for(unsigned abc=0;abc<4096;abc++){
        uint64_t key=word(&seed);
        unsigned shift=lane*16;
        key=(key&~(UINT64_C(0xfff)<<shift))|((uint64_t)abc<<shift);
        uint32_t flags=profiles[(abc+lane)% (sizeof profiles/sizeof profiles[0])];
        compare(key,flags,source,sizeof source);
    }
    for(unsigned i=0;i<8192;i++){
        uint64_t key=word(&seed);
        uint32_t flags=profiles[i%(sizeof profiles/sizeof profiles[0])];
        compare(key,flags,source,sizeof source);
    }
    /* Cycle 0 starts at zero; a source-proven zero first result also
     * collapses a cycle-1 COMBINED multiplier, in the appropriate lane. */
    uint64_t key=UINT64_C(0x3e210f8700010054);
    (void)compare(key,f,source,sizeof source);
    if(RGDS_P2_CC9_SPECIALIZE){
        assert(changed>0);
        /* RGB cycle-0 D=0, even though ABC was nonzero; cycle-1
         * RGB C=COMB must vanish, but live alpha C must not be lost. */
        uint64_t explicit_key=UINT64_C(0x8e212e2180000000);
        uint64_t result=compare(explicit_key,f,source,sizeof source);
        assert(((result>>32)&0xfffu)==0);
        assert(((result>>48)&0xfffu)==0xe21u);
    }else assert(!changed);
    printf("PASS: %u material source pairs, %u normalized identities, same GLSL bytes/late masks (specialize=%d)\n",checked,changed,RGDS_P2_CC9_SPECIALIZE);
    return 0;
}
