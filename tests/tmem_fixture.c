#include "rgds_tmem.h"
#include <assert.h>
#include <stdio.h>

static uintptr_t swizzle;
uintptr_t PortRgds_TextureSwizzle(const void *p) { (void)p; return swizzle; }

int main(void)
{
    struct RgdsTmem state = {0};
    uint16_t palette[256] = {0};
    int hash = 1;
    _Alignas(8) uint8_t source[64];
    uint8_t output[64];
    struct RgdsTmemImportPlan plan;
    for (unsigned i=0; i<sizeof source; ++i) source[i]=(uint8_t)(i+1);
    for (unsigned mask=0; mask<=7; mask=mask ? mask+4 : 3) {
        swizzle=mask;
        for (unsigned size=1; size<=3; ++size) {
            unsigned banks=size==3 ? 2 : 1;
            unsigned row=8*banks;
            for (unsigned base=0; base<512; ++base) {
                rgds_tmem_shadow_tile(&state,palette,&hash,0,base,size,source,8,row,row,4,true);
                struct RgdsTmemView view={.tmem=base,.line_size_bytes=8,.siz=size,.lrt=12,
                    .lrs=4,.pitch=8,.loaded_line=row,.loaded_size=row*4};
                assert(!rgds_tmem_shadow_plan(&state,&view,0,&plan));
                /* A different slot requires materialization even with the same pitch. */
                assert(rgds_tmem_shadow_plan(&state,&view,1,&plan)==row*4);
                assert(state.revision==state.serial);
                rgds_tmem_shadow_gather(&state,output,&plan);
                for (unsigned i=0;i<4*row;++i) assert(output[i]==source[i^mask]);
            }
        }
    }
    swizzle=0;
    rgds_tmem_shadow_block(&state,palette,&hash,0,256,1,0,0,0,source,7);
    assert(palette[0]==0x0102 && hash==0);
    assert(state.words[256]==UINT64_C(0x0007060504030201));
    rgds_tmem_shadow_block(&state,palette,&hash,0,0,1,0,0,0,NULL,8);
    assert(state.cutoff==state.serial);
    rgds_tmem_write_word(&state,palette,&hash,256,0x0403,2,true,++state.serial);
    assert(state.valid[256]==0x30);
    puts("PASS: TMEM wrap, swizzle, rows, split banks, partial writes, palette and invalidation");
}
