/* Phase-2 offline prototype: memoization of the real rgds_material_plan/
 * rgds_material_flags from repo-exp/port/rgds_material.h. Demonstrates parity
 * for the pure function over representative RDP states. No timing claim. */
#include "gfx_rgds_gles.h"
#include "rgds_material.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>

struct Key { uint32_t high,low; uint8_t z_upd,rgba16,valid; };
static struct Key mk;
static struct RgdsMaterial mv;
struct Memo { uint32_t high,low; uint8_t z,rgba16,valid; struct RgdsMaterial m; };
#define MEMO_N 8
static struct Memo memo[MEMO_N];
__attribute__((noinline)) static struct RgdsMaterial memo_plan(struct RgdsBlendCache *bc,
        uint32_t high,uint32_t low,int z_upd,int rgba16){
    struct Memo *e=&memo[(high*31u+low*17u+z_upd+rgba16)&(MEMO_N-1)];
    if(e->valid&&e->high==high&&e->low==low&&e->z==(uint8_t)z_upd&&e->rgba16==(uint8_t)rgba16)return e->m;
    bool two_cycle=(high&(3u<<G_MDSFT_CYCLETYPE))==G_CYC_2CYCLE;
    bool blend=(((low&(3u<<20))==(G_BL_CLR_MEM<<20))&&((low&(3u<<16))==(G_BL_1MA<<16)))||
               (((low&(3u<<22))==(G_BL_CLR_MEM<<22))&&((low&(3u<<18))==(G_BL_1MA<<18)));
    bool use_fog=(low>>30)==G_BL_CLR_FOG;
    bool texture_edge=(low&CVG_X_ALPHA)==CVG_X_ALPHA;
    bool alpha_threshold=(low&(3u<<G_MDSFT_ALPHACOMPARE))==G_AC_THRESHOLD;
    struct RgdsMaterial m=rgds_material_plan(bc,high,low,two_cycle,blend,use_fog,texture_edge,alpha_threshold,z_upd,rgba16);
    e->high=high;e->low=low;e->z=(uint8_t)z_upd;e->rgba16=(uint8_t)rgba16;e->m=m;e->valid=1;
    return m;
}
static uint32_t rnd_s=0x12345;static uint32_t rnd(void){rnd_s=rnd_s*1664525u+1013904223u;return rnd_s;}
int main(void){
    static const uint32_t hs[]={0,0x00010000u,0x00020000u,0x00030000u,G_CYC_2CYCLE,0x00200000u,
        0x00080000u,0x00400000u,0x00100000u,0x00040000u,0x00270000u,G_CYC_1CYCLE|0x00010000u,0x00020000u|0x00100000u,0x00030000u|0x00200000u};
    static const uint32_t ls[]={0,0x00008000u,0x00004000u,G_BL_CLR_MEM<<20|G_BL_1MA<<16,
        G_BL_CLR_MEM<<22|G_BL_1MA<<18,0xC0000000u,0x00C00000u,0x00000500u,0x00008200u,0x0000C000u,0x80000000u,0x00008800u,0x0000C400u};
    struct RgdsBlendCache bc={.key=~0u};
    int bad=0; long plan_calls=0;
    for(int t=0;t<200000;t++){
        uint32_t high=(t<8)?hs[t%14]:hs[rnd()%14]|(rnd()&0x00ffffffu);
        uint32_t low=(t<8)?ls[t%13]:ls[rnd()%13]|(rnd()&0x0fffffff);
        int z=rnd()&1, rgba=(rnd()&1);
        if(t%50==0){high=hs[rnd()%14];low=ls[rnd()%13];} /* runs of constant state */
        bool two=(high&(3u<<G_MDSFT_CYCLETYPE))==G_CYC_2CYCLE;
        bool blend=(((low&(3u<<20))==(G_BL_CLR_MEM<<20))&&((low&(3u<<16))==(G_BL_1MA<<16)))||
                   (((low&(3u<<22))==(G_BL_CLR_MEM<<22))&&((low&(3u<<18))==(G_BL_1MA<<18)));
        bool use_fog=(low>>30)==G_BL_CLR_FOG;
        bool edge=(low&CVG_X_ALPHA)==CVG_X_ALPHA;
        bool ath=(low&(3u<<G_MDSFT_ALPHACOMPARE))==G_AC_THRESHOLD;
        struct RgdsMaterial a=rgds_material_plan(&bc,high,low,two,blend,use_fog,edge,ath,z,rgba);
        struct RgdsMaterial b=memo_plan(&bc,high,low,z,rgba);
        if(memcmp(&a,&b,sizeof a)){bad++;if(bad<3)printf("mismatch t=%d\n",t);}
        uint32_t usage=(rnd()&3)<<0;
        uint32_t fa=rgds_material_flags(a,usage,high,low,rgba);
        uint32_t fb=rgds_material_flags(b,usage,high,low,rgba);
        if(fa!=fb)bad++;
        plan_calls++;
    }
    printf("material memo parity %s (200000 states, %ld calls)\n",bad?"FAIL":"PASS",plan_calls);
    return bad!=0;
}
