#include "rgds_shader_source.h"
#include <stdio.h>
#include <stdarg.h>

const char rgds_shader_vertex_source[]=
"#version 300 es\nprecision highp float;\n"
"layout(location=0) in vec4 pos;layout(location=1) in vec4 uv;layout(location=2) in vec4 shade;\n"
"layout(location=3) in vec4 pose_a;layout(location=4) in vec4 pose_b;\n"
"uniform int replay_pose;out vec4 tc;out vec4 tcw;out vec4 colw;out float cw;\n"
"void main(){gl_Position=replay_pose==1?pose_a:replay_pose==2?pose_b:pos;tc=uv;cw=gl_Position.w;tcw=uv*cw;colw=shade*cw;}\n";
/* Shade must be screen-linear rather than perspective corrected. Passing
 * color*w and w then dividing reconstructs linear interpolation in GLES3. */
static const char *fhead=
"in vec4 tc;in vec4 tcw;in vec4 colw;in float cw;out vec4 outcol;\n"
"uniform highp sampler2D tex0,tex1;uniform vec4 prim,env,fog;uniform float lod,plod;uniform int filter0,filter1;uniform bool blending;\n"
/* Miyoo gx_tex_sample: five fractional bits, triangular selection and
 * rounded signed byte-domain deltas. Keep three nearest fetches and
 * hardware wrap/clamp; highp float represents this integer range exactly.
 * The existing donor half-texel normalization and point path stay intact. */
"vec4 sample_n64_filtered_bytes(highp sampler2D t,vec2 uv,bool mid){vec2 sz=vec2(textureSize(t,0));\n"
"vec2 p=uv*sz-0.5;vec2 b=floor(p), f=floor(fract(p)*32.0);bool upper=f.x+f.y>=32.0;\n"
"vec2 a=b+(upper?vec2(1):vec2(0));vec2 w=upper?vec2(32.0-f.y,32.0-f.x):f;\n"
"vec4 c=floor(fetch_n64(t,(a+0.5)/sz)*255.0+0.5);vec4 x=floor(fetch_n64(t,(b+vec2(1.5,0.5))/sz)*255.0+0.5);\n"
"vec4 y=floor(fetch_n64(t,(b+vec2(0.5,1.5))/sz)*255.0+0.5);"
"if(mid&&all(equal(f,vec2(16.0)))){vec4 z=floor(fetch_n64(t,(b+vec2(0.5))/sz)*255.0+0.5);return floor((z+x+y+c+2.0)*0.25);}"
#if RGDS_P2_FILTER_BOUNDS
/* w is integer, nonnegative, w.x+w.y<=32. The rounded convex
 * combination of three bytes is always itself a byte. The products,
 * signed sums, +16 and power-of-two scaling are exactly representable
 * in highp float. No change to interpolation or the center special case. */
"return c+floor((w.x*(x-c)+w.y*(y-c)+16.0)*(1.0/32.0));}\n"
#else
"return clamp(c+floor((w.x*(x-c)+w.y*(y-c)+16.0)*(1.0/32.0)),0.0,255.0);}\n"
#endif
"vec4 sample_n64(highp sampler2D t,vec2 uv,int filt,bool mid){if(filt==0)return fetch_n64(t,uv);"
"return sample_n64_filtered_bytes(t,uv,mid)*(1.0/255.0);}\n"
#if RGDS_P2_STRIP_FILTER
/* For 1xN / Nx1 textures both triangles reduce to exactly the same
 * signed, rounded one-dimensional interpolation. The mid-texel
 * four-tap average duplicates each endpoint, and is the same result
 * at weight 16. Preserve center coordinates and hardware wrap. */
"vec4 sample_n64_strip(highp sampler2D t,vec2 uv,int filt){vec2 sz=vec2(textureSize(t,0));"
"vec2 p=uv*sz-0.5,b=floor(p),f=floor(fract(p)*32.0);"
"vec2 stepv=filt==2?vec2(1.0,0.0):vec2(0.0,1.0);float w=filt==2?f.x:f.y;"
"vec4 lo=floor(fetch_n64(t,(b+0.5)/sz)*255.0+0.5);"
"vec4 hi=floor(fetch_n64(t,(b+0.5+stepv)/sz)*255.0+0.5);"
"return lo+floor((w*(hi-lo)+16.0)*(1.0/32.0));}\n"
#endif
/* Point remains the same normalized RGBA8 nearest sample, rounded to
 * bytes exactly as before. The 3/4-tap path already returns bytes. */
