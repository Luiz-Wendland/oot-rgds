#include "rgds_shader_source.h"
#include "rgds_cc9_analysis.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

/* Host-only exact emitter fixtures. No GL context or game assets.
 * The reference profile (exact=0) must stay byte-identical; opt-in bits
 * only remove the two mathematically redundant clamps under explicit
 * premises. NaN/Inf inputs from cw<=0 remain outside the finite byte
 * domain; tests/shader_exact_gl_fixture.c exercises w=0 separately. */
#if RGDS_P2_CC9_SPECIALIZE
static uint64_t rnd64(uint64_t *s){*s^=*s<<13;*s^=*s>>7;*s^=*s<<17;return *s;}
#endif

static int emit(char *b,size_t cap,uint64_t key,uint32_t flags,unsigned exact){
    return rgds_shader_fragment_source_ex(b,cap,key,flags,exact);
}
static int has(const char *src,const char *needle){return strstr(src,needle)!=NULL;}
static void emit_ok(char *b,size_t cap,uint64_t key,uint32_t flags,unsigned exact){
    assert(emit(b,cap,key,flags,exact));
    assert(strlen(b)<cap);
}
#if RGDS_P2_CC9_SPECIALIZE
static void ranges(uint64_t key,struct Cc9Range prev[2]){
    const struct Cc9Range zero[2]={{0,0},{0,0}};
    struct Cc9Range p0[2]={cc9_cycle_range(key,0,0,zero),cc9_cycle_range(key,0,1,zero)};
    prev[0]=cc9_cycle_range(key,1,0,p0);
    prev[1]=cc9_cycle_range(key,1,1,p0);
}
#endif

/* Observed fixture identities from Phase 2 (synthetic keys). */
#define KEY_A UINT64_C(0xe000e00010002000)
#define FLAGS_A UINT32_C(0x000a0008)
#define KEY_B UINT64_C(0xe000e00080002b23)
#define FLAGS_B UINT32_C(0x00da0019)
#define FINAL_KEY UINT64_C(0xe000e00080008000)
#define FINAL_FLAGS UINT32_C(0x00120001)
#define SHADE_FINAL_KEY UINT64_C(0x6066606660666066)

static void test_reference_profile(void){
    char plain[8192],ex[8192];
    const uint32_t flags[]={
        0,FLAGS_A,FLAGS_B,FINAL_FLAGS,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0|SHADER_OPT_TEX1|RGDS_SHADER_OPT_RGB555,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_FOG_PRIM,
        RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_BLEND_RDP5|SHADER_OPT_ALPHA|RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0|SHADER_OPT_TEX1|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        RGDS_SHADER_OPT_CC8_REFERENCE|SHADER_OPT_TEX0
    };
    const uint64_t keys[]={KEY_A,KEY_B,FINAL_KEY,SHADE_FINAL_KEY,0};
    for(unsigned i=0;i<sizeof keys/sizeof keys[0];i++)
        for(unsigned j=0;j<sizeof flags/sizeof flags[0];j++){
            assert(rgds_shader_fragment_source(plain,sizeof plain,keys[i],flags[j]));
            emit_ok(ex,sizeof ex,keys[i],flags[j],0);
            assert(!strcmp(plain,ex));
            assert(rgds_shader_late_tex_mask(keys[i],flags[j])==
                   rgds_shader_late_tex_mask(keys[i],flags[j]));
        }
    /* Bounded-buffer failure behavior is profile-independent. */
    assert(!emit(plain,1,KEY_A,FLAGS_A,0));
    assert(!emit(ex,1,KEY_A,FLAGS_A,RGDS_SHADER_EXACT_ALL));
}

