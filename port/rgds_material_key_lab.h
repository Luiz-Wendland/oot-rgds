#ifndef RGDS_MATERIAL_KEY_LAB_H
#define RGDS_MATERIAL_KEY_LAB_H
#include "rgds_cc9_analysis.h"

/* Lab-only source identity candidate, not the donor/material cache key.
 * All 32 flag bits are kept by the caller. Normalize A/B/C only where
 * the actual specialized emitter emits D alone. Preserve D, both lane
 * ranges, live sources, cycle boundaries and late texture decisions.
 * Non-CC9 and the reference emitter are unchanged. */
static inline uint64_t rgds_material_source_key(uint64_t key,uint32_t flags){
    if(!RGDS_P2_CC9_SPECIALIZE||!(flags&RGDS_SHADER_OPT_CC9))return key;
    uint64_t result=key;
    struct Cc9Range prev[2]={{0,0},{0,0}};
    for(int cycle=0;cycle<2;cycle++){
        struct Cc9Range next[2];
        for(int ch=0;ch<2;ch++){
            unsigned a=CC_SRC(key,cycle,ch,0),b=CC_SRC(key,cycle,ch,1),c=CC_SRC(key,cycle,ch,2);
            struct Cc9Range cr=cc9_range(c,ch,1,prev);
            if(cc9_product_elided(a,b,cr)){
                unsigned shift=(unsigned)(cycle*32+ch*16);
                result&=~(UINT64_C(0xfff)<<shift);
            }
            next[ch]=cc9_cycle_range(key,cycle,ch,prev);
        }
        prev[0]=next[0];prev[1]=next[1];
    }
    return result;
}
#endif