"vec4 sample_n64_byte(highp sampler2D t,vec2 uv,int filt,bool mid){"
"if(filt==0)return floor(clamp(fetch_n64(t,uv),0.0,1.0)*255.0+0.5);"
#if RGDS_P2_STRIP_FILTER
"if(filt>=2)return sample_n64_strip(t,uv,filt);"
#endif
"return sample_n64_filtered_bytes(t,uv,mid);}\n";
static const char *rgb[16]={"vec3(0.0)","vec3(1.0)","t0.rgb","t1.rgb","vec3(t0.a)","vec3(t1.a)","shade.rgb","vec3(shade.a)","prim.rgb","vec3(prim.a)","env.rgb","vec3(env.a)","vec3(lod)","vec3(plod)","combined.rgb","vec3(combined.a)"};
static const char *alpha[16]={"0.0","1.0","t0.a","t1.a","t0.a","t1.a","shade.a","shade.a","prim.a","prim.a","env.a","env.a","lod","plod","combined.a","combined.a"};
static int append(char *buf,size_t cap,size_t *n,const char *fmt,...){va_list a;va_start(a,fmt);int k=vsnprintf(buf+*n,cap-*n,fmt,a);va_end(a);if(k<0||(size_t)k>=cap-*n)return 0;*n+=(size_t)k;return 1;}
/* Exact ordered 3-bit thresholds from the RDP; coordinates are top-down
 * pixels of the internal target, not the scaled SDL window. GLES fixed
 * function blending cannot dither the result after memory blending, so
 * the interpreter requests this only for opaque writes. Noise is a
 * deterministic coordinate/logic-update hash, not the hardware PRNG. */
static const char *dither_src=
"precision highp int;uniform highp int rdp_dither,rdp_width;\n"
#if RGDS_P2_PACKED_DITHER
/* Each 24-bit word packs eight exact three-bit thresholds. No dynamic
 * array indexing, lookup texture, new precision or noise substitution. */
"uint magic_at(int i){return ((i<8?7687792u:1636523u)>>(3u*(uint(i)&7u)))&7u;}\n"
"uint bayer_at(int i){return ((i<8?3426912u:5897403u)>>(3u*(uint(i)&7u)))&7u;}\n"
#else
"const uint magic[16]=uint[16](0u,6u,1u,7u,4u,2u,5u,3u,3u,5u,2u,4u,7u,1u,6u,0u);\n"
"const uint bayer[16]=uint[16](0u,4u,1u,5u,4u,0u,5u,1u,3u,7u,2u,6u,7u,3u,6u,2u);\n"
"uint magic_at(int i){return magic[i];}uint bayer_at(int i){return bayer[i];}\n"
#endif
"vec3 rgb555_bytes(uvec3 v,int height){ivec2 p=ivec2(gl_FragCoord.xy*(rdp_width==0?1.0:320.0/float(rdp_width)));p.y=height-1-p.y;\n"
"uint state=uint(rdp_dither),mode=state&3u;int i=(p.x&3)|((p.y&3)<<2);uvec3 t=uvec3(7u);\n"
"if(mode==0u)t=uvec3(magic_at(i));else if(mode==1u)t=uvec3(bayer_at(i));else if(mode==2u){\n"
"uint n=uint(p.x)*0x9e3779b9u^uint(p.y)*0x85ebca6bu^(state>>2u)*0xc2b2ae35u;\n"
"n^=n>>16u;n*=0x7feb352du;n^=n>>15u;n*=0x846ca68bu;n^=n>>16u;t=uvec3(n,n>>3u,n>>6u)&uvec3(7u);}\n"
"uvec3 q=min((v>>3u)+uvec3(greaterThan(v&uvec3(7u),t)),uvec3(31u));\n"
"return vec3((q<<3u)|(q>>2u))/255.0;}\n"
"vec3 rgb555(vec3 rgb,int height){return rgb555_bytes(uvec3(floor(clamp(rgb,0.0,1.0)*255.0+0.5)),height);}\n";
/* Reference arithmetic: byte-domain values are exact highp floats
 * over this small integer range. Division by 256 is exact; floor(x+.5)
 * implements Miyoo's signed rounded product, including negative ties.
 * This is a reference variant, not the full signed RDP combiner. */
static const char *rgb8[16]={"vec3(0.0)","vec3(255.0)","b0.rgb","b1.rgb","vec3(b0.a)","vec3(b1.a)","bs.rgb","vec3(bs.a)","bp.rgb","vec3(bp.a)","be.rgb","vec3(be.a)","vec3(bl)","vec3(bpl)","combined.rgb","vec3(combined.a)"};
static const char *alpha8[16]={"0.0","255.0","b0.a","b1.a","b0.a","b1.a","bs.a","bs.a","bp.a","bp.a","be.a","be.a","bl","bpl","combined.a","combined.a"};
/* RDP operands have two distinct nine-bit interpretations. A/B/D
 * occupy [-128,383], C is signed [-256,255]. GLSL ES 3.00 highp float
 * can represent these products and power-of-two quotients exactly.
 * Reference: ParaLLEl-RDP combiner.h, clamping.h at 1cecd042.
 * Do not clamp the first cycle before the second reads COMBINED. */
