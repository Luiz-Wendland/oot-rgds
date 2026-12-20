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
    uint8_t keys[512] = {0};
    for (unsigned i=0; i<sizeof source; ++i) source[i]=(uint8_t)(i+1);
    for (unsigned mask=0; mask<=7; mask=mask ? mask+4 : 3) {
        swizzle=mask;
        struct RgdsTmemView tile = {.line_size_bytes=8,.siz=RGDS_TMEM_32,
            .pitch=8,.loaded_line=12,.loaded_size=24};
        for (unsigned full=12; full<=20; full+=8) {
            memset(output,0xff,sizeof output);
            assert(!rgds_tmem_stage(output,31,source+1,full,&tile));
            assert(output[0]==0xff);
            assert(rgds_tmem_stage(output,32,source+1,full,&tile)==32);
            for (unsigned i=0;i<32;i++)
                assert(output[i]==(i%16<12 ? source[(1+i/16*full+i%16)^mask] : 0));
            assert(output[32]==0xff);
        }
        tile.pitch=0;
        assert(rgds_tmem_stage(output,24,source,12,&tile)==24);
        for (unsigned i=0;i<24;i++) assert(output[i]==source[i^mask]);
        assert(rgds_tmem_decode_fits(32,16,3,32));
        assert(!rgds_tmem_decode_fits(31,16,3,32));
        assert(!rgds_tmem_decode_fits(5,4,0,32));
        assert(!rgds_tmem_decode_fits(4,4,4,32));
        for (unsigned size=1; size<=3; ++size) {
            unsigned banks=size==3 ? 2 : 1;
            unsigned row=8*banks;
            for (unsigned base=0; base<512; ++base) {
                rgds_tmem_shadow_tile(&state,palette,&hash,0,base,size,source,8,row,row,4,true);
                struct RgdsTmemView view={.tmem=base,.line_size_bytes=8,.siz=size,.lrt=12,
                    .lrs=4,.pitch=8,.loaded_line=row,.loaded_size=row*4};
                assert(!rgds_tmem_shadow_plan(&state,&view,0,&plan));
                struct RgdsTmemImport direct = rgds_tmem_import(&state,&view,0,source,row+8,keys);
                assert(direct.key==source && direct.stride==row+8 && direct.row==row);
                assert(!direct.shadow && direct.bytes==4*row && !state.revision);
                /* A different slot requires materialization even with the same pitch. */
                assert(rgds_tmem_shadow_plan(&state,&view,1,&plan)==row*4);
                assert(state.revision==state.serial);
                rgds_tmem_shadow_gather(&state,output,&plan);
                for (unsigned i=0;i<4*row;++i) assert(output[i]==source[i^mask]);
                struct RgdsTmemImport snapshot = rgds_tmem_import(&state,&view,1,NULL,0,keys);
                assert(snapshot.key==keys+base && snapshot.row==8 && snapshot.stride==8);
                assert(snapshot.shadow==4*row && snapshot.bytes==snapshot.shadow);
                uint8_t copy[64]={0};
                assert(!rgds_tmem_materialize(&state,&view,&snapshot,copy,4*row-1,true));
                assert(!copy[0]);
                assert(rgds_tmem_materialize(&state,&view,&snapshot,copy,sizeof copy,true)==4*row);
                assert(!memcmp(copy,output,4*row));
                copy[0]=0;
                assert(rgds_tmem_materialize(&state,&view,&snapshot,copy,sizeof copy,false)==4*row);
                assert(!copy[0]); /* the eager path must not gather twice */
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
    {
        struct RgdsTmem t = {0};
        uint16_t pal[256] = {0};
        int hv = 1;
        pal[0] = 0x12AB; pal[1] = 0xCDEF; pal[2] = 0x7FFF;
        t.words[256] = UINT64_C(0xdeadbeefdeadbeef);
        rgds_tmem_load_tlut_upper(&t, pal, &hv, 256, 0, 3);
        assert(t.serial == 1 && t.words[256] == UINT64_C(0xAB12AB12AB12AB12));
        assert(t.words[257] == UINT64_C(0xEFCDEFCDEFCDEFCD));
        assert(t.words[258] == UINT64_C(0xFF7FFF7FFF7FFF7F));
        assert(t.valid[256] == 255 && t.owner[256] == 1);
        assert(!hv);
        /* A later non-CI texture write can update one byte of the entry. */
        hv = 1;
        rgds_tmem_write_word(&t, pal, &hv, 256, UINT64_C(0), 1, false, 2);
        assert(pal[0] == 0x00AB && !hv);
        /* Nonstandard origins/wrap keep legacy path but invalidate proofs. */
        uint64_t serial = t.serial;
        rgds_tmem_load_tlut_upper(&t, pal, &hv, 256, 0xFE, 3);
        assert(t.cutoff == t.serial && t.serial == serial + 1);
        rgds_tmem_load_tlut_upper(&t, pal, &hv, 0, 0, 3);
        assert(t.cutoff == t.serial && t.serial == serial + 2);
    }
    puts("PASS: TMEM wrap, swizzle, rows, split banks, partial writes, palette and invalidation");
}
