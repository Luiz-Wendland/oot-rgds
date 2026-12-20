#!/usr/bin/env python3
"""Compile actual patched donor fog and clip functions, with synthetic geometry."""
from pathlib import Path
import subprocess
import sys
import tempfile

s = (Path(sys.argv[1]) / "port/src/gfx/gfx_pc.c").read_text()
def function(sig):
    start = s.index(sig)
    end = s.index("\n}\n", start)
    return s[start:end+3]

assert s.count("d->color.a = native_fog_factor(z, w, rsp.fog_mul, rsp.fog_offset);") == 1
assert s.count("poly[i].c[3] = native_fog_factor(") == 1
code = r'''
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define PORT_RGDS_NATIVE 1
#define F3DEX_GBI_2
#define _LANGUAGE_C
#include "native_platform_abi.h"
#include "ultra64/gbi.h"
#include "rgds_clip.h"
static struct {uint32_t other_mode_h,other_mode_l;} rdp;
static int sRecSrcN=3;
static uint16_t sRecTriSrc[3]={0,1,2};
static float sNativeSrcClip[3][2][4];
#define PROF_SET(x) ((void)0)
#define SUBDIV_FLAT_RANGE (2.5f / 255.0f)
typedef struct {float x,y,z,w,uv[2][2],c[4],s;} PVtx;
static struct {unsigned geometry_mode,clip_ratio;int16_t fog_mul,fog_offset;} rsp;
static int sNativeRecording,sRecTriOk;
static PVtx emitted[64];
static unsigned count;
static void gfx_pack_tri(const PVtx* t[3],bool zf){
    (void)zf;assert(count+3<=64);
    for(int i=0;i<3;i++)emitted[count++]=*t[i];
}
static bool sub_edge_splits(const PVtx* a,const PVtx* b,int level){
    (void)a;(void)b;(void)level;return false;
}
static void gfx_subdiv_tri(const PVtx* a,const PVtx* b,const PVtx* c,
                           const uint8_t* levels,int depth,bool zf){
    (void)levels;(void)depth;
    const PVtx* t[]={a,b,c};gfx_pack_tri(t,zf);
}
static void gfx_subdiv_outline(const PVtx* a,const PVtx* b,const PVtx* c,bool zf){
    const PVtx* t[]={a,b,c};gfx_pack_tri(t,zf);
}
'''
for signature in ("static bool pvtx_before(",
                  "static void pvtx_lerp_clip(", "static void pvtx_clamp_near(",
                  "static bool native_replay_flat_cloud_clip(",
                  "static void gfx_emit_tri_one(const PVtx* a, const PVtx* b, const PVtx* c, bool zf) {"):
    code += function(signature) + "\n"
