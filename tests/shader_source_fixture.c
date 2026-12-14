#include "rgds_shader_source.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

extern const char *baseline_vertex_source(void);
extern int baseline_fragment_source(char *,size_t,uint64_t,uint32_t);
extern unsigned baseline_late_tex_mask(uint64_t,uint32_t);

static uint64_t random_word(uint64_t *s){
    *s^=*s<<13;*s^=*s>>7;*s^=*s<<17;return *s;
}
static unsigned success_count;
static void compare(uint64_t key,uint32_t flags,size_t cap){
    char before[8192],after[8192];
    memset(before,0xa5,sizeof before);memset(after,0xa5,sizeof after);
    int a=baseline_fragment_source(before,cap,key,flags);
    int b=rgds_shader_fragment_source(after,cap,key,flags);
    if(a!=b||memcmp(before,after,sizeof before)!=0||
       baseline_late_tex_mask(key,flags)!=rgds_shader_late_tex_mask(key,flags)){
        fprintf(stderr,"shader source parity mismatch key=%016" PRIx64 " flags=%08" PRIx32 " cap=%zu\n",key,flags,cap);
        assert(0);
    }
    if(a)success_count++;
}
int main(void){
    assert(strcmp(baseline_vertex_source(),rgds_shader_vertex_source)==0);
    uint64_t seed=UINT64_C(0x91dd24fa8ac1347b);
    const uint32_t profiles[]={
        0,SHADER_OPT_TEX0|SHADER_OPT_TEX1,
        RGDS_SHADER_OPT_CC8_REFERENCE|SHADER_OPT_TEX0,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0|SHADER_OPT_TEX1|RGDS_SHADER_OPT_RGB555,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_FOG_PRIM,
        RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_BLEND_RDP5|SHADER_OPT_ALPHA|RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0|SHADER_OPT_TEX1|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        RGDS_SHADER_OPT_DECAL_COMPARE|SHADER_OPT_ALPHA|SHADER_OPT_TEX0,
        RGDS_SHADER_OPT_DEPTH_ONLY,RGDS_SHADER_OPT_PROBE_FLAT_RGB|RGDS_SHADER_OPT_CC9,
        RGDS_SHADER_OPT_DECAL_COMPARE|RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED
    };
    for(unsigned i=0;i<4096;i++){
        uint64_t key=random_word(&seed);
        uint32_t flags=i<2048?profiles[i%(sizeof profiles/sizeof profiles[0])]:
            (uint32_t)(random_word(&seed)&UINT64_C(0x7fffffff));
        compare(key,flags,8192);
        if(!(i%16)){compare(key,flags,1);compare(key,flags,257);}
    }
    assert(success_count>=4096);
    printf("PASS: vertex source, 4096 full fragments, 512 bounded-buffer cases and late-sample masks byte-identical (%u successful emissions)\n",success_count);
    return 0;
}