static const char *cc9_src(unsigned src,int alpha_channel){
    if(src==CCS_1)return alpha_channel?"256.0":"vec3(256.0)";
    return alpha_channel?alpha8[src]:rgb8[src];
}
static const char *cc9_math=
"vec4 cc9_abd(vec4 v){return v-512.0*floor((v+128.0)/512.0);}\n"
"vec4 cc9_c(vec4 v){return v-512.0*floor((v+256.0)/512.0);}\n"
"vec4 cc9_eq(vec4 a,vec4 b,vec4 c,vec4 d){return floor((cc9_abd(a)-cc9_abd(b))*cc9_c(c)/256.0+0.5)+cc9_abd(d);}\n";
/* Ordinary operands are exact bytes, not arbitrary signed nine-bit
 * intermediates. Conservative channel ranges let us eliminate provably
 * redundant extension of sign, without clamping between cycles. */
struct Cc9Range {int lo,hi;};
static unsigned cc9_channel(unsigned src,int ch){return ch||src==CCS_COMBA?1u:0u;}
static int cc9_inside(struct Cc9Range r,int mul){
    return r.lo>=(mul?-256:-128)&&r.hi<=(mul?255:383);
}
static struct Cc9Range cc9_range(unsigned src,int ch,int mul,const struct Cc9Range prev[2]){
    if(src==CCS_0)return (struct Cc9Range){0,0};
    if(src==CCS_1)return mul?(struct Cc9Range){-256,-256}:(struct Cc9Range){256,256};
    if(!rgds_shader_cc9_combined(src))return (struct Cc9Range){0,255};
    struct Cc9Range r=prev[cc9_channel(src,ch)];
    if(cc9_inside(r,mul))return r;
    return mul?(struct Cc9Range){-256,255}:(struct Cc9Range){-128,383};
}
static int cc9_floor_product(int n){
    n+=128;return n>=0?n/256:-((-n+255)/256);
}
static struct Cc9Range cc9_cycle_range(uint64_t key,int cycle,int ch,const struct Cc9Range prev[2]){
    unsigned a=CC_SRC(key,cycle,ch,0),b=CC_SRC(key,cycle,ch,1);
    unsigned c=CC_SRC(key,cycle,ch,2),d=CC_SRC(key,cycle,ch,3);
    struct Cc9Range ar=cc9_range(a,ch,0,prev),br=cc9_range(b,ch,0,prev);
    struct Cc9Range cr=cc9_range(c,ch,1,prev),dr=cc9_range(d,ch,0,prev);
    if(a==b||(cr.lo==0&&cr.hi==0))return dr;
    int x=ar.lo-br.hi,y=ar.hi-br.lo;
    int p[4]={x*cr.lo,x*cr.hi,y*cr.lo,y*cr.hi};
    int lo=p[0],hi=p[0];
    for(unsigned i=1;i<4;i++){if(p[i]<lo)lo=p[i];if(p[i]>hi)hi=p[i];}
    return (struct Cc9Range){cc9_floor_product(lo)+dr.lo,cc9_floor_product(hi)+dr.hi};
}
static const char *cc9_fast_operand(unsigned src,int ch,int mul,const struct Cc9Range prev[2]){
    if(mul&&src==CCS_1)return ch?"-256.0":"vec3(-256.0)";
    if(!rgds_shader_cc9_combined(src))return cc9_src(src,ch);
    struct Cc9Range r=prev[cc9_channel(src,ch)];
    if(r.lo==0&&r.hi==0)return ch?"0.0":"vec3(0.0)";
    if(cc9_inside(r,mul))return cc9_src(src,ch);
    if(ch)return mul?"comb_c.a":"comb_abd.a";
    if(src==CCS_COMBA)return mul?"vec3(comb_c.a)":"vec3(comb_abd.a)";
    return mul?"comb_c.rgb":"comb_abd.rgb";
}
static int cc9_fast_expr(char *buf,size_t cap,uint64_t key,int cycle,int ch,const struct Cc9Range prev[2]){
    unsigned a=CC_SRC(key,cycle,ch,0),b=CC_SRC(key,cycle,ch,1);
    unsigned c=CC_SRC(key,cycle,ch,2),d=CC_SRC(key,cycle,ch,3);
    const char *as=cc9_fast_operand(a,ch,0,prev),*bs=cc9_fast_operand(b,ch,0,prev);
    const char *cs=cc9_fast_operand(c,ch,1,prev),*ds=cc9_fast_operand(d,ch,0,prev);
    struct Cc9Range cr=cc9_range(c,ch,1,prev);size_t n=0;
    if(a==b||(cr.lo==0&&cr.hi==0))return append(buf,cap,&n,"%s",ds);
    /* C=ONE is -256, so the rounded product is exactly B-A. */
    if(c==CCS_1)return append(buf,cap,&n,"((%s-%s)+%s)",bs,as,ds);
    return append(buf,cap,&n,"(floor((%s-%s)*%s*(1.0/256.0)+0.5)+%s)",as,bs,cs,ds);
}
/* First-cycle alpha comparison has no dependency on cycle-1 color.
 * Exclude ordered alpha dither (its adjustment is emitted later) and
 * require explicit LOD so no implicit derivative is moved past discard. */