code += r'''
/* Miyoo 2a7f3799 gfx_rsp.c vertex load and project(). */
static float reference(float z,float w,int m,int o){
    if(w<=1e-6f)return 255;
    return fminf(255,fmaxf(0,z/w*m+o));
}
static void same(float a,float b){assert(fabsf(a-b)<.0002f);}
static PVtx vertex(float x,float y,float z,float w,float alpha){
    return (PVtx){.x=x,.y=y,.z=z,.w=w,.c={.2f,.4f,.6f,alpha}};
}
static void emit(PVtx a,PVtx b,PVtx c){
    count=0;gfx_emit_tri_one(&a,&b,&c,false);assert(count%3==0);
}
int main(void){
    PVtx cloud[]={vertex(0,0,0,1,1),vertex(1,0,0,1,1),vertex(0,1,0,1,1)};
    const PVtx* tri[]={cloud,cloud+1,cloud+2};
    rsp.geometry_mode=G_ZBUFFER;
    rdp.other_mode_h=G_CYC_1CYCLE|G_TP_PERSP;
    rdp.other_mode_l=G_RM_ZB_CLD_SURF|G_RM_ZB_CLD_SURF2;
    for(int i=0;i<3;i++)for(int j=0;j<2;j++)sNativeSrcClip[i][j][3]=1;
    assert(native_replay_flat_cloud_clip(tri,1));
    sNativeSrcClip[2][1][2]=NAN;
    assert(!native_replay_flat_cloud_clip(tri,1));
    sNativeSrcClip[2][1][2]=0;
    sRecTriSrc[1]=UINT16_MAX;
    assert(!native_replay_flat_cloud_clip(tri,1));
    sRecTriSrc[1]=1;
    cloud[1].c[3]=0;
    assert(!native_replay_flat_cloud_clip(tri,1));
    cloud[1].c[3]=1;
    cloud[2].y=0;
    assert(!native_replay_flat_cloud_clip(tri,1));
    for(int m=-300;m<=300;m+=37)
      for(int o=-300;o<=500;o+=31)
        for(int i=-20;i<=20;i++)
          for(int j=-20;j<=20;j++)
              same(native_fog_factor(i*.125f,j*.125f,m,o),
                   reference(i*.125f,j*.125f,m,o));
    same(native_fog_factor(-1,-.5f,100,200),255);
    same(native_fog_factor(0,0,100,200),255);
    rsp.geometry_mode=G_FOG;rsp.clip_ratio=2;rsp.fog_mul=100;rsp.fog_offset=200;
    PVtx a=vertex(0,0,0,2,200.f/255.f);
    PVtx b=vertex(4,0,1,1,1);
    PVtx c=vertex(0,1,-4,2,0);
    for(int reverse=0;reverse<2;reverse++){
        if(reverse)emit(c,b,a);else emit(a,b,c);
        assert(count==6);
        int edge=0,near=0;
        for(unsigned i=0;i<count;i++){
            PVtx p=emitted[i];assert(p.w>0&&p.x<=2*p.w+.0001f);
            same(p.c[0],.2f);same(p.c[1],.4f);same(p.c[2],.6f);
            if(fabsf(p.x-2*p.w)<.0001f&&fabsf(p.y)<.0001f){
                same(p.c[3],250.f/255.f);edge++;
            }
            if(fabsf(p.y-1)<.0001f){
                same(p.z,-p.w);same(p.c[3],0);near++;
            }
        }
        assert(edge&&near);
    }
    rsp.fog_offset=73;
    a=vertex(-.6f,-.6f,0,1,73.f/255.f);
    b=vertex(.6f,-.6f,0,1,73.f/255.f);
    c=vertex(0,.5f,0,-.5f,1);
    emit(a,b,c);assert(count>=3);
    for(unsigned i=0;i<count;i++){
        assert(emitted[i].w>=.00099f);
        same(emitted[i].c[3],73.f/255.f);
    }
    c=vertex(0,.6f,0,1,.7f);
    emit(a,b,c);assert(count==3);same(emitted[2].c[3],.7f);
    rsp.geometry_mode=0;
    a=vertex(0,0,0,2,.2f);b=vertex(4,0,1,1,.8f);c=vertex(0,1,-4,2,.4f);
    emit(a,b,c);assert(count==6);
    int edge=0;
    for(unsigned i=0;i<count;i++)
        if(fabsf(emitted[i].x-2*emitted[i].w)<.0001f&&fabsf(emitted[i].y)<.0001f){
            same(emitted[i].c[3],.6f);edge++;
        }
    assert(edge);
    rsp.geometry_mode=G_FOG;sNativeRecording=sRecTriOk=1;
    a=vertex(3,0,0,1,.1f);b=vertex(4,.1f,0,1,.2f);c=vertex(3,.5f,0,1,.3f);
    emit(a,b,c);assert(count==3);same(emitted[0].c[3],.1f);
    puts("PASS: Miyoo fog reference, guard-band and eye clipping, NoN order, reverse edge and non-fog alpha");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix="rgds-p1-fog-") as tmp:
    p=Path(tmp)
    (p/"fixture.c").write_text(code)
    subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra","-Werror",
                    "-I"+str(Path(__file__).resolve().parents[1]/"port"),
                    "-idirafter",str(Path(sys.argv[1])/"include"),
                    "-fsanitize=undefined","-fno-sanitize-recover=undefined",
                    str(p/"fixture.c"),"-lm","-o",str(p/"fixture")],check=True)
    subprocess.run([str(p/"fixture")],check=True)
