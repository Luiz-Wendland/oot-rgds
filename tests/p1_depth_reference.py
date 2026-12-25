#!/usr/bin/env python3
"""Verify the native RG DS depth conversion against the pinned Miyoo math.

No ROM, assets, GPU driver assumptions or game execution. Only the CPU
conversion and exact coordinate/read contract are tested here.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

donor = Path(sys.argv[1]).resolve()
source = Path(__file__).resolve().parents[1] / "port/native_depth.c"
assert source.is_file()
fixture = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#define PORT_RGDS_NATIVE 1
/* Include the production TU, so even its static encoder is under test. */
#include "native_depth.c"

static uint32_t pixels[320*240];
static int requests, gets, width=320,height=240,valid=1;
void Port3ds_RequestDepth(void){requests++;}
const uint32_t* Port3ds_GetDepth(int* w,int* h){
    gets++;
    *w=width;*h=height;
    return valid?pixels:NULL;
}

/* Reference: cacuracaptors/oot-miyoomini @ 2a7f3799,
 * port/gfx/gfx_priv.h, gx_zcomp/gx_zdecomp.
 * Explicit all-ones case avoids __builtin_clz(0) undefined behavior.
 * Miyoo returns Z14; OoT's memory representation stores it in bits 15:2. */
static uint32_t ref_comp(uint32_t z){
    uint32_t v=~(z<<14);
    uint32_t e=v?(uint32_t)__builtin_clz(v):7u;
    if(e>7)e=7;
    return (e<<11)|((z>>(e<6?6-e:0))&0x7ffu);
}
static uint32_t ref_decomp(uint32_t c){
    static const uint32_t add[8]={0,0x20000,0x30000,0x38000,
        0x3c000,0x3e000,0x3f000,0x3f800};
    static const uint8_t sh[8]={6,5,4,3,2,1,0,0};
    unsigned e=(c>>11)&7u;
    return add[e]+((c&0x7ffu)<<sh[e]);
}
static uint16_t ref_read(uint32_t d){
    d&=0xffffffu;
    if(d==0xffffffu)return 0xfffcu;
    /* Keep donor's measured +1 screen-z-unit glow calibration and
     * integer quantization. Its applicability to GLES is not proven. */
    uint32_t z=(uint32_t)(((d*0x7fc0ull)/0xffffffu+1u)<<3);
    return (uint16_t)(ref_comp(z)<<2);
}
int main(void){
    uint32_t prev=0;
    for(uint32_t z=0;z<=0x3ffffu;z++){
        uint32_t packed=encode_n64_z(z);
        uint32_t c=ref_comp(z);
        assert(packed==(c<<2));
        assert(c>=prev);
        assert(ref_decomp(c)<=z);
        prev=c;
    }
    for(uint32_t c=0;c<=0x3fffu;c++)
        assert(encode_n64_z(ref_decomp(c))==(c<<2));
    /* Opposite corners and an interior pixel distinguish rotation,
     * pillarbox offsets and top-down vs bottom-up sampling. */
    pixels[239*320]=0x100001;
    pixels[319]=0x900003;
    pixels[(239-123)*320+45]=0x765432;
    assert(PortZBuf_Read(0,0)==ref_read(0x100001));
    assert(PortZBuf_Read(319,239)==ref_read(0x900003));
    assert(PortZBuf_Read(45,123)==ref_read(0x765432));
    assert(requests==3&&gets==3);
    assert(PortZBuf_Read(-1,0)==0xfffcu);
    assert(PortZBuf_Read(320,0)==0xfffcu);
    assert(PortZBuf_Read(0,-1)==0xfffcu);
    assert(PortZBuf_Read(0,240)==0xfffcu);
    assert(requests==3&&gets==3);
    width=400;assert(PortZBuf_Read(0,0)==0xfffcu);width=320;
    height=480;assert(PortZBuf_Read(0,0)==0xfffcu);height=240;
    valid=0;assert(PortZBuf_Read(0,0)==0xfffcu);valid=1;
    for(uint32_t d=0;d<0xffffffu;d+=97){
        pixels[239*320]=d;
        assert(PortZBuf_Read(0,0)==ref_read(d));
    }
    pixels[239*320]=0xffffffu;
    assert(PortZBuf_Read(0,0)==0xfffcu);
    pixels[239*320]=0xabfffffeu;
    assert(PortZBuf_Read(0,0)==ref_read(0xfffffeu));
    puts("PASS: all 262144 Z18 codes, all 16384 packed Z14 codes, D24 mapping samples and native coordinates");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-p1-depth-") as tmp:
    path = Path(tmp)
    (path / "fixture.c").write_text(fixture)
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=undefined", "-fno-sanitize-recover=undefined",
                    "-I", str(source.parent), str(path / "fixture.c"),
                    "-o", str(path / "fixture")], check=True)
    subprocess.run([str(path / "fixture")], check=True)