static int early_cycle0(uint32_t flags){
    const uint32_t need=RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_ALPHA_THRESHOLD;
    return RGDS_P2_EARLY_CYCLE0&&RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_EXPLICIT_LOD&&
        (flags&need)==need&&!(flags&RGDS_SHADER_OPT_ALPHA_PATTERN);
}
/* Match the actual CC9 expression emitter, not merely raw mux
 * fields: A==B or zero C emits D only, including initial COMBINED=0.
 * Conservative for aliases/ranges that the compiler may simplify.
 * The same signed ranges are used by cc9_fast_expr. */
static unsigned cc9_lane_sources(uint64_t key,int cycle,int ch,const struct Cc9Range prev[2]){
    unsigned a=CC_SRC(key,cycle,ch,0),b=CC_SRC(key,cycle,ch,1);
    unsigned c=CC_SRC(key,cycle,ch,2),d=CC_SRC(key,cycle,ch,3);
    struct Cc9Range cr=cc9_range(c,ch,1,prev);
    unsigned used=1u<<d;
    if(a!=b&&(cr.lo!=0||cr.hi!=0))used|=(1u<<a)|(1u<<b)|(1u<<c);
    return used;
}
static unsigned cc9_tex_sources(unsigned mask){
    return ((mask&((1u<<CCS_TEX0)|(1u<<CCS_TEX0A)))?1u:0u)|
           ((mask&((1u<<CCS_TEX1)|(1u<<CCS_TEX1A)))?2u:0u);
}
unsigned rgds_shader_late_tex_mask(uint64_t key,uint32_t flags){
    /* Only the byte CC9 path with explicit base LOD and the existing
     * legal early threshold. COPY has an earlier independent alpha
     * consumer; keep its ordering and the general fallback. */
    if(!RGDS_P2_DEFER_ALPHA_TEXTURES||!RGDS_P2_BYTE_TEXTURES||
       !early_cycle0(flags)||(flags&RGDS_SHADER_OPT_COPY_ALPHA))return 0;
    const struct Cc9Range zero[2]={{0,0},{0,0}};
    struct Cc9Range prev[2]={cc9_cycle_range(key,0,0,zero),cc9_cycle_range(key,0,1,zero)};
    unsigned first=cc9_tex_sources(cc9_lane_sources(key,0,1,zero));
    unsigned later=cc9_tex_sources(cc9_lane_sources(key,0,0,zero)|
        cc9_lane_sources(key,1,0,prev)|cc9_lane_sources(key,1,1,prev));
    unsigned declared=((flags&SHADER_OPT_TEX0)?1u:0u)|((flags&SHADER_OPT_TEX1)?2u:0u);
    return declared&later&~first;
}
static int cc9_first_alpha(char *b,size_t cap,size_t *n,uint64_t key,uint32_t flags){
    const struct Cc9Range zero[2]={{0,0},{0,0}};
    char expr[512];
    if(!cc9_fast_expr(expr,sizeof expr,key,0,1,zero))return 0;
    struct Cc9Range range=cc9_cycle_range(key,0,1,zero);
    return append(b,cap,n,"float first_raw=%s;float first_alpha=clamp(%s,0.0,255.0)%s;\n"
        "if(first_alpha<alpha_ref)discard;\n",expr,
        cc9_inside(range,0)?"first_raw":"first_raw-512.0*floor((first_raw+128.0)/512.0)",
        rgds_shader_cc9_byte_alpha(flags)?"":"*(1.0/255.0)");
}
static int cc9_fast_cycles(char *b,size_t cap,size_t *n,uint64_t key,uint32_t flags,int first_done){
    struct Cc9Range prev[2]={{0,0},{0,0}};
    for(int cycle=0;cycle<2;cycle++){
        if(cycle==1){
            if(!cc9_inside(prev[0],0)||!cc9_inside(prev[1],0))
                if(!append(b,cap,n,"vec4 comb_abd=cc9_abd(combined);\n"))return 0;
            if(!cc9_inside(prev[0],1)||!cc9_inside(prev[1],1))
                if(!append(b,cap,n,"vec4 comb_c=cc9_c(combined);\n"))return 0;
        }
        char rgb_expr[512],alpha_expr[512];
        if(!cc9_fast_expr(rgb_expr,sizeof rgb_expr,key,cycle,0,prev)||
           !cc9_fast_expr(alpha_expr,sizeof alpha_expr,key,cycle,1,prev))return 0;
        struct Cc9Range next[2]={cc9_cycle_range(key,cycle,0,prev),cc9_cycle_range(key,cycle,1,prev)};
        if(cycle==0&&early_cycle0(flags)){
            /* The previous COMBINED is still zero for both expressions.
             * Evaluate exact alpha, including its signed ABD wrap,
             * before any first-cycle RGB or second-cycle combiner work. */
            if(!first_done&&!cc9_first_alpha(b,cap,n,key,flags))return 0;
            if(!append(b,cap,n,"combined=vec4(%s,first_raw);\n",rgb_expr))return 0;
        }else{
            if(!append(b,cap,n,"combined=vec4(%s,%s);\n",rgb_expr,alpha_expr))return 0;
            if(cycle==0&&(flags&RGDS_SHADER_OPT_ALPHA_CYCLE0))
                if(!append(b,cap,n,"float first_alpha=clamp(%s,0.0,255.0)%s;\n",
                    cc9_inside(next[1],0)?"combined.a":"cc9_abd(combined).a",
                    rgds_shader_cc9_byte_alpha(flags)?"":"*(1.0/255.0)"))return 0;
        }
        prev[0]=next[0];prev[1]=next[1];
    }
    return append(b,cap,n,"combined=clamp(vec4(%s,%s),0.0,255.0)%s;\n",
                  cc9_inside(prev[0],0)?"combined.rgb":"cc9_abd(combined).rgb",
                  cc9_inside(prev[1],0)?"combined.a":"cc9_abd(combined).a",
                  rgds_shader_cc9_byte_color(flags)?
                    (rgds_shader_cc9_byte_alpha(flags)?"":"*vec4(1.0,1.0,1.0,1.0/255.0)"):
                    (rgds_shader_cc9_byte_alpha(flags)?"*vec4(vec3(1.0/255.0),1.0)":"*(1.0/255.0)"));
}
static int emit_fog(char *b,size_t cap,size_t *n,uint32_t flags,int reference,const char *shade_blend){
    if(!(flags&SHADER_OPT_FOG))return 1;
    if(!(flags&RGDS_SHADER_OPT_FOG_RDP5))
        return append(b,cap,n,"combined.rgb=mix(combined.rgb,fog.rgb,clamp(%s,0.0,1.0));\n",flags&RGDS_SHADER_OPT_FOG_PRIM?"fog.a":shade_blend);
    if(rgds_shader_fog_register_weight(flags)){
        if(!append(b,cap,n,"float fa=fog.a;\n"))return 0;
    }else if(RGDS_P2_FOG_WEIGHTS&&!(flags&RGDS_SHADER_OPT_FOG_PRIM)&&(reference||(flags&RGDS_SHADER_OPT_SHADE_PATTERN))){
        if(!append(b,cap,n,"float fa=floor(%s/8.0);\n",
            flags&RGDS_SHADER_OPT_SHADE_PATTERN?"shade_blend_byte":"bs.a"))return 0;
    }else if(!append(b,cap,n,"float fa=floor(floor(clamp(%s,0.0,1.0)*255.0+0.5)/8.0);\n",
        flags&RGDS_SHADER_OPT_FOG_PRIM?"fog.a":shade_blend))return 0;
    if(rgds_shader_cc9_byte_color(flags))
        return append(b,cap,n,"combined.rgb=floor((fog.rgb*fa+combined.rgb*(32.0-fa))/32.0);\n");
    return append(b,cap,n,"combined.rgb=floor((floor(fog.rgb*255.0+0.5)*fa+floor(combined.rgb*255.0+0.5)*(32.0-fa))/32.0)*(1.0/255.0);\n");
}
static int emit_material_sample(char *b,size_t cap,size_t *n,uint32_t flags,int byte_tex,unsigned unit){
    unsigned live=flags&(unit?SHADER_OPT_TEX1:SHADER_OPT_TEX0);
    if(live)return append(b,cap,n,"vec4 %c%u=%s(tex%u,uv.%s,filter%u,%s);\n",
        byte_tex?'b':'t',unit,byte_tex?"sample_n64_byte":"sample_n64",unit,
        unit?"zw":"xy",unit,flags&RGDS_SHADER_OPT_MID_TEXEL?"true":"false");
    return append(b,cap,n,"vec4 %c%u=vec4(%s);\n",byte_tex?'b':'t',unit,byte_tex?"255.0":"1.0");
}
int rgds_shader_fragment_source(char *b,size_t cap,uint64_t key,uint32_t flags){size_t n=0;
    const int depth_only=(flags&RGDS_SHADER_OPT_DEPTH_ONLY)!=0;
    const int decal_compare=(flags&RGDS_SHADER_OPT_DECAL_COMPARE)&&!(flags&RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED);
    const uint32_t reject=SHADER_OPT_TEXTURE_EDGE|RGDS_SHADER_OPT_ALPHA_THRESHOLD|
        RGDS_SHADER_OPT_ALPHA_DITHER|RGDS_SHADER_OPT_COVERAGE32|RGDS_SHADER_OPT_COPY_ALPHA|
        RGDS_SHADER_OPT_DECAL_COMPARE;
    /* No fragment discard, depth output, stencil or other shader side
     * effect. Color writes are explicitly masked by the draw path. */
    if(depth_only&&!(flags&reject))
        return append(b,cap,&n,"#version 300 es\nprecision highp float;out vec4 outcol;void main(){outcol=vec4(0.0);}\n");
    int cc9=(flags&RGDS_SHADER_OPT_CC9)!=0;
    int reference=cc9||(flags&RGDS_SHADER_OPT_CC8_REFERENCE)!=0;
    int byte_tex=cc9&&RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_TEXTURES;
    int byte_alpha=rgds_shader_cc9_byte_alpha(flags);
    /* Both physical samplers use NEAREST for minification and
     * magnification, one base level, no mip chain. Explicit level zero
     * is therefore the same sample and needs no implicit derivatives.
     * In the DEC path we can now discard before material texture work. */
    if(!append(b,cap,&n,"#version 300 es\nprecision highp float;\n%s%s%s",
        reference?"precision highp sampler2D;\n":"",
        RGDS_P2_EXPLICIT_LOD?
            "vec4 fetch_n64(highp sampler2D t,vec2 uv){return textureLod(t,uv,0.0);}\n":
            "vec4 fetch_n64(highp sampler2D t,vec2 uv){return texture(t,uv);}\n",
        fhead))return 0;
    if(cc9&&!append(b,cap,&n,"%s",cc9_math))return 0;
    if((flags&(RGDS_SHADER_OPT_RGB555|RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_SHADE_PATTERN))&&!append(b,cap,&n,"%s",dither_src))return 0;
    if((flags&RGDS_SHADER_OPT_ALPHA_THRESHOLD)&&!append(b,cap,&n,"uniform float alpha_ref;\n"))return 0;
    if((flags&RGDS_SHADER_OPT_BLEND_FOG_WEIGHT)&&!append(b,cap,&n,"uniform float blend_weight;\n"))return 0;
    if((flags&RGDS_SHADER_OPT_ALPHA_DITHER)&&!(flags&(RGDS_SHADER_OPT_RGB555|RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_SHADE_PATTERN)))
        if(!append(b,cap,&n,"uniform highp int rdp_width;\n"))return 0;
    if(decal_compare&&!append(b,cap,&n,
        "uniform highp sampler2D decal_depth;uniform float decal_slope;\n"
        "bool decal_pass(){float z=gl_FragCoord.z;"
        "float dz=max(abs(dFdx(z)),abs(dFdy(z)))*decal_slope+2.0/16777215.0;"
        "float mem=texelFetch(decal_depth,ivec2(gl_FragCoord.xy),0).r;"
        "return mem<1.0&&abs(z-mem)<=dz;}\n"))return 0;
    if(!append(b,cap,&n,"void main(){%svec4 shade=colw/cw;vec4 uv=%s;vec4 combined=vec4(0.0);\n",
        decal_compare?
            (RGDS_P2_EXPLICIT_LOD?"if(!decal_pass())discard;":"bool decal_ok=decal_pass();"):"",
        flags&RGDS_SHADER_OPT_AFFINE_UV?"tcw/cw":"tc"))return 0;
    unsigned late=rgds_shader_late_tex_mask(key,flags);
    for(unsigned u=0;u<2;u++)if(!(late&(1u<<u)))
        if(!emit_material_sample(b,cap,&n,flags,byte_tex,u))return 0;
    if(late){
        /* All first-alpha operands except later-only samples are now
         * defined. Do not move any implicit derivative past discard;
         * eligibility requires explicit LOD. A rejected fragment need
         * not execute the later material texture sample(s). */
        if(!append(b,cap,&n,"vec4 bs=floor(clamp(shade,0.0,1.0)*255.0+0.5);\n"
                            "vec4 bp=prim,be=env;float bl=lod,bpl=plod;\n")||
           !cc9_first_alpha(b,cap,&n,key,flags))return 0;
        for(unsigned u=0;u<2;u++)if(late&(1u<<u))
            if(!emit_material_sample(b,cap,&n,flags,byte_tex,u))return 0;
    }
    if(!RGDS_P2_EXPLICIT_LOD&&decal_compare&&
       !append(b,cap,&n,"if(!decal_ok)discard;\n"))return 0;
    /* Normalized RGBA8 alpha < .5 iff its exact byte is <128. */
    if((flags&RGDS_SHADER_OPT_COPY_ALPHA)&&!append(b,cap,&n,"%s\n",
        byte_tex?"if(b0.a<128.0)discard;":"if(t0.a<0.5)discard;"))return 0;
    if(reference){
        if(!byte_tex&&!append(b,cap,&n,"vec4 b0=floor(clamp(t0,0.0,1.0)*255.0+0.5),b1=floor(clamp(t1,0.0,1.0)*255.0+0.5);\n"))return 0;
        if(!late&&!append(b,cap,&n,"vec4 bs=floor(clamp(shade,0.0,1.0)*255.0+0.5);\n"))return 0;
        if(cc9&&RGDS_P2_CC9_SPECIALIZE){
            if((!late&&!append(b,cap,&n,"vec4 bp=prim,be=env;float bl=lod,bpl=plod;\n"))||
               !cc9_fast_cycles(b,cap,&n,key,flags,late!=0))return 0;
        }else{
        if(!append(b,cap,&n,"vec4 bp=floor(prim*255.0+0.5),be=floor(env*255.0+0.5);float bl=floor(lod*255.0+0.5),bpl=floor(plod*255.0+0.5);\n"))return 0;
        for(int c=0;c<2;c++){
            if(cc9){
                if(!append(b,cap,&n,"combined=cc9_eq(vec4(%s,%s),vec4(%s,%s),vec4(%s,%s),vec4(%s,%s));\n",
                    cc9_src(CC_SRC(key,c,0,0),0),cc9_src(CC_SRC(key,c,1,0),1),
                    cc9_src(CC_SRC(key,c,0,1),0),cc9_src(CC_SRC(key,c,1,1),1),
                    cc9_src(CC_SRC(key,c,0,2),0),cc9_src(CC_SRC(key,c,1,2),1),
                    cc9_src(CC_SRC(key,c,0,3),0),cc9_src(CC_SRC(key,c,1,3),1)))return 0;
                if(c==0&&(flags&RGDS_SHADER_OPT_ALPHA_CYCLE0))
                    if(!append(b,cap,&n,"float first_alpha=clamp(cc9_abd(combined).a,0.0,255.0)*(1.0/255.0);\n"))return 0;
            }else if(!append(b,cap,&n,"combined=clamp(vec4(floor((%s-%s)*%s*(1.0/256.0)+0.5)+%s,floor((%s-%s)*%s*(1.0/256.0)+0.5)+%s),0.0,255.0);\n",rgb8[CC_SRC(key,c,0,0)],rgb8[CC_SRC(key,c,0,1)],rgb8[CC_SRC(key,c,0,2)],rgb8[CC_SRC(key,c,0,3)],alpha8[CC_SRC(key,c,1,0)],alpha8[CC_SRC(key,c,1,1)],alpha8[CC_SRC(key,c,1,2)],alpha8[CC_SRC(key,c,1,3)]))return 0;
        }
        if(cc9){
            if(!append(b,cap,&n,"combined=clamp(cc9_abd(combined),0.0,255.0)*(1.0/255.0);\n"))return 0;
        }else if(!append(b,cap,&n,"combined*=1.0/255.0;\n"))return 0;
        }
    }else{
    for(int c=0;c<2;c++){
        if(!append(b,cap,&n,"combined=clamp(vec4((%s-%s)*%s+%s,(%s-%s)*%s+%s),0.0,1.0);\n",rgb[CC_SRC(key,c,0,0)],rgb[CC_SRC(key,c,0,1)],rgb[CC_SRC(key,c,0,2)],rgb[CC_SRC(key,c,0,3)],alpha[CC_SRC(key,c,1,0)],alpha[CC_SRC(key,c,1,1)],alpha[CC_SRC(key,c,1,2)],alpha[CC_SRC(key,c,1,3)]))return 0;
    }
    }
    if(flags&(RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_SHADE_PATTERN)){
        if(!append(b,cap,&n,"ivec2 dp=ivec2(gl_FragCoord.xy*(rdp_width==0?1.0:320.0/float(rdp_width)));dp.y=%d-1-dp.y;uint da=%s((dp.x&3)|((dp.y&3)<<2));float ad=float(%s);\n",
            RGDS_H,flags&RGDS_SHADER_OPT_ALPHA_BAYER?"bayer_at":"magic_at",flags&RGDS_SHADER_OPT_ALPHA_INVERT?"7u-da":"da"))return 0;
        if(flags&RGDS_SHADER_OPT_ALPHA_PATTERN){
            if(!append(b,cap,&n,byte_alpha?"combined.a=min(combined.a+ad,255.0);\n":
                "combined.a=min(combined.a+ad/255.0,1.0);\n"))return 0;
            if(flags&RGDS_SHADER_OPT_ALPHA_CYCLE0)
                if(!append(b,cap,&n,byte_alpha?"first_alpha=min(first_alpha+ad,255.0);\n":
                    "first_alpha=min(first_alpha+ad/255.0,1.0);\n"))return 0;
        }
        if(flags&RGDS_SHADER_OPT_SHADE_PATTERN){
            if(RGDS_P2_FOG_WEIGHTS){
                if(!append(b,cap,&n,"float shade_blend_byte=min(%s+ad,255.0);float shade_blend_a=shade_blend_byte/255.0;\n",
                    reference?"bs.a":"floor(clamp(shade.a,0.0,1.0)*255.0+0.5)"))return 0;
            }else if(!append(b,cap,&n,"float shade_blend_a=min(floor(clamp(shade.a,0.0,1.0)*255.0+0.5)+ad,255.0)/255.0;\n"))return 0;
        }
    }
    const char *shade_blend=flags&RGDS_SHADER_OPT_SHADE_PATTERN?"shade_blend_a":"shade.a";
    if(!depth_only&&!RGDS_P2_FOG_AFTER_ALPHA&&!emit_fog(b,cap,&n,flags,reference,shade_blend))return 0;
    if(flags&SHADER_OPT_TEXTURE_EDGE)if(!append(b,cap,&n,"if(combined.a<=(blending?7.0/255.0:48.0/255.0))discard;\n"))return 0;
    /* Compare rounded byte alpha, as Miyoo does. With both tests set,
     * the CPU folds the stricter limit into the same uniform. */
    if(flags&RGDS_SHADER_OPT_ALPHA_THRESHOLD){
        if(!early_cycle0(flags)&&!append(b,cap,&n,"if(%s<alpha_ref)discard;\n",
            flags&RGDS_SHADER_OPT_ALPHA_CYCLE0?"first_alpha":"combined.a"))return 0;
        if((flags&RGDS_SHADER_OPT_ALPHA_CYCLE0)&&(flags&RGDS_SHADER_OPT_COVERAGE32))
            if(!append(b,cap,&n,byte_alpha?"if(combined.a<31.5)discard;\n":"if(combined.a<31.5/255.0)discard;\n"))return 0;
    }else if(flags&RGDS_SHADER_OPT_ALPHA_DITHER){
        /* Miyoo's deterministic 4x4 alpha compare threshold. Express
         * its Bayer matrix with low-bit operations, no texture or noise
         * state. Coordinates are canonical top-down N64 pixels. */
        if(!append(b,cap,&n,"ivec2 ap=ivec2(gl_FragCoord.xy*(rdp_width==0?1.0:320.0/float(rdp_width)));ap.y=%d-1-ap.y;int ab=ap.x^ap.y;int av=(ab&1)*8+(ap.y&1)*4+(ab&2)+((ap.y&2)>>1);float at=float(16*av+8)-0.5;if(combined.a<%s%s)discard;\n",RGDS_H,flags&RGDS_SHADER_OPT_COVERAGE32?"max(at,31.5)":"at",byte_alpha?"":"/255.0"))return 0;
    }else if(flags&RGDS_SHADER_OPT_COVERAGE32){
        if(!append(b,cap,&n,byte_alpha?"if(combined.a<31.5)discard;\n":"if(combined.a<31.5/255.0)discard;\n"))return 0;
    }
    /* The fog stage affects RGB only. Delay its arithmetic until after
     * alpha rejection; no derivatives, texture side effects or depth
     * updates are moved. Preserve the previous code with the A/B switch. */
    /* Preserve every discard (including cycle-0 alpha), then give the
     * linker no live color/alpha output to evaluate on this variant. */
    if(depth_only)return append(b,cap,&n,"outcol=vec4(0.0);}\n");
    if(RGDS_P2_FOG_AFTER_ALPHA&&!emit_fog(b,cap,&n,flags,reference,shade_blend))return 0;
    /* Coverage replacement follows tests: discarded pixels cannot
     * become opaque or write depth merely because coverage is selected. */
    if(!(flags&SHADER_OPT_ALPHA)||(flags&RGDS_SHADER_OPT_ALPHA_CVG_ONE))
        if(!append(b,cap,&n,byte_alpha?"combined.a=255.0;\n":"combined.a=1.0;\n"))return 0;
    /* The original combiner alpha was used for discard above. The
     * final GLES SRC_ALPHA factor can instead come from the RDP's
     * shade or register. RM_ADD's normalized factor is CPU-computed. */
    if(flags&RGDS_SHADER_OPT_BLEND_FOG_WEIGHT)
        if(!append(b,cap,&n,"combined.a=blend_weight;\n"))return 0;
    if(flags&RGDS_SHADER_OPT_BLEND_SHADE_ALPHA)
        if(!append(b,cap,&n,"combined.a=clamp(%s,0.0,1.0);\n",shade_blend))return 0;
    if(flags&RGDS_SHADER_OPT_BLEND_RDP5){
        /* ParaLLEl-RDP blender.h: with B=1-A, the shifted weights
         * sum to 32 including the +1 on the memory term. The pixel
         * alpha=255 bypass applies to input alpha only, not shade/fog.
         * GLES fixed blend rounds instead of RDP truncation. */
        if(!append(b,cap,&n,"float a8=%s;combined.a=%sfloor(a8/8.0)*(1.0/32.0);\n",
            byte_alpha?"combined.a":"floor(clamp(combined.a,0.0,1.0)*255.0+0.5)",
            flags&(RGDS_SHADER_OPT_BLEND_FOG_ALPHA|RGDS_SHADER_OPT_BLEND_SHADE_ALPHA)?"":"a8==255.0?1.0:"))return 0;
    }
    if(flags&RGDS_SHADER_OPT_RGB555){
        if(!append(b,cap,&n,rgds_shader_cc9_byte_color(flags)?"combined.rgb=rgb555_bytes(uvec3(combined.rgb),%d);\n":"combined.rgb=rgb555(combined.rgb,%d);\n",RGDS_H))return 0;
    }else if(rgds_shader_cc9_byte_color(flags)&&!append(b,cap,&n,"combined.rgb*=1.0/255.0;\n"))return 0;
    /* Exact same alpha/discard/depth/blend semantics. The compiler can
     * remove RGB-only arithmetic and texture samples; alpha-dependent
     * work stays live. Diagnostic output is intentionally not faithful. */
    if(flags&RGDS_SHADER_OPT_PROBE_FLAT_RGB)
        return append(b,cap,&n,"outcol=vec4(vec3(0.5),combined.a);}\n");
    return append(b,cap,&n,"outcol=combined;}\n");
}
