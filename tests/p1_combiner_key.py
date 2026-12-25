#!/usr/bin/env python3
"""Compile the exact patched donor combiner decoder and test raw RDP mux words."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
donor = Path(sys.argv[1])
source = (donor / "port/src/gfx/gfx_pc.c").read_text()
gbi = (donor / "include/ultra64/gbi.h").read_text()
defs = "\n".join(re.findall(r"^#define G_[CA]CMUX_\w+\s+\d+[ \t]*$", gbi, re.M))
assert defs.count("#define") >= 30
start = source.index("static uint64_t gfx_cc_key(")
end = source.index("\n}\n", source.index("static uint32_t gfx_cc_usage(", start)) + 3
code = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gfx_cc.h"
#define PORT_RGDS_NATIVE 1
#include "rgds_cc_key.h"
static struct {uint64_t combine_mode;} rdp;
''' + source[start:end] + r'''
/* Independent packing of the raw G_SETCOMBINE fields. Cycle indices here
 * are the hardware mux sets, not the two internal shader expressions. */
static uint64_t raw(const unsigned m[2][2][4]){
    const unsigned *r0=m[0][0],*a0=m[0][1],*r1=m[1][0],*a1=m[1][1];
    uint32_t w0=r0[0]<<20|r0[2]<<15|a0[0]<<12|a0[2]<<9|r1[0]<<5|r1[2];
    uint32_t w1=r0[1]<<28|r1[1]<<24|a1[0]<<21|a1[2]<<18|r0[3]<<15
        |a0[1]<<12|a0[3]<<9|r1[3]<<6|a1[1]<<3|a1[3];
    return (uint64_t)w0<<32|w1;
}
static uint64_t key(unsigned m[2][2][4],int two,int alpha){
    rdp.combine_mode=raw(m);return gfx_cc_key(two,alpha,false);
}
static void direct(unsigned m[2][2][4],unsigned cycle,unsigned rgb,unsigned alpha){
    unsigned *r=m[cycle][0],*a=m[cycle][1];
    r[0]=r[1]=8;r[2]=31;r[3]=rgb;
    a[0]=a[1]=7;a[2]=7;a[3]=alpha;
}
static void check_sources(uint64_t k,int c,int ch,unsigned a,unsigned b,unsigned mul,unsigned add){
    assert(CC_SRC(k,c,ch,0)==a&&CC_SRC(k,c,ch,1)==b&&
           CC_SRC(k,c,ch,2)==mul&&CC_SRC(k,c,ch,3)==add);
}
int main(void){
    unsigned m[2][2][4]={0};
    /* Deliberately disagreeing mux sets: Miyoo 1-cycle uses cy[1]. */
    direct(m,0,3,3);direct(m,1,5,4);
    uint64_t k=key(m,0,1);
    check_sources(k,0,0,CCS_0,CCS_0,CCS_0,CCS_ENV);
    check_sources(k,0,1,CCS_0,CCS_0,CCS_0,CCS_SHADE);
    check_sources(k,1,0,CCS_0,CCS_0,CCS_0,CCS_COMB);
    /* Preserve the donor's one-cycle TEXEL1 alias (not a new texture policy). */
    direct(m,1,2,2);k=key(m,0,1);
    assert(CC_SRC(k,0,0,3)==CCS_TEX0&&CC_SRC(k,0,1,3)==CCS_TEX0);
    assert((gfx_cc_usage(k)&(SHADER_OPT_TEX0|SHADER_OPT_TEX1))==SHADER_OPT_TEX0);
    /* First cycle is irrelevant even if it requests a different texture. */
    direct(m,0,1,1);direct(m,1,5,6);k=key(m,0,0);
    assert(!(gfx_cc_usage(k)&(SHADER_OPT_TEX0|SHADER_OPT_TEX1)));
    assert(CC_SRC(k,0,0,3)==CCS_ENV);
    /* Previous-pixel COMBINED is not modeled, consistent with Miyoo. */
    direct(m,1,0,0);k=key(m,0,1);
    assert(CC_SRC(k,0,0,3)==CCS_0&&CC_SRC(k,0,1,3)==CCS_0);

    /* c1 RGB = (PRIM-0)*COMBINED_ALPHA+0; c0 alpha is texture alpha.
     * Test both tile sources and both final alpha policies. */
    for(unsigned tile=1;tile<=2;tile++){
        direct(m,0,5,tile);
        direct(m,1,7,4);
        m[1][0][0]=3;m[1][0][1]=8;m[1][0][2]=7;
        unsigned want=tile==1?CCS_TEX0:CCS_TEX1;
        unsigned used=tile==1?SHADER_OPT_TEX0:SHADER_OPT_TEX1;
        for(int alpha=0;alpha<=1;alpha++){
            k=key(m,1,alpha);
            check_sources(k,0,0,CCS_0,CCS_0,CCS_0,CCS_0);
            check_sources(k,0,1,CCS_0,CCS_0,CCS_0,want);
            check_sources(k,1,0,CCS_PRIM,CCS_0,CCS_COMBA,CCS_0);
            assert(CC_SRC(k,1,1,3)==(alpha?CCS_SHADE:CCS_1));
            assert((gfx_cc_usage(k)&(SHADER_OPT_TEX0|SHADER_OPT_TEX1))==used);
            if(!alpha&&tile==1){
                uint64_t expected=(uint64_t)CCS_TEX0<<28|
                    (uint64_t)CCS_PRIM<<32|(uint64_t)CCS_COMBA<<40|
                    (uint64_t)CCS_1<<60;
                assert(k==expected); /* real GLES fixture uses this exact key */
            }
        }
        /* If RGB no longer references alpha, opaque draws prune it. */
        direct(m,1,3,0);k=key(m,1,0);
        assert(!(gfx_cc_usage(k)&(SHADER_OPT_TEX0|SHADER_OPT_TEX1)));
        k=key(m,1,1);assert(CC_SRC(k,0,1,3)==want);
        assert(gfx_cc_usage(k)&used);
    }
    /* Alpha threshold on first cycle must retain its texture even
     * if neither second-cycle RGB nor alpha references COMBINED. */
    direct(m,0,3,1);direct(m,1,3,6);
    rdp.combine_mode=raw(m);
    k=gfx_cc_key(true,true,true);
    assert(CC_SRC(k,0,1,3)==CCS_TEX0);
    assert((gfx_cc_usage(k)&(SHADER_OPT_TEX0|SHADER_OPT_TEX1))==SHADER_OPT_TEX0);
    k=gfx_cc_key(true,true,false);
    assert(CC_SRC(k,0,1,3)==CCS_0);
    assert(!(gfx_cc_usage(k)&(SHADER_OPT_TEX0|SHADER_OPT_TEX1)));
    /* Ordinary RGB dependency, and second-cycle tile rotation unchanged. */
    direct(m,0,4,6);direct(m,1,0,6);k=key(m,1,0);
    assert(CC_SRC(k,0,0,3)==CCS_SHADE&&CC_SRC(k,1,0,3)==CCS_COMB);
    direct(m,1,1,6);k=key(m,1,0);
    assert(CC_SRC(k,1,0,3)==CCS_TEX1);
    direct(m,1,2,6);k=key(m,1,0);
    assert(CC_SRC(k,1,0,3)==CCS_TEX0);
    puts("PASS: raw one-cycle second mux, opaque intermediate alpha, live texture usage and dead dependency pruning");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-p1-combiner-") as tmp:
    p = Path(tmp)
    # Only import donor mux constants into the hosted UBSan fixture.
    (p/"PR").mkdir()
    (p/"PR/gbi.h").write_text(defs + "\n")
    (p/"fixture.c").write_text(code)
    subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
                    "-fsanitize=undefined","-fno-sanitize-recover=undefined",
                    "-I",str(p),"-I",str(root/"port"),"-I",str(root/"contracts"),
                    str(p/"fixture.c"),"-o",str(p/"fixture")],check=True)
    subprocess.run([str(p/"fixture")],check=True)