static void test_point_clamp(void){
    char base[8192],point[8192],fin[8192],all[8192];
    emit_ok(base,sizeof base,KEY_A,FLAGS_A,0);
    assert(has(base,"if(filt==0)return floor(clamp(fetch_n64(t,uv),0.0,1.0)*255.0+0.5);"));
    emit_ok(point,sizeof point,KEY_A,FLAGS_A,RGDS_SHADER_EXACT_POINT_CLAMP);
    emit_ok(fin,sizeof fin,KEY_A,FLAGS_A,RGDS_SHADER_EXACT_FINAL_CLAMP);
    emit_ok(all,sizeof all,KEY_A,FLAGS_A,RGDS_SHADER_EXACT_ALL);
#if RGDS_P2_CC9_SPECIALIZE && RGDS_P2_BYTE_TEXTURES
    /* Premise: CC9 byte path with a declared live sampler, all uploads
     * GL_RGBA8 normalized and tile samplers NEAREST/LOD 0. */
    assert(has(base,"clamp(fetch_n64(t,uv)"));
    assert(!has(point,"clamp(fetch_n64(t,uv)"));
    assert(has(point,"if(filt==0)return floor(fetch_n64(t,uv)*255.0+0.5);"));
    assert(has(fin,"if(filt==0)return floor(clamp(fetch_n64(t,uv),0.0,1.0)*255.0+0.5);"));
    assert(!has(all,"clamp(fetch_n64(t,uv)"));
    /* The filtered/strip/mid path is untouched. */
    assert(has(point,"sample_n64_filtered_bytes(t,uv,mid)"));
    assert(has(point,"c+floor((w.x*(x-c)+w.y*(y-c)+16.0)*(1.0/32.0))"));
    /* Two-sampler shader: the shared function is emitted once and both
     * call sites use it; only the point clamp disappears. */
    emit_ok(base,sizeof base,KEY_B,FLAGS_B,0);
    emit_ok(point,sizeof point,KEY_B,FLAGS_B,RGDS_SHADER_EXACT_POINT_CLAMP);
    assert(has(base,"clamp(fetch_n64(t,uv)"));
    assert(!has(point,"clamp(fetch_n64(t,uv)"));
    assert(has(point,"vec4 b0=sample_n64_byte(tex0,uv.xy,filter0,"));
    assert(has(point,"vec4 b1=sample_n64_byte(tex1,uv.zw,filter1,"));
    /* Mutation: no declared sampler keeps the exact fallback clamp. */
    emit_ok(base,sizeof base,KEY_A,RGDS_SHADER_OPT_CC9,0);
    emit_ok(point,sizeof point,KEY_A,RGDS_SHADER_OPT_CC9,RGDS_SHADER_EXACT_POINT_CLAMP);
    assert(has(point,"clamp(fetch_n64(t,uv)"));
    assert(!strcmp(base,point));
#else
    /* Compiled-out byte textures (reference build): exact bit is inert. */
    assert(!strcmp(base,point));
    assert(!strcmp(base,all));
#endif
    /* Mutation: legacy normalized and CC8 reference paths are untouched. */
    const uint32_t noncc9[]={
        SHADER_OPT_TEX0|SHADER_OPT_ALPHA,
        RGDS_SHADER_OPT_CC8_REFERENCE|SHADER_OPT_TEX0,
        0
    };
    for(unsigned i=0;i<sizeof noncc9/sizeof noncc9[0];i++){
        emit_ok(base,sizeof base,KEY_A,noncc9[i],0);
        emit_ok(all,sizeof all,KEY_A,noncc9[i],RGDS_SHADER_EXACT_ALL);
        assert(!strcmp(base,all));
    }
}

static void test_final_clamp(void){
    char base[8192],point[8192],fin[8192],all[8192];
    /* The interval helper is intentionally narrower than cc9_inside and
     * requires both RGB and alpha lanes in [0,255]. */
    const struct Cc9Range safe[2]={{0,255},{0,255}};
    assert(cc9_range_in_byte((struct Cc9Range){0,255}));
    assert(!cc9_range_in_byte((struct Cc9Range){-1,255}));
    assert(!cc9_range_in_byte((struct Cc9Range){0,256}));
    assert(!cc9_range_in_byte((struct Cc9Range){-128,383}));
    assert(cc9_final_byte_safe(safe));
    const struct Cc9Range one_bad[][2]={
        {{-1,255},{0,255}},{{0,256},{0,255}},
        {{0,255},{-1,255}},{{0,255},{0,256}},
        {{-128,383},{-128,383}},{{0,255},{-128,383}},
        {{255,255},{0,255}}
    };
    assert(!cc9_final_byte_safe(one_bad[0]));
    assert(!cc9_final_byte_safe(one_bad[1]));
    assert(!cc9_final_byte_safe(one_bad[2]));
    assert(!cc9_final_byte_safe(one_bad[3]));
    assert(!cc9_final_byte_safe(one_bad[4]));
    assert(!cc9_final_byte_safe(one_bad[5]));
    assert(cc9_final_byte_safe(one_bad[6]));

    emit_ok(base,sizeof base,FINAL_KEY,FINAL_FLAGS,0);
    emit_ok(point,sizeof point,FINAL_KEY,FINAL_FLAGS,RGDS_SHADER_EXACT_POINT_CLAMP);
    emit_ok(fin,sizeof fin,FINAL_KEY,FINAL_FLAGS,RGDS_SHADER_EXACT_FINAL_CLAMP);
    emit_ok(all,sizeof all,FINAL_KEY,FINAL_FLAGS,RGDS_SHADER_EXACT_ALL);
    (void)point;(void)all;
#if RGDS_P2_CC9_SPECIALIZE
    assert(has(base,"combined=clamp(vec4(combined.rgb,combined.a),0.0,255.0)"));
    assert(has(point,"combined=clamp(vec4(combined.rgb,combined.a),0.0,255.0)"));
    assert(!has(fin,"combined=clamp(vec4("));
    assert(has(fin,"combined=vec4(combined.rgb,combined.a)"));
    assert(!has(all,"combined=clamp(vec4("));
    assert(has(all,"clamp(fetch_n64(t,uv)")); /* no declared sampler here */

    /* A shade-dependent key that still proves both lanes in [0,255].
     * The GPU fixture exercises cw=0/NaN on this exact identity. */
    struct Cc9Range prev[2];
    ranges(SHADE_FINAL_KEY,prev);
    assert(prev[0].lo==0&&prev[0].hi==255&&prev[1].lo==0&&prev[1].hi==255);
    assert(cc9_final_byte_safe(prev));
    emit_ok(fin,sizeof fin,SHADE_FINAL_KEY,FINAL_FLAGS,RGDS_SHADER_EXACT_FINAL_CLAMP);
    assert(!has(fin,"combined=clamp(vec4("));

    /* Mutation: a key whose lane range leaves [0,255] keeps the clamp,
     * even under the exact profile. KEY_A's proven range is wider. */
    ranges(KEY_A,prev);
    assert(!cc9_final_byte_safe(prev));
    emit_ok(base,sizeof base,KEY_A,FLAGS_A,0);
    emit_ok(fin,sizeof fin,KEY_A,FLAGS_A,RGDS_SHADER_EXACT_FINAL_CLAMP);
    assert(has(base,"combined=clamp(vec4("));
    assert(has(fin,"combined=clamp(vec4("));
    /* Point-only never touches the final clamp. */
    emit_ok(point,sizeof point,KEY_A,FLAGS_A,RGDS_SHADER_EXACT_POINT_CLAMP);
    assert(has(point,"combined=clamp(vec4("));

    /* Deterministic emission oracle across varied keys and scale flags. */
    uint64_t seed=UINT64_C(0x4f3d91a7c2be6508);
    unsigned removed=0,kept=0;
    const uint32_t profiles[]={
        RGDS_SHADER_OPT_CC9,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|RGDS_SHADER_OPT_BLEND_RDP5,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0|RGDS_SHADER_OPT_RGB555,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0|SHADER_OPT_TEX1|RGDS_SHADER_OPT_RGB555|
            RGDS_SHADER_OPT_BLEND_RDP5|SHADER_OPT_ALPHA,
        RGDS_SHADER_OPT_CC9|SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_FOG_PRIM,
        RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_MID_TEXEL|RGDS_SHADER_OPT_AFFINE_UV|
            SHADER_OPT_TEX0|RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_ALPHA_CYCLE0
    };
    for(unsigned i=0;i<2048;i++){
        uint64_t key=rnd64(&seed);
        if(i<73)key=(i&1)?FINAL_KEY:SHADE_FINAL_KEY;
        uint32_t flags=profiles[i%(sizeof profiles/sizeof profiles[0])];
        ranges(key,prev);
        int expected=cc9_final_byte_safe(prev);
        emit_ok(base,sizeof base,key,flags,0);
        emit_ok(point,sizeof point,key,flags,RGDS_SHADER_EXACT_POINT_CLAMP);
        emit_ok(all,sizeof all,key,flags,RGDS_SHADER_EXACT_ALL);
        assert(has(base,"combined=clamp(vec4("));
        assert(has(point,"combined=clamp(vec4("));
        if(expected){
            assert(!has(all,"combined=clamp(vec4("));
            removed++;
        }else{
            assert(has(all,"combined=clamp(vec4("));
            kept++;
        }
    }
    assert(removed>0&&kept>0);
    /* The no-clamp form must preserve the exact scaling suffix variants. */
    emit_ok(fin,sizeof fin,FINAL_KEY,FINAL_FLAGS,RGDS_SHADER_EXACT_FINAL_CLAMP);
    assert(has(fin,"combined=vec4(combined.rgb,combined.a)*vec4(vec3(1.0/255.0),1.0);"));
#else
    /* Reference build with CC9 specialization disabled: bit is inert. */
    assert(!strcmp(base,fin));
    assert(!strcmp(base,all));
#endif
}

int main(void){
    test_reference_profile();
    test_point_clamp();
    test_final_clamp();
    printf("PASS: exact shader profiles (point=%d final=%d) and reference byte identity\n",
           RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_TEXTURES,RGDS_P2_CC9_SPECIALIZE);
    return 0;
}
