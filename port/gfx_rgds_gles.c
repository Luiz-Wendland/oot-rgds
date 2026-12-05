#define _POSIX_C_SOURCE 200809L
#include "gfx_rgds_gles.h"
#include "perf_overlay.h"
#include "dobra_frame.h"
#include "gl_dispatch.h"
#include "rgds_shader_index.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <limits.h>
#include <math.h>
#include <time.h>
#define TEX_LIMIT 4096
#define SHADER_LIMIT RGDS_SHADER_INDEX_LIMIT
/* Internal variant only; never set by the donor shader ABI. */
#define RGDS_SHADER_OPT_DEPTH_ONLY (1u << 28)
/* Internal, upper-presentation-only diagnostic variants. Never donor keys. */
#define RGDS_SHADER_OPT_PROBE_FLAT_RGB (1u << 29)
#define RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED (1u << 30)
enum GpuProbe { GPU_PROBE_EXACT, GPU_PROBE_FLAT_RGB, GPU_PROBE_DEC_ALIAS, GPU_PROBE_DEC_MAIN };
struct ShaderProgram {uint64_t key;uint32_t flags;GLuint id;GLint prim,env,fog,lod,plod,filter0,filter1,blend,pose,dither,dither_width,alpha_ref,blend_weight,decal_slope,sampler_loc[2];
    /* Derived DEC, KEEP depth-only, and combined variants. Programs
     * occupy stable slots until the entire context closes. */
    struct ShaderProgram *draw_variant[3];
    struct ShaderProgram *probe_variant;
};
struct Tex { GLuint id; int w,h,filter,cms,cmt; };
struct TileSampler { int filter,cms,cmt; };
static struct rgds_gl_dispatch gl;
#ifdef RGDS_HOST_SHADER_AUDIT
static const char *audit_dir;
struct HostShaderAudit {uint64_t draws,triangles,pixel_bound,scissor_bound,early_depth,depth_writes,blended; unsigned filter_pairs,filter[2],source_bytes;};
static struct HostShaderAudit audit[SHADER_LIMIT];
#endif
/* The donor renders a 64x112 equipment preview into the game's texture.
 * Use a separate 320x240 coordinate-space FBO, like the donor, but
 * allocate it only when the preview is requested. */
#define PREVIEW_W 64
#define PREVIEW_H 112
static struct {GLuint fbo,color,depth;void *dst;int complete;} preview;
struct UpperTarget {GLuint fbo,color,depth;int width,height;};
static struct UpperTarget upper_targets[3],*upper_selected;
static GLuint present_top;
static struct {
    struct ShaderProgram prog[SHADER_LIMIT],*current;
#if RGDS_P2_SHADER_INDEX
    struct RgdsShaderIndex shader_index;
#endif
    struct Tex tex[TEX_LIMIT];
    struct TileSampler tile_sampler[2];
    GLuint samplers[9];
    unsigned nt,np,selected[2];
    GLuint vs,fbo,depth,top,bottom,stream,vao,compose,cvao;
    GLint compose_flip,compose_dim,compose_filter_mode,compose_filter_intensity;
    GLuint compose_plain;
    GLint compose_plain_flip;
    int bottom_shadow_valid;
    /* CPU-owned snapshot of the last successful panel publication.
     * No readback, separate texture or change of panel update cadence. */
    uint8_t bottom_shadow[RGDS_W*RGDS_H*4];
    GLuint depth_fbo,depth_rgba,depth_program;
    GLuint decal_fbo,decal_color,decal_original;
    /* One color-only alias for canonical, preview and each upper preset.
     * They borrow existing color storage; no new render target images. */
    GLuint decal_aliases[5];
    int decal_active;
    int canonical,depth_ready,depth_cached,depth_requested;
    int canonical_pending,canonical_force,canonical_dither_disabled;
    unsigned canonical_dither_epoch;
    uint32_t depth_cpu[RGDS_W*RGDS_H];
    struct GfxCombineConsts cc;
    unsigned dither_mode,dither_epoch;
    int dither_disabled, menu_visible, filter_mode, vanishing_paths;
    float filter_intensity;
    struct RgdsRenderStats stats;
    struct RgdsStallSpan shader_stall;
    int material_trace;
    /* Diagnostic, fixed for a context lifetime. These disable only
     * GLES invalidate hints, never shader equations or target sizes. */
    int force_compose_clear,keep_upper_depth,raw_registers;
    enum GpuProbe gpu_probe;
    unsigned material_trace_lines;
    uint32_t material_trace_seen[SHADER_LIMIT];
    int vp[4],sc[4],sc_on;
    int blend,depthtest,depthmask,decal,ready,frame,frame_draws;
    char error[1024];
} s;
/* Immutable draw record. Canonical attributes and the two donor-derived
 * clip positions share one GPU upload for the entire update. Retain the
 * precise texture generation when a cache slot is uploaded again. */
#define REC_VERTEX_LIMIT 262144u
#define REC_BATCH_LIMIT 8192u
#define REC_RETIRED_LIMIT 4096u
/* Experimental: completed record generations, exact RGBA8 dimensions,
 * bounded payload. Disabled unless explicitly requested. Ordered GLES
 * commands preserve old submitted draws; reuse may nevertheless stall. */
#define RETIRED_POOL_LIMIT 16u
#define RETIRED_POOL_BYTES (256u*1024u)
struct RetiredStorage { GLuint id; uint16_t w,h; };
/* The donor's thirteenth float is its stereo flag. Native GLES consumes
 * only position, two UVs and shade; retain all 12 floats and both poses
 * bit-for-bit, without uploading the unused 3DS stereo attribute. */
struct ReplayVertex { float v[12],alt[2][4]; };
_Static_assert(sizeof(struct ReplayVertex)==80,"native replay vertex layout");
struct ReplayBatch {
    struct ShaderProgram *program;
    struct GfxCombineConsts cc;
    struct Tex tex[2];
    unsigned tex_slot[2];
    int vp[4],sc[4],sc_on,blend,depthtest,depthmask,decal;
    unsigned first,count,dither_mode;
    int preview;
    unsigned skip_reason;
};
static struct {
    struct ReplayVertex *vertices;
    struct ReplayBatch *batches;
    size_t nv,nb,cv,cb;
    GLuint vao,vbo,pinned[TEX_LIMIT],retired[REC_RETIRED_LIMIT];
    uint16_t retired_w[REC_RETIRED_LIMIT],retired_h[REC_RETIRED_LIMIT];
    struct RetiredStorage pool[RETIRED_POOL_LIMIT];
    unsigned nr,pool_count;
    size_t pool_bytes;
    int pool_enabled;
    int recording,sealed,target,preview_batches,vanishing_paths;
    int logo_open,logo_done;
    size_t logo_first,logo_end;
} rec;
/* A deferred target is valid only while this exact sealed record owns
 * its VBO and pinned texture generations. Retirement is a hard boundary;
 * never return stale color/depth as if the missing pass had happened. */
static void forget_pending_canonical(void){
    if(s.canonical_pending){
        s.canonical_pending=0;s.depth_ready=s.depth_cached=0;
        s.stats.canonical_unneeded++;
    }
}
static size_t storage_bytes(unsigned w,unsigned h){
    return (size_t)w*h*4u;
}
static void drain_retired_pool(void){
    for(unsigned i=0;i<rec.pool_count;i++)gl.DeleteTextures(1,&rec.pool[i].id);
    rec.pool_count=0;rec.pool_bytes=0;
}
static void release_record_textures(int retain){
    if(!retain||!rec.pool_enabled){
        if(rec.nr)gl.DeleteTextures((GLsizei)rec.nr,rec.retired);
        drain_retired_pool();
        return;
    }
    unsigned drop=0;
    for(unsigned i=0;i<rec.nr;i++){
        unsigned w=rec.retired_w[i],h=rec.retired_h[i];
        size_t bytes=storage_bytes(w,h);
        if(w&&h&&rec.pool_count<RETIRED_POOL_LIMIT&&bytes<=RETIRED_POOL_BYTES-rec.pool_bytes){
            rec.pool[rec.pool_count++]=(struct RetiredStorage){rec.retired[i],(uint16_t)w,(uint16_t)h};
            rec.pool_bytes+=bytes;
            s.stats.work.texture_pool_retained++;
        }else rec.retired[drop++]=rec.retired[i];
    }
    if(drop)gl.DeleteTextures((GLsizei)drop,rec.retired);
}
static GLuint take_retired_storage(int w,int h){
    if(!rec.pool_enabled)return 0;
    for(unsigned i=0;i<rec.pool_count;i++){
        if(rec.pool[i].w==w&&rec.pool[i].h==h){
            GLuint id=rec.pool[i].id;
            rec.pool_bytes-=storage_bytes((unsigned)w,(unsigned)h);
            rec.pool[i]=rec.pool[--rec.pool_count];
            return id;
        }
    }
    return 0;
}
static void replay_reset(int retain) {
    forget_pending_canonical();s.canonical_force=0;
    /* Only record_begin may retain retired images. Abort/close drain
     * everything. No batch from this record can be replayed. */
    release_record_textures(retain);
    rec.nr=0;rec.nv=rec.nb=0;rec.recording=rec.sealed=rec.target=rec.preview_batches=0;
    rec.logo_open=rec.logo_done=0;rec.logo_first=rec.logo_end=0;
    memset(rec.pinned,0,sizeof rec.pinned);
}
static int fail(const char *fmt,...){if(!s.error[0]){va_list a;va_start(a,fmt);vsnprintf(s.error,sizeof s.error,fmt,a);va_end(a);fprintf(stderr,"[rgds-gles] %s\n",s.error);}return 0;}
const char *rgds_gles_error(void){return s.error;}
void rgds_gles_reject_texture(unsigned fmt,unsigned siz,unsigned bytes,unsigned line){
    fail("invalid donor texture fmt=%u siz=%u bytes=%u line=%u",fmt,siz,bytes,line);
}
void rgds_gles_note_texture_cache(unsigned fmt,unsigned siz,unsigned unit,unsigned cms,unsigned cmt,
    unsigned shadow_bytes,unsigned source_bytes,unsigned hit,unsigned avoided_bytes){
    struct RgdsWorkStats *w=&s.stats.work;
    if(hit)w->texture_cache_hits++;else w->texture_cache_misses++;
    if(shadow_bytes){
        if(hit)w->texture_shadow_hits++;else w->texture_shadow_misses++;
    }
    w->texture_lookup_source_bytes+=shadow_bytes?shadow_bytes:source_bytes;
    w->texture_shadow_bytes_avoided+=avoided_bytes;
    w->texture_lookup_fmt[fmt<5?fmt:5]++;
    w->texture_lookup_siz[siz<4?siz:4]++;
    w->texture_lookup_unit[unit<2?unit:2]++;
    w->texture_lookup_wrap[(cms&2)?2:(cms&1)?1:0]++;
    w->texture_lookup_wrap[(cmt&2)?2:(cmt&1)?1:0]++;
}
const char *rgds_gles_renderer(void){return s.ready?(const char*)gl.GetString(GL_RENDERER):NULL;}
struct RgdsRenderStats rgds_gles_stats(void){return s.stats;}
struct RgdsStallSpan rgds_gles_take_shader_stall_window(void){
    struct RgdsStallSpan out=s.shader_stall;
    s.shader_stall=(struct RgdsStallSpan){0};
    return out;
}
static int check(const char *where){GLenum e=gl.GetError();return e==GL_NO_ERROR&&!s.error[0]?1:fail("%s: GLES error 0x%x",where,e);}
static GLuint shader(GLenum kind,const char *src){GLuint sh=gl.CreateShader(kind);GLint ok=0;if(!sh){fail("CreateShader");return 0;}gl.ShaderSource(sh,1,&src,NULL);gl.CompileShader(sh);gl.GetShaderiv(sh,GL_COMPILE_STATUS,&ok);if(!ok){char log[768]={0};gl.GetShaderInfoLog(sh,sizeof log,NULL,log);fail("shader compile: %s",log);gl.DeleteShader(sh);return 0;}return sh;}
static GLuint link_program(GLuint vs,GLuint fs){if(!vs||!fs)return 0;GLuint p=gl.CreateProgram();GLint ok=0;if(!p){fail("CreateProgram");return 0;}gl.AttachShader(p,vs);gl.AttachShader(p,fs);gl.LinkProgram(p);gl.GetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){char log[768]={0};gl.GetProgramInfoLog(p,sizeof log,NULL,log);fail("shader link: %s",log);gl.DeleteProgram(p);return 0;}return p;}
static const char *vsrc=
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
static int append(char *buf,size_t cap,size_t *n,const char *fmt,...){va_list a;va_start(a,fmt);int k=vsnprintf(buf+*n,cap-*n,fmt,a);va_end(a);if(k<0||(size_t)k>=cap-*n)return fail("fragment source overflow");*n+=(size_t)k;return 1;}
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
static int cc9_is_combined(unsigned src){return src==CCS_COMB||src==CCS_COMBA;}
static unsigned cc9_channel(unsigned src,int ch){return ch||src==CCS_COMBA?1u:0u;}
static int cc9_inside(struct Cc9Range r,int mul){
    return r.lo>=(mul?-256:-128)&&r.hi<=(mul?255:383);
}
static struct Cc9Range cc9_range(unsigned src,int ch,int mul,const struct Cc9Range prev[2]){
    if(src==CCS_0)return (struct Cc9Range){0,0};
    if(src==CCS_1)return mul?(struct Cc9Range){-256,-256}:(struct Cc9Range){256,256};
    if(!cc9_is_combined(src))return (struct Cc9Range){0,255};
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
    if(!cc9_is_combined(src))return cc9_src(src,ch);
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
/* Only RDP5 fog and RGB555 accept exact integer colors. Keep the
 * normalized path for continuous/legacy fog. Alpha stays normalized
 * for every test and blender, regardless of RGB representation. */
static int cc9_byte_color(uint32_t flags){
    return RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_COLOR&&(flags&RGDS_SHADER_OPT_CC9)&&
        (!(flags&SHADER_OPT_FOG)||(flags&RGDS_SHADER_OPT_FOG_RDP5))&&
        (flags&(RGDS_SHADER_OPT_RGB555|SHADER_OPT_FOG));
}
/* The final complementary RDP5 blender consumes rounded alpha bytes.
 * For CC9 the combiner already produces those exact integers. Keep
 * bytes through half-integer tests and ordered alpha pattern; exclude
 * the legacy edge comparison and any independently sourced blend
 * factor. The final bypass at 255 and /32 weights remain unchanged. */
static int cc9_byte_alpha(uint32_t flags){
    return RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_ALPHA&&(flags&RGDS_SHADER_OPT_CC9)&&
        (flags&RGDS_SHADER_OPT_BLEND_RDP5)&&
        !(flags&(SHADER_OPT_TEXTURE_EDGE|RGDS_SHADER_OPT_BLEND_FOG_WEIGHT|RGDS_SHADER_OPT_BLEND_SHADE_ALPHA));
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
static unsigned cc9_late_tex_mask(uint64_t key,uint32_t flags){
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
        cc9_byte_alpha(flags)?"":"*(1.0/255.0)");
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
                    cc9_byte_alpha(flags)?"":"*(1.0/255.0)"))return 0;
        }
        prev[0]=next[0];prev[1]=next[1];
    }
    return append(b,cap,n,"combined=clamp(vec4(%s,%s),0.0,255.0)%s;\n",
                  cc9_inside(prev[0],0)?"combined.rgb":"cc9_abd(combined).rgb",
                  cc9_inside(prev[1],0)?"combined.a":"cc9_abd(combined).a",
                  cc9_byte_color(flags)?
                    (cc9_byte_alpha(flags)?"":"*vec4(1.0,1.0,1.0,1.0/255.0)"):
                    (cc9_byte_alpha(flags)?"*vec4(vec3(1.0/255.0),1.0)":"*(1.0/255.0)"));
}
/* RDP5 fog: the primitive register is already a CPU byte; its
 * five-bit weight is invariant for a batch. Shade-derived weights
 * reuse the exact CC9/CC8 rounded byte or the ordered shade byte.
 * Continuous fog and final independent blend weights keep their
 * original normalized representation. */
static int fog_register_weight(uint32_t flags){
    const uint32_t required=SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_FOG_PRIM;
    return RGDS_P2_FOG_WEIGHTS&&(flags&required)==required;
}
static int emit_fog(char *b,size_t cap,size_t *n,uint32_t flags,int reference,const char *shade_blend){
    if(!(flags&SHADER_OPT_FOG))return 1;
    if(!(flags&RGDS_SHADER_OPT_FOG_RDP5))
        return append(b,cap,n,"combined.rgb=mix(combined.rgb,fog.rgb,clamp(%s,0.0,1.0));\n",flags&RGDS_SHADER_OPT_FOG_PRIM?"fog.a":shade_blend);
    if(fog_register_weight(flags)){
        if(!append(b,cap,n,"float fa=fog.a;\n"))return 0;
    }else if(RGDS_P2_FOG_WEIGHTS&&!(flags&RGDS_SHADER_OPT_FOG_PRIM)&&(reference||(flags&RGDS_SHADER_OPT_SHADE_PATTERN))){
        if(!append(b,cap,n,"float fa=floor(%s/8.0);\n",
            flags&RGDS_SHADER_OPT_SHADE_PATTERN?"shade_blend_byte":"bs.a"))return 0;
    }else if(!append(b,cap,n,"float fa=floor(floor(clamp(%s,0.0,1.0)*255.0+0.5)/8.0);\n",
        flags&RGDS_SHADER_OPT_FOG_PRIM?"fog.a":shade_blend))return 0;
    if(cc9_byte_color(flags))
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
static int frag_src(char *b,size_t cap,uint64_t key,uint32_t flags){size_t n=0;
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
    int byte_alpha=cc9_byte_alpha(flags);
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
    unsigned late=cc9_late_tex_mask(key,flags);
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
        if(!append(b,cap,&n,cc9_byte_color(flags)?"combined.rgb=rgb555_bytes(uvec3(combined.rgb),%d);\n":"combined.rgb=rgb555(combined.rgb,%d);\n",RGDS_H))return 0;
    }else if(cc9_byte_color(flags)&&!append(b,cap,&n,"combined.rgb*=1.0/255.0;\n"))return 0;
    /* Exact same alpha/discard/depth/blend semantics. The compiler can
     * remove RGB-only arithmetic and texture samples; alpha-dependent
     * work stays live. Diagnostic output is intentionally not faithful. */
    if(flags&RGDS_SHADER_OPT_PROBE_FLAT_RGB)
        return append(b,cap,&n,"outcol=vec4(vec3(0.5),combined.a);}\n");
    return append(b,cap,&n,"outcol=combined;}\n");
}
#ifdef RGDS_HOST_SHADER_AUDIT
/* The test executable alone enables this diagnostic. Dump generated
 * GLSL and actual linked metadata, never game textures or assets.
 * A separate test process has one context and an empty output dir. */
static FILE *audit_file(const char *name,const char *mode){
    char path[4096];
    int n=snprintf(path,sizeof path,"%s/%s",audit_dir,name);
    if(n<0||(size_t)n>=sizeof path)abort();
    FILE *fp=fopen(path,mode);if(!fp){perror(path);abort();}return fp;
}
static void audit_link(const struct ShaderProgram *p,const char *src){
    if(!audit_dir)return;
    unsigned slot=(unsigned)(p-s.prog);char name[80];
    snprintf(name,sizeof name,"%016llx-%08x.frag",(unsigned long long)p->key,(unsigned)p->flags);
    FILE *fp=audit_file(name,"wb");size_t n=strlen(src);
    if(fwrite(src,1,n,fp)!=n||fclose(fp))abort();
    audit[slot].source_bytes=(unsigned)n;
}
static void audit_filter(const struct ShaderProgram *p,int a,int b){
    if(!audit_dir)return;
    unsigned slot=(unsigned)(p-s.prog);
    if(a<0||a>3||b<0||b>3)abort();
    audit[slot].filter[0]=(unsigned)a;audit[slot].filter[1]=(unsigned)b;
}
static int scaled_edge(int64_t edge,int source,int target);
/* Host-only per-submission bound. A full target per triangle is the
 * fallback when scissor inputs are extreme. This never estimates
 * projected geometry, clip-W behavior or occlusion. */
static uint64_t audit_scissor_area(const int *r,int width,int height){
    if(!r)return (uint64_t)width*height;
    if(r[0]<-32768||r[0]>32768||r[1]<-32768||r[1]>32768||
       r[2]<0||r[2]>32768||r[3]<0||r[3]>32768)return (uint64_t)width*height;
    int x0=scaled_edge(r[0],RGDS_W,width),y0=scaled_edge(r[1],RGDS_H,height);
    int x1=scaled_edge((int64_t)r[0]+r[2],RGDS_W,width);
    int y1=scaled_edge((int64_t)r[1]+r[3],RGDS_H,height);
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>width)x1=width;
    if(y1>height)y1=height;
    return x1>x0&&y1>y0?(uint64_t)(x1-x0)*(y1-y0):0;
}
static void audit_draw(const struct ShaderProgram *p,enum RgdsWorkTarget target,uint64_t tris,
                       const int *scissor,int natural_depth,int depthmask,int blending){
    if(!audit_dir)return;
    struct HostShaderAudit *a=&audit[p-s.prog];
    unsigned f0=p->sampler_loc[0]>=0?a->filter[0]:0;
    unsigned f1=p->sampler_loc[1]>=0?a->filter[1]:0;
    a->draws++;a->triangles+=tris;a->filter_pairs|=1u<<(4u*f0+f1);
    int width=target==RGDS_WORK_UPPER&&upper_selected?upper_selected->width:RGDS_W;
    int height=target==RGDS_WORK_UPPER&&upper_selected?upper_selected->height:RGDS_H;
    a->pixel_bound+=(uint64_t)width*height*tris;
    a->scissor_bound+=audit_scissor_area(scissor,width,height)*tris;
    a->early_depth+=!!natural_depth;a->depth_writes+=!!depthmask;a->blended+=!!blending;
}
static void audit_close(void){
    if(!audit_dir)return;
    FILE *fp=audit_file("census.jsonl","w");
    for(unsigned i=0;i<s.np;i++){
        const struct ShaderProgram *p=&s.prog[i];
        const struct HostShaderAudit *a=&audit[i];
        unsigned live=(p->sampler_loc[0]>=0?1u:0u)|(p->sampler_loc[1]>=0?2u:0u);
        unsigned uniforms=(p->prim>=0)+(p->env>=0)+(p->fog>=0)+(p->lod>=0)+(p->plod>=0)+
            (p->filter0>=0)+(p->filter1>=0)+(p->blend>=0)+(p->dither>=0)+(p->dither_width>=0)+
            (p->alpha_ref>=0)+(p->blend_weight>=0)+(p->decal_slope>=0);
        if(fprintf(fp,"{\"key\":\"%016llx\",\"flags\":\"%08x\",\"live_samplers\":%u,\"active_material_uniforms\":%u,\"late_tex_mask\":%u,\"source_bytes\":%u,\"draws\":%llu,\"triangles\":%llu,\"full_target_triangle_pixel_bound\":%llu,\"scissor_triangle_pixel_bound\":%llu,\"natural_early_depth_draws\":%llu,\"depth_write_draws\":%llu,\"blended_draws\":%llu,\"filter_pairs\":%u}\n",
            (unsigned long long)p->key,(unsigned)p->flags,live,uniforms,cc9_late_tex_mask(p->key,p->flags),
            a->source_bytes,(unsigned long long)a->draws,(unsigned long long)a->triangles,
            (unsigned long long)a->pixel_bound,(unsigned long long)a->scissor_bound,
            (unsigned long long)a->early_depth,(unsigned long long)a->depth_writes,(unsigned long long)a->blended,a->filter_pairs)<0)abort();
    }
    if(fclose(fp))abort();
    audit_dir=NULL;
}
#endif
static struct ShaderProgram *lookup(uint64_t k,uint32_t f){
    unsigned probes=0,slot=0;
    s.stats.shader_lookup_requests++;
#if RGDS_P2_SHADER_INDEX
    slot=rgds_shader_index_find(&s.shader_index,k,f,&probes);
#else
    for(unsigned i=0;i<s.np;i++){
        probes++;
        if(s.prog[i].key==k&&s.prog[i].flags==f){slot=i+1u;break;}
    }
#endif
    s.stats.shader_lookup_probes+=probes;
    if(!slot)return NULL;
    s.stats.shader_lookup_hits++;
    return &s.prog[slot-1u];
}
/* During the immutable recording walk, these setters update CPU-side
 * logical state only. Real resource operations (shader creation, upload,
 * sampler changes) still reach GLES. Each replay pose installs its state. */
static int defer_record(unsigned calls){
    if(!rec.recording)return 0;
    s.stats.record_deferred_calls+=calls;return 1;
}
static void load(struct ShaderProgram *p){s.current=p;if(p&&!defer_record(1))gl.UseProgram(p->id);}
static void unload(struct ShaderProgram *p){(void)p;s.current=NULL;}
static uint64_t shader_now_ns(void){
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)||t.tv_sec<0)return 0;
    return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;
}
static struct ShaderProgram *new_shader(uint64_t k,uint32_t f){struct ShaderProgram *p=lookup(k,f);if(p){load(p);return p;}if(s.np>=SHADER_LIMIT||f&~(31u|RGDS_SHADER_OPT_KEEP_COLOR|RGDS_SHADER_OPT_FOG_PRIM|RGDS_SHADER_OPT_RGB555|RGDS_SHADER_OPT_CC8_REFERENCE|RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_COVERAGE32|RGDS_SHADER_OPT_ALPHA_DITHER|RGDS_SHADER_OPT_ALPHA_CVG_ONE|RGDS_SHADER_OPT_BLEND_FOG_WEIGHT|RGDS_SHADER_OPT_BLEND_SHADE_ALPHA|RGDS_SHADER_OPT_DECAL_COMPARE|RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_AFFINE_UV|RGDS_SHADER_OPT_BLEND_RDP5|RGDS_SHADER_OPT_MID_TEXEL|RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_ALPHA_INVERT|RGDS_SHADER_OPT_ALPHA_BAYER|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_COPY_ALPHA|RGDS_SHADER_OPT_SHADE_PATTERN|RGDS_SHADER_OPT_DEPTH_ONLY|RGDS_SHADER_OPT_PROBE_FLAT_RGB|RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED)){fail("shader key capacity or flags");return NULL;}uint64_t begin=shader_now_ns();char b[8192];if(!frag_src(b,sizeof b,k,f))return NULL;GLuint fs=shader(GL_FRAGMENT_SHADER,b);GLuint id=link_program(s.vs,fs);if(fs)gl.DeleteShader(fs);if(!id)return NULL;
#if RGDS_P2_SHADER_INDEX
    if(!rgds_shader_index_add(&s.shader_index,k,f,s.np+1u)){
        gl.DeleteProgram(id);fail("shader index insertion");return NULL;
    }
#endif
    p=&s.prog[s.np++];*p=(struct ShaderProgram){.key=k,.flags=f,.id=id};
    s.stats.shader_program_creates++;
#define LOC(field,name) p->field=gl.GetUniformLocation(id,name)
    LOC(prim,"prim");LOC(env,"env");LOC(fog,"fog");LOC(lod,"lod");LOC(plod,"plod");LOC(filter0,"filter0");LOC(filter1,"filter1");LOC(blend,"blending");LOC(pose,"replay_pose");LOC(dither,"rdp_dither");LOC(dither_width,"rdp_width");LOC(alpha_ref,"alpha_ref");LOC(blend_weight,"blend_weight");LOC(decal_slope,"decal_slope");
#undef LOC
    p->sampler_loc[0]=gl.GetUniformLocation(id,"tex0");p->sampler_loc[1]=gl.GetUniformLocation(id,"tex1");
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_link(p,b);
#endif
    s.current=p;gl.UseProgram(id);
    gl.Uniform1i(p->sampler_loc[0],0);gl.Uniform1i(p->sampler_loc[1],1);
    if(p->decal_slope>=0)gl.Uniform1i(gl.GetUniformLocation(id,"decal_depth"),2);
    uint64_t end=shader_now_ns();
    if(begin&&end>=begin){
        s.stats.work.shader_create_ns+=end-begin;s.stats.work.shader_create_timed++;
        rgds_stall_note(&s.shader_stall,begin,end,0,0,0);
    }else{
        s.stats.work.shader_create_clock_invalid++;
        rgds_stall_note(&s.shader_stall,1,0,0,0,0);
    }
    return p;
}
static void shader_info(struct ShaderProgram *p,uint8_t *n,bool used[2]){*n=1;used[0]=p&&(p->flags&SHADER_OPT_TEX0);used[1]=p&&(p->flags&SHADER_OPT_TEX1);}
static void constants(const struct GfxCombineConsts *c){if(c)s.cc=*c;}
/* Count exact submissions without introducing GL queries or sync. */
static void work_bind_fbo(GLenum target,GLuint id){
    gl.BindFramebuffer(target,id);
    s.stats.work.fbo_binds++;
    if(target==GL_READ_FRAMEBUFFER)s.stats.work.fbo_read_binds++;
}
static void work_attach(GLenum target,GLenum attachment,GLenum textarget,GLuint texture,GLint level){
    gl.FramebufferTexture2D(target,attachment,textarget,texture,level);
    s.stats.work.fbo_attachments++;
}
static GLenum work_check_fbo(GLenum target){
    s.stats.work.fbo_checks++;
    return gl.CheckFramebufferStatus(target);
}
static void work_read(GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,void *pixels){
    gl.ReadPixels(x,y,w,h,format,type,pixels);
    s.stats.work.read_calls++;
    if(w>0&&h>0&&format==GL_RGBA&&type==GL_UNSIGNED_BYTE)
        s.stats.work.read_rgba_bytes+=(uint64_t)w*(uint64_t)h*4u;
}
static void work_clear(enum RgdsWorkTarget target){
    gl.Clear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    s.stats.work.pass_clears[target]++;
}
static void bind(unsigned unit,GLuint t){gl.ActiveTexture(GL_TEXTURE0+unit);gl.BindTexture(GL_TEXTURE_2D,t);}
static void init_tex(GLuint t,int w,int h,const void *data){bind(0,t);gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);gl.TexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);}
static void free_upper_target(struct UpperTarget *target){
    gl.DeleteFramebuffers(1,&target->fbo);
    gl.DeleteTextures(1,&target->color);
    gl.DeleteTextures(1,&target->depth);
    *target=(struct UpperTarget){0};
}
/* Prepare an inactive target without changing what is drawn. Apply only
 * selects it after the settings file has been written successfully. */
int rgds_gles_prepare_resolution(int preset,int width,int height){
    static const int sizes[4][2]={{320,240},{480,360},{640,480},{1024,768}};
    if(!s.ready||s.frame||rec.recording||preset<0||preset>3||s.error[0])return 0;
    if(width!=sizes[preset][0]||height!=sizes[preset][1])return 0;
    if(!preset)return 1;
    struct UpperTarget *target=&upper_targets[preset-1];
    if(target->fbo)return target->width==width&&target->height==height&&target->color&&target->depth;
    GLint fb,read_fb,active,tex;
    gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);
    gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read_fb);
    gl.GetIntegerv(GL_ACTIVE_TEXTURE,&active);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.GetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
    /* Inactive storage is a transaction. A zero name or failed
     * stage must never be bound/attached, especially framebuffer 0.
     * Do not publish even a partial target to the persistent array. */
    struct UpperTarget pending={.width=width,.height=height};
    GLenum status=0,error=gl.GetError();
    if(error!=GL_NO_ERROR)goto restore;
    gl.GenTextures(1,&pending.color);
    error=gl.GetError();
    if(!pending.color||error!=GL_NO_ERROR)goto restore;
    init_tex(pending.color,width,height,NULL);
    error=gl.GetError();
    if(error!=GL_NO_ERROR)goto restore;
    gl.GenTextures(1,&pending.depth);
    error=gl.GetError();
    if(!pending.depth||error!=GL_NO_ERROR)goto restore;
    bind(0,pending.depth);
    gl.TexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,width,height,0,
                GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    error=gl.GetError();
    if(error!=GL_NO_ERROR)goto restore;
    gl.GenFramebuffers(1,&pending.fbo);
    error=gl.GetError();
    if(!pending.fbo||error!=GL_NO_ERROR)goto restore;
    work_bind_fbo(GL_FRAMEBUFFER,pending.fbo);
    work_attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,pending.color,0);
    work_attach(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,pending.depth,0);
    status=work_check_fbo(GL_FRAMEBUFFER);
    error=gl.GetError();
restore:;
    /* Consume remaining errors from a failed allocation sequence
     * before distinguishing restoration failure. Bound the drain. */
    int drained=0;
    for(unsigned i=0;i<8;i++){
        GLenum extra=gl.GetError();
        if(extra==GL_NO_ERROR){drained=1;break;}
        if(error==GL_NO_ERROR)error=extra;
    }
    work_bind_fbo(GL_DRAW_FRAMEBUFFER,(GLuint)fb);
    work_bind_fbo(GL_READ_FRAMEBUFFER,(GLuint)read_fb);
    bind(0,(GLuint)tex);
    gl.ActiveTexture((GLenum)active);
    GLenum restore_error=gl.GetError();
    if(drained&&restore_error==GL_NO_ERROR&&status==GL_FRAMEBUFFER_COMPLETE&&error==GL_NO_ERROR&&
       pending.fbo&&pending.color&&pending.depth){
        *target=pending;return 1;
    }
    free_upper_target(&pending);
    if(!drained||restore_error!=GL_NO_ERROR||gl.GetError()!=GL_NO_ERROR)
        return fail("upper target rollback failed");
    fprintf(stderr,"[rgds-gles] upper resolution %d unavailable: framebuffer=0x%x GLES=0x%x\n",
            preset,status,error);
    return 0;
}
void rgds_gles_select_resolution(int preset){
    /* The settings transaction first validates/prepares the target and
     * only then commits selection. Defend direct callers, too. Never
     * point at absent storage, alter an in-progress draw or publish a
     * newly allocated but unrendered image to the compositor. */
    if(!s.ready||s.frame||rec.recording||preset<0||preset>3||s.error[0]||
       (preset&&(!upper_targets[preset-1].fbo||!upper_targets[preset-1].color||!upper_targets[preset-1].depth))){
        fprintf(stderr,"[rgds-gles] resolution selection rejected: preset=%d\n",preset);
        return;
    }
    upper_selected=preset?&upper_targets[preset-1]:NULL;
}
static GLuint allocate_texture_name(void){
    GLuint id=0;gl.GenTextures(1,&id);
    int ok=check("generate texture name");
    if(!id||!ok){
        if(id)gl.DeleteTextures(1,&id);
        fail("texture name allocation");return 0;
    }
    return id;
}
static uint32_t new_texture(void){
    if(!s.ready||s.error[0])return UINT32_MAX;
    if(s.nt>=TEX_LIMIT){fail("texture capacity");return UINT32_MAX;}
    GLuint id=allocate_texture_name();if(!id)return UINT32_MAX;
    unsigned i=s.nt++;
    s.tex[i]=(struct Tex){.id=id};
    return i;
}
static void select_tex(int tile,uint32_t id){if(tile<0||tile>1||id>=s.nt){fail("invalid texture selection");return;}s.selected[tile]=id;struct Tex *t=&s.tex[id];s.tile_sampler[tile]=(struct TileSampler){t->filter,t->cms,t->cmt};if(!defer_record(2))bind((unsigned)tile,t->id);}
static int last_tile=0;
static void select_tile(int tile,uint32_t id){if(s.error[0])return;select_tex(tile,id);if(tile==0||tile==1)last_tile=tile;}
static void upload(uint8_t *rgba,int w,int h){
    if(s.error[0])return;
    if(!rgba||w<=0||h<=0||w>4096||h>4096||s.selected[last_tile]>=s.nt){
        fail("invalid texture upload");return;
    }
    unsigned slot=s.selected[last_tile];
    struct Tex *t=&s.tex[slot];
    /* A sealed record remains immutable until the next record or abort.
     * Allocate and populate a new generation before publishing it. */
    int pinned=(rec.recording||rec.sealed)&&rec.pinned[slot]==t->id;
    if(pinned&&rec.nr>=REC_RETIRED_LIMIT){fail("replay texture version capacity");return;}
    GLuint reused=pinned?take_retired_storage(w,h):0;
    GLuint id=pinned?(reused?reused:allocate_texture_name()):t->id;
    if(!id){fail("missing texture object");return;}
    bind(last_tile,id);
    if(pinned){
        gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,(t->cms&2)?GL_CLAMP_TO_EDGE:(t->cms&1)?GL_MIRRORED_REPEAT:GL_REPEAT);
        gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,(t->cmt&2)?GL_CLAMP_TO_EDGE:(t->cmt&1)?GL_MIRRORED_REPEAT:GL_REPEAT);
    }
    gl.PixelStorei(GL_UNPACK_ALIGNMENT,1);
    const int subimage=reused||(!pinned&&t->w==w&&t->h==h);
    if(subimage)gl.TexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    else gl.TexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    if(!check("texture upload")){
        if(pinned)gl.DeleteTextures(1,&id);
        return;
    }
    if(pinned){
        rec.retired[rec.nr]=t->id;
        if(rec.pool_enabled){
            rec.retired_w[rec.nr]=(uint16_t)t->w;
            rec.retired_h[rec.nr]=(uint16_t)t->h;
        }
        rec.nr++;
        if(t->w==w&&t->h==h)s.stats.work.texture_same_size_renames++;
        t->id=id;
    }
    t->w=w;t->h=h;
    uint64_t bytes=(uint64_t)w*(uint64_t)h*4u;
    s.stats.work.texture_uploads++;
    s.stats.work.texture_bytes+=bytes;
    if(w<=32&&h<=32){s.stats.work.texture_small_uploads++;s.stats.work.texture_small_bytes+=bytes;}
    if((w&(w-1))||(h&(h-1))){s.stats.work.texture_npot_uploads++;s.stats.work.texture_npot_bytes+=bytes;}
    if(reused){s.stats.work.texture_pool_reuses++;s.stats.work.texture_pool_reuse_bytes+=bytes;}
    if(subimage)s.stats.work.texture_subimages++;
    else s.stats.work.texture_images++;
    if(pinned)s.stats.work.texture_renames++;
}
static GLint wrap(unsigned x){return (x&2)?GL_CLAMP_TO_EDGE:(x&1)?GL_MIRRORED_REPEAT:GL_REPEAT;}
/* GLES texture storage and sampling are separate. Preserve API
 * reselect defaults per slot, but snapshot the effective sampler per tile.
 * All physical samplers use NEAREST; the shader implements RDP 3-point. */
static unsigned wrap_index(unsigned x){return (x&2)?2u:(x&1)?1u:0u;}
static void bind_sampler(unsigned unit,unsigned cms,unsigned cmt){
    gl.BindSampler(unit,s.samplers[wrap_index(cms)*3+wrap_index(cmt)]);
}
static void sampler(int unit,bool linear,uint32_t cms,uint32_t cmt){
    if(s.error[0])return;
    if(unit<0||unit>1||s.selected[unit]>=s.nt){fail("invalid sampler selection");return;}
    struct Tex *t=&s.tex[s.selected[unit]];
    t->filter=linear;t->cms=cms;t->cmt=cmt;
    s.tile_sampler[unit]=(struct TileSampler){linear,cms,cmt};
}
static void enable(GLenum e,int v){if(v)gl.Enable(e);else gl.Disable(e);}
/* Miyoo gfx_tri.c uses 2 * resolution_scale * (abs(dz/dx)+abs(dz/dy)).
 * GLES polygon offset uses the implementation's maximum depth slope and a
 * constant depth-buffer unit term. Use a conservative 2-pixel slope at
 * canonical 320x240, scaled for the actual render target. Do not import
 * the RDP's compressed Z18 constant into D24 or widen depth-writing draws.
 * This is an opt-in approximation, not RDP DZ/coverage emulation. */
static float decal_factor(int enabled,int test,int write,int decal_mode,int is_preview,
                          const struct UpperTarget *upper){
    if(!enabled||!test||write||!decal_mode||is_preview)return -1.0f;
    float scale=upper?(float)upper->width/RGDS_W:1.0f;
    return -2.0f*(scale>1.0f?scale:1.0f);
}
/* RDP DEC tolerance affects the comparison, not the stored Z. GLES
 * polygon offset changes both. Restrict it to the normal read-only decal
 * modes (all SDK DEC modes use Z_CMP without Z_UPD). For a custom
 * depth-writing DEC mode, use the unbiased, strict GLES comparison;
 * exact DEC comparison plus unbiased writes needs a different backend. */
static int decal_offset_active(int test,int write,int mode){
    return test&&!write&&mode;
}
/* Only an actually enabled KEEP blend is depth-only. The same
 * logical program with blending off still writes normal color. Keep
 * donor shader identity and record texture generations unchanged. */
static int depth_only_draw(uint32_t flags,int blending){
    return RGDS_P2_DEPTH_ONLY&&blending&&(flags&RGDS_SHADER_OPT_KEEP_COLOR);
}
#if RGDS_P2_DRAW_VARIANTS
/* Positive-only cache of exact derived program identities. Never cache
 * a miss or the optional-capacity fallback: a different path may later
 * create that program. The base key and every flag remain unchanged.
 * No GL state or uniform values are cached here. */
static struct ShaderProgram *resolve_draw_variant(struct ShaderProgram *p,uint32_t flags,int create){
    if(flags==p->flags)return p;
    unsigned added=flags^p->flags;
    unsigned slot=(!!(added&RGDS_SHADER_OPT_DECAL_COMPARE))|
                  ((!!(added&RGDS_SHADER_OPT_DEPTH_ONLY))<<1);
    if(!slot||(added&~(RGDS_SHADER_OPT_DECAL_COMPARE|RGDS_SHADER_OPT_DEPTH_ONLY))){
        fail("invalid derived shader flags");return NULL;
    }
    s.stats.work.draw_variant_requests++;
    struct ShaderProgram *v=p->draw_variant[slot-1];
    if(v){s.stats.work.draw_variant_hits++;return v;}
    v=lookup(p->key,flags);
    if(!v&&create){v=new_shader(p->key,flags);s.current=p;}
    if(v)p->draw_variant[slot-1]=v;
    return v;
}
#endif
static struct ShaderProgram *draw_program(struct ShaderProgram *p,int test,int write,int mode,int blending){
    uint32_t flags=p->flags;
    if(RGDS_P195_DECAL_COMPARE_ENABLED&&decal_offset_active(test,write,mode))
        flags|=RGDS_SHADER_OPT_DECAL_COMPARE;
#if RGDS_P2_DRAW_VARIANTS
    if(depth_only_draw(flags,blending)){
        struct ShaderProgram *v=resolve_draw_variant(p,flags|RGDS_SHADER_OPT_DEPTH_ONLY,
                                                    s.np<SHADER_LIMIT*3u/4u);
        if(v||s.error[0])return v;
    }
    return resolve_draw_variant(p,flags,1);
#else
    /* Original indexed lookup path for isolated reference comparison. */
    if(depth_only_draw(flags,blending)&&
       (lookup(p->key,flags|RGDS_SHADER_OPT_DEPTH_ONLY)||s.np<SHADER_LIMIT*3u/4u))
        flags|=RGDS_SHADER_OPT_DEPTH_ONLY;
    if(flags==p->flags)return p;
    struct ShaderProgram *variant=lookup(p->key,flags);
    if(!variant){variant=new_shader(p->key,flags);s.current=p;}
    return variant;
#endif
}
/* Priority: KEEP, DEC, blend, cutout, opaque. Reject/fog/two live
 * samplers are independent traits, not proof of fragment invocations. */
static void note_geometry(const struct ShaderProgram *p,int blending,
                          enum RgdsWorkTarget target,GLsizei count,
                          int depthtest,int depthmask,const int *scissor){
    uint32_t f=p->flags;
    int reject=!!(f&(SHADER_OPT_TEXTURE_EDGE|RGDS_SHADER_OPT_ALPHA_THRESHOLD|
        RGDS_SHADER_OPT_ALPHA_DITHER|RGDS_SHADER_OPT_COVERAGE32|
        RGDS_SHADER_OPT_COPY_ALPHA|RGDS_SHADER_OPT_DECAL_COMPARE));
    enum RgdsWorkClass cls=blending&&(f&RGDS_SHADER_OPT_KEEP_COLOR)?RGDS_WORK_KEEP:
        (f&RGDS_SHADER_OPT_DECAL_COMPARE)?RGDS_WORK_DECAL:
        blending?RGDS_WORK_BLEND:reject?RGDS_WORK_CUTOUT:RGDS_WORK_OPAQUE;
    uint64_t tris=(uint64_t)count/3u;
    struct RgdsWorkStats *w=&s.stats.work;
    w->target_draws[target]++;w->target_triangles[target]+=tris;
    /* All material shaders have no explicit depth output, image
     * stores, atomics or stencil side effects. This class may use
     * ordinary early depth rejection; actual Panfrost scheduling is
     * unknown. Do not force early_fragment_tests or add a depth pass. */
    int natural_depth=depthtest&&!reject;
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_draw(p,target,tris,scissor,natural_depth,depthmask,blending);
#else
    (void)scissor;
#endif
    w->material_draws[cls]++;w->material_triangles[cls]+=tris;
    if(natural_depth)w->early_depth_candidate_draws++;
    if(depthmask)w->depth_write_draws++;
    if(f&RGDS_SHADER_OPT_COVERAGE32)w->coverage_draws++;
    if(p->sampler_loc[0]>=0&&p->sampler_loc[1]>=0){
        w->dual_sampler_draws++;
        if(blending)w->dual_sampler_blend_draws++;
    }
    if(f&SHADER_OPT_FOG)w->fog_draws++;
    if(reject)w->discard_draws++;
    /* Optional first-seen descriptors, not frequencies. No addresses,
     * asset bytes, extra draws, or unbounded trace. */
    if(s.material_trace){
        unsigned slot=(unsigned)(p-s.prog);
        uint32_t bit=1u<<((unsigned)target*RGDS_WORK_CLASSES+(unsigned)cls);
        if(!(s.material_trace_seen[slot]&bit)){
            s.material_trace_seen[slot]|=bit;
            if(s.material_trace_lines<128u){
                fprintf(stderr,"[p2-material-trace] key=%016llx flags=%08x target=%u class=%u live_samplers=%u\n",
                    (unsigned long long)p->key,(unsigned)p->flags,(unsigned)target,(unsigned)cls,
                    (unsigned)((p->sampler_loc[0]>=0?1:0)|(p->sampler_loc[1]>=0?2:0)));
                s.material_trace_lines++;
            }else if(s.material_trace_lines==128u){
                fprintf(stderr,"[p2-material-trace] truncated=1 limit=128\n");
                s.material_trace_lines++;
            }
        }
    }
}
static void draw_geometry(const struct ShaderProgram *p,int blending,enum RgdsWorkTarget target,GLint first,GLsizei count,
                          int depthtest,int depthmask,const int *scissor){
    uint32_t flags=p->flags;
    int masked=depth_only_draw(flags,blending);
    /* GL_ZERO,GL_ONE preserves every destination RGBA component in the
     * existing normalized targets. Mask all four components instead.
     * Keep the real depth test/write and shader discard, never reorder.
     * Scope the mask to this draw: clears, composition, preview and
     * subsequent ordinary batches cannot inherit it. */
    if(masked)gl.ColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    gl.DrawArrays(GL_TRIANGLES,first,count);
    note_geometry(p,blending,target,count,depthtest,depthmask,scissor);
    if(masked){
        gl.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        s.stats.depth_only_draws++;s.stats.depth_only_triangles+=(uint64_t)count/3u;
    }
}
/* A depth texture cannot be sampled while attached to the DRAW FBO.
 * A second FBO attaches only the existing color texture. The original
 * depth is read-only during this run, with no copy, extra draw or CPU
 * readback. Ordered transitions return to the original color+depth FBO
 * before any depth-writing draw, clear, preview capture or composition. */
static void end_decal_target(void){
    if(!s.decal_active)return;
    work_bind_fbo(GL_FRAMEBUFFER,s.decal_original);
    bind(2,0);gl.BindSampler(2,0);gl.ActiveTexture(GL_TEXTURE0);
    s.decal_active=0;s.stats.decal_target_exits++;
}
/* Only upper presentation depth dies at the end of an entire pass.
 * Each subsequent upper pass clears depth before drawing. DEC may sample
 * that depth within this pass, so discard only after every DEC draw has
 * completed and its color-only alias has been closed. Never discard
 * canonical or preview depth, or any color attachment. GLES3 core;
 * permits tile drivers to avoid writing a dead attachment to memory. */
static void discard_upper_depth(const struct UpperTarget *upper){
    if(RGDS_P2_DISCARD_UPPER_DEPTH&&!s.keep_upper_depth&&upper){
        const GLenum dead=GL_DEPTH_ATTACHMENT;
        gl.InvalidateFramebuffer(GL_FRAMEBUFFER,1,&dead);
        s.stats.upper_depth_discards++;
    }
}
static int select_decal_target(uint32_t flags,const struct UpperTarget *upper,int is_preview){
    if(!(flags&RGDS_SHADER_OPT_DECAL_COMPARE)){end_decal_target();return 1;}
    GLuint color=is_preview?preview.color:upper?upper->color:s.top;
    GLuint depth=is_preview?preview.depth:upper?upper->depth:s.depth;
    GLuint original=is_preview?preview.fbo:upper?upper->fbo:s.fbo;
    if(s.decal_active&&s.decal_original==original)return 1;
    end_decal_target();
    if(RGDS_P2_DECAL_ALIASES){
        /* UpperTarget pointers always refer to the three fixed slots.
         * Each slot's images are created once and never resized in
         * place. The aliases die before those images at context close. */
        unsigned slot=is_preview?1u:upper?2u+(unsigned)(upper-upper_targets):0u;
        if(slot>=sizeof s.decal_aliases/sizeof s.decal_aliases[0])
            return fail("invalid decal alias slot");
        GLuint alias=s.decal_aliases[slot];
        if(!alias){
            gl.GenFramebuffers(1,&alias);
            if(!alias)return fail("decal alias allocation");
            work_bind_fbo(GL_FRAMEBUFFER,alias);
            work_attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
            s.stats.decal_attachment_updates++;s.stats.decal_completeness_checks++;
            GLenum complete=work_check_fbo(GL_FRAMEBUFFER);
            if(complete!=GL_FRAMEBUFFER_COMPLETE||!check("decal alias allocation")){
                work_bind_fbo(GL_FRAMEBUFFER,original);
                gl.DeleteFramebuffers(1,&alias);
                return fail("incomplete decal alias framebuffer");
            }
            s.decal_aliases[slot]=alias;s.stats.decal_alias_creates++;
        }else work_bind_fbo(GL_FRAMEBUFFER,alias);
    }else{
        if(!s.decal_fbo)gl.GenFramebuffers(1,&s.decal_fbo);
        if(!s.decal_fbo)return fail("decal color-only framebuffer allocation");
        work_bind_fbo(GL_FRAMEBUFFER,s.decal_fbo);
        if(s.decal_color!=color){
            work_attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
            s.stats.decal_attachment_updates++;s.stats.decal_completeness_checks++;
            if(work_check_fbo(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
                work_bind_fbo(GL_FRAMEBUFFER,original);
                return fail("incomplete decal color-only framebuffer");
            }
            s.decal_color=color;
        }
    }
    /* Upper D24 storage has no mip chain; use an existing complete
     * nearest/clamp sampler independently of the texture defaults. */
    bind(2,depth);gl.BindSampler(2,s.samplers[8]);gl.ActiveTexture(GL_TEXTURE0);
    s.decal_original=original;s.decal_active=1;s.stats.decal_target_entries++;
    return check("decal color-only target");
}
/* Depth write can be enabled independently of compare in the N64. */
static void apply_depth(void){
    if(defer_record(5))return;
    enable(GL_DEPTH_TEST,s.depthtest||s.depthmask);
    gl.DepthFunc(s.depthtest?GL_LEQUAL:GL_ALWAYS);
    gl.DepthMask(s.depthmask);
    enable(GL_POLYGON_OFFSET_FILL,!RGDS_P195_DECAL_COMPARE_ENABLED&&decal_offset_active(s.depthtest,s.depthmask,s.decal));
    gl.PolygonOffset(decal_factor(s.vanishing_paths,s.depthtest,s.depthmask,s.decal,0,NULL),-1.0f);
}
static void depth_test(bool v){s.depthtest=v;apply_depth();}
static void depth_mask(bool v){s.depthmask=v;apply_depth();}
static void decal(bool v){s.decal=v;apply_depth();}
static void blend_factors(uint32_t flags){
    if(flags&RGDS_SHADER_OPT_KEEP_COLOR)gl.BlendFunc(GL_ZERO,GL_ONE);
    else gl.BlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}
static void blend(bool v){s.blend=v;if(defer_record(2))return;enable(GL_BLEND,v);blend_factors(s.current?s.current->flags:0);}
static void viewport(int x,int y,int w,int h){if(w<0||h<0){fail("invalid viewport");return;}s.vp[0]=x;s.vp[1]=y;s.vp[2]=w;s.vp[3]=h;if(!defer_record(1))gl.Viewport(x,y,w,h);}
static void scissor(int x,int y,int w,int h){if(w<0||h<0){fail("invalid scissor");return;}s.sc[0]=x;s.sc[1]=y;s.sc[2]=w;s.sc[3]=h;s.sc_on=1;if(!defer_record(2)){gl.Enable(GL_SCISSOR_TEST);gl.Scissor(x,y,w,h);}}
static bool z01(void){return false;}
static void layout(GLuint vao,GLuint vbo){gl.BindVertexArray(vao);gl.BindBuffer(GL_ARRAY_BUFFER,vbo);for(unsigned i=0;i<3;i++){gl.EnableVertexAttribArray(i);gl.VertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,13*sizeof(float),(void*)(uintptr_t)(i*4*sizeof(float)));}}
static void uniform_color(GLint loc,const uint8_t *c){gl.Uniform4f(loc,c[0]/255.f,c[1]/255.f,c[2]/255.f,c[3]/255.f);}
static void uniform_cc_color(const struct ShaderProgram *p,GLint loc,const uint8_t *c){
    if(RGDS_P2_CC9_SPECIALIZE&&(p->flags&RGDS_SHADER_OPT_CC9))gl.Uniform4f(loc,c[0],c[1],c[2],c[3]);
    else uniform_color(loc,c);
}
/* Byte RGB and CPU prequantized primitive-fog weight are independent.
 * The final blend_weight uniform is still computed from the raw register. */
static void uniform_fog_color(const struct ShaderProgram *p,const uint8_t *c){
    float a=fog_register_weight(p->flags)?(float)(c[3]>>3):c[3]/255.f;
    if(cc9_byte_color(p->flags)&&(p->flags&SHADER_OPT_FOG))
        gl.Uniform4f(p->fog,c[0],c[1],c[2],a);
    else if(fog_register_weight(p->flags))
        gl.Uniform4f(p->fog,c[0]/255.f,c[1]/255.f,c[2]/255.f,a);
    else uniform_color(p->fog,c);
}
static void uniform_cc_scalar(const struct ShaderProgram *p,GLint loc,uint8_t v){
    gl.Uniform1f(loc,RGDS_P2_CC9_SPECIALIZE&&(p->flags&RGDS_SHADER_OPT_CC9)?(float)v:v/255.f);
}
static int draw_textures(void) {
    if (!s.frame || !s.current || s.error[0])
        return fail("draw outside active frame/program");
    for (unsigned i=0; i<2; ++i) {
        if (!(s.current->flags & (SHADER_OPT_TEX0<<i))) continue;
        if (s.selected[i]>=s.nt || !s.tex[s.selected[i]].id || s.tex[s.selected[i]].w<=0 || s.tex[s.selected[i]].h<=0)
            return fail("missing texture data");
        /* Preserve the donor's validation even for an unused flagged
         * sampler. The linked program alone determines actual liveness. */
        if(!defer_record(3)&&(!RGDS_P2_LIVE_SAMPLERS||s.current->sampler_loc[i]>=0)){
            bind(i,s.tex[s.selected[i]].id);
            bind_sampler(i,s.tile_sampler[i].cms,s.tile_sampler[i].cmt);
        }
    }
    return 1;
}
void rgds_gles_set_rdp_dither(unsigned mode){
    if(mode>3u){fail("invalid RDP RGB dither mode");return;}
    s.dither_mode=mode;
}
void rgds_gles_set_dither_enabled(int enabled){s.dither_disabled=!enabled;}
void rgds_gles_set_vanishing_paths(int enabled){s.vanishing_paths=!!enabled;}
void rgds_gles_set_presentation_filter(int mode,int intensity_pct){
    if(mode<0||mode>2)mode=0;
    if(intensity_pct<0)intensity_pct=0;
    if(intensity_pct>100)intensity_pct=100;
    s.filter_mode=mode;
    s.filter_intensity=(float)intensity_pct/100.0f;
}
void rgds_gles_set_menu_visible(int visible){s.menu_visible=visible!=0;}
static GLint dither_uniform(unsigned mode){
    /* The same noise epoch for all three poses of a recorded update. */
    return (GLint)((s.dither_epoch<<2)|(s.dither_disabled?3u:mode));
}
/* The first passing rounded byte is max(blend alpha, 32) when
 * coverage-times-alpha is also active. A zero reference accepts zero. */
/* One integer normalization for both uploaded state and comparison.
 * Never clamp the independent cycle-0 threshold. */
static uint8_t effective_alpha_ref(uint32_t flags,uint8_t ref){
    return (flags&RGDS_SHADER_OPT_COVERAGE32)&&!(flags&RGDS_SHADER_OPT_ALPHA_CYCLE0)&&ref<32?32:ref;
}
static float alpha_cutoff(uint32_t flags,uint8_t ref){
    ref=effective_alpha_ref(flags,ref);
    return cc9_byte_alpha(flags)?(float)ref:((float)ref-0.5f)/255.0f;
}
static float blend_weight(uint32_t flags,uint8_t fog_alpha){
    return (flags&RGDS_SHADER_OPT_BLEND_FOG_ADD)?
        (float)fog_alpha/(255.f+fog_alpha):fog_alpha/255.f;
}
/* CC9's byte texture path rounds RGBA8 nearest fetches into the
 * same exact byte domain as its 3/4-tap filter. With a 1x1 image all
 * taps are the same texel, under every supported wrap mode. This is
 * not a global filter change; legacy normalized shaders are excluded.
 * Record the effective value together with the pinned generation. */
static int effective_filter(const struct ShaderProgram *p,unsigned unit,const struct Tex *t,int filter){
    if(RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_TEXTURES&&
       (p->flags&RGDS_SHADER_OPT_CC9)&&(p->flags&(SHADER_OPT_TEX0<<unit))&&filter&&t){
        if(RGDS_P2_SINGLE_TEXEL&&t->w==1&&t->h==1){
            s.stats.single_texel_filter_bypasses++;return 0;
        }
        if(RGDS_P2_STRIP_FILTER&&((t->w>1&&t->h==1)||(t->w==1&&t->h>1))){
            s.stats.strip_filter_batches++;return t->h==1?2:3;
        }
    }
    return filter;
}
static int immediate_filter(const struct ShaderProgram *p,unsigned unit){
    unsigned id=s.selected[unit];
    return id<s.nt?effective_filter(p,unit,&s.tex[id],s.tile_sampler[unit].filter):0;
}
static void common_uniforms(const struct ShaderProgram *p) {
    uniform_cc_color(p,p->prim,s.cc.prim);
    uniform_cc_color(p,p->env,s.cc.env);
    uniform_fog_color(p,s.cc.fog);
    uniform_cc_scalar(p,p->lod,s.cc.lod_frac);
    uniform_cc_scalar(p,p->plod,s.cc.prim_lod_frac);
    if(p->alpha_ref>=0)gl.Uniform1f(p->alpha_ref,alpha_cutoff(p->flags,s.cc.alpha_ref));
    if(p->blend_weight>=0)gl.Uniform1f(p->blend_weight,blend_weight(p->flags,s.cc.fog[3]));
    int f0=immediate_filter(p,0),f1=immediate_filter(p,1);
    gl.Uniform1i(p->filter0,f0);
    gl.Uniform1i(p->filter1,f1);
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_filter(p,f0,f1);
#endif
    gl.Uniform1i(p->blend,s.blend);
    if(p->dither>=0)gl.Uniform1i(p->dither,dither_uniform(s.dither_mode));
    if(p->dither_width>=0)gl.Uniform1i(p->dither_width,0);
}
static int prep_draw(const struct ShaderProgram **actual) {
    if (rec.recording) return fail("immediate draw during immutable recording");
    if (!draw_textures()) return 0;
    struct ShaderProgram *p=draw_program(s.current,s.depthtest,s.depthmask,s.decal,s.blend);
    if(!p||!select_decal_target(p->flags,NULL,0))return 0;
    gl.UseProgram(p->id);
    common_uniforms(p);
    if(p->decal_slope>=0)gl.Uniform1f(p->decal_slope,-decal_factor(s.vanishing_paths,s.depthtest,s.depthmask,s.decal,0,NULL));
    blend_factors(p->flags);
    gl.Uniform1i(p->pose,0);
    *actual=p;return 1;
}

static void drawn(size_t n){s.stats.draws++;s.stats.triangles+=n/3;s.frame_draws++;}
static void draw(float *v,size_t len,size_t tris){if(!tris)return;if(!v||tris>(size_t)INT_MAX/3||tris>SIZE_MAX/39||len!=tris*3*13||len>PTRDIFF_MAX/sizeof(float)){fail("donor vertex stride/count mismatch");return;}const struct ShaderProgram *actual=NULL;if(!prep_draw(&actual)||!actual)return;gl.BindVertexArray(s.vao);gl.BindBuffer(GL_ARRAY_BUFFER,s.stream);gl.BufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(len*sizeof(float)),v,GL_STREAM_DRAW);draw_geometry(actual,s.blend,RGDS_WORK_CANONICAL,0,(GLsizei)(tris*3),s.depthtest,s.depthmask,s.sc_on?s.sc:NULL);s.stats.streamed_bytes+=len*sizeof(float);drawn(tris*3);}
static void start_impl(int replay,const struct UpperTarget *upper){
    if(!s.ready||s.frame){fail("invalid top frame lifetime");return;}
    end_decal_target();
    forget_pending_canonical();
    if(!replay)s.dither_epoch=(s.dither_epoch+1u)&0x1fffffffu;
    s.canonical=1;s.depth_ready=s.depth_cached=0;
    if(!rec.recording)present_top=upper?upper->color:s.top;
    if(!defer_record(1))work_bind_fbo(GL_FRAMEBUFFER,upper?upper->fbo:s.fbo);
    viewport(0,0,RGDS_W,RGDS_H);
    s.sc_on=0;if(!defer_record(1))gl.Disable(GL_SCISSOR_TEST);
    /* Recording only snapshots batches. Clearing here submits an extra
     * tile job and destroys the previous color image without drawing any
     * geometry. Each actual pose independently clears before rendering. */
    if(!rec.recording){
        gl.DepthMask(GL_TRUE);gl.ClearColor(0,0,0,1);gl.ClearDepthf(1);
        work_clear(upper?RGDS_WORK_UPPER:RGDS_WORK_CANONICAL);s.stats.top_clears++;
    }
    apply_depth();blend(s.blend);s.frame=1;s.frame_draws=0;
}
static void start(void){start_impl(0,NULL);}

/* These entry points run on the context owner. Record failure is explicit:
 * never count a copied image or an incomplete record as a rendered pose. */
int rgds_gles_record_begin(void){
    if(!s.ready||s.frame||rec.recording||s.error[0])return 0;
    replay_reset(1);rec.vanishing_paths=s.vanishing_paths;rec.recording=1;return 1;
}
void rgds_gles_record_abort(void){
    end_decal_target();s.frame=0;replay_reset(0);
    /* The game-owned destination must never survive a rejected record. */
    preview.dst=NULL;preview.complete=0;
}
int rgds_gles_preview_pending(void){return preview.dst!=NULL;}
int rgds_gles_request_preview(void *dst,unsigned w,unsigned h){
    if(!s.ready||s.frame||rec.recording||!dst||((uintptr_t)dst&7u)||w!=PREVIEW_W||h!=PREVIEW_H)return 0;
    if(preview.dst)return preview.dst==dst&&!preview.complete;
    preview.dst=dst;preview.complete=0;return 1;
}
int rgds_gles_record_target(const void *addr,unsigned width){
    if(!rec.recording)return 0;
    rec.target=preview.dst&&addr==preview.dst;
    return !rec.target||width==PREVIEW_W||fail("preview color image width mismatch");
}
void *rgds_gles_take_preview(size_t *bytes){
    if(bytes)*bytes=0;
    if(!preview.complete||s.frame)return NULL;
    void *dst=preview.dst;preview.dst=NULL;preview.complete=0;
    if(bytes)*bytes=PREVIEW_W*PREVIEW_H*2u;
    return dst;
}
static int preview_open(void){
    if(preview.fbo)return 1;
    gl.GenTextures(1,&preview.color);init_tex(preview.color,RGDS_W,RGDS_H,NULL);
    gl.GenTextures(1,&preview.depth);bind(0,preview.depth);
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    gl.TexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,RGDS_W,RGDS_H,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    gl.GenFramebuffers(1,&preview.fbo);work_bind_fbo(GL_FRAMEBUFFER,preview.fbo);
    work_attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,preview.color,0);
    work_attach(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,preview.depth,0);
    if(work_check_fbo(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return fail("incomplete equipment preview target");
    return check("equipment preview allocation");
}
/* GLES3 permits separate READ and DRAW framebuffer bindings. Save
 * both across capture/readback, including the color-only DEC target.
 * The combined temporary bind matches the existing SDL read path. */
static int read_rgba_target(GLuint fbo,int x,int y,int w,int h,void *out,const char *label){
    GLint read_fb=0,draw_fb=0;
    gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read_fb);
    gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw_fb);
    /* Use the same combined FBO bind as the proven SDL path. Restore
     * BOTH actual bindings; no draw is issued while reading. */
    work_bind_fbo(GL_FRAMEBUFFER,fbo);
    work_read(x,y,w,h,GL_RGBA,GL_UNSIGNED_BYTE,out);
    if(read_fb==draw_fb)work_bind_fbo(GL_FRAMEBUFFER,(GLuint)read_fb);
    else{
        work_bind_fbo(GL_DRAW_FRAMEBUFFER,(GLuint)draw_fb);
        work_bind_fbo(GL_READ_FRAMEBUFFER,(GLuint)read_fb);
    }
    return check(label);
}
static int preview_capture(void){
    static uint8_t rgba[PREVIEW_W*PREVIEW_H*4];
    if(!preview.dst||preview.complete)return fail("invalid equipment preview completion");
    if(!read_rgba_target(preview.fbo,0,RGDS_H-PREVIEW_H,PREVIEW_W,PREVIEW_H,rgba,"equipment preview readback"))return 0;
    uint16_t *out=preview.dst;
    for(unsigned y=0;y<PREVIEW_H;y++)for(unsigned x=0;x<PREVIEW_W;x++){
        const uint8_t *q=rgba+4*((PREVIEW_H-1-y)*PREVIEW_W+x);
        out[(y*PREVIEW_W+x)^3u]=(uint16_t)(((q[0]>>3)<<11)|((q[1]>>3)<<6)|((q[2]>>3)<<1)|1);
    }
    preview.complete=1;s.stats.preview_readbacks++;
    return 1;
}
static int reserve_record(void **p,size_t *cap,size_t n,size_t limit,size_t stride){
    if(n>limit)return fail("replay record capacity");
    if(n<=*cap)return 1;
    size_t k=*cap?*cap:256;
    while(k<n)k*=2;
    if(k>limit)k=limit;
    void *q=realloc(*p,k*stride);
    if(!q)return fail("replay allocation");
    *p=q;*cap=k;return 1;
}
/* Only contiguous triangle lists with identical effective state can
 * share a draw. No material sort, no movement across target boundaries
 * or texture generations; shader has no draw/vertex ID dependency. */
static int batch_tex_equal(const struct Tex *a,const struct Tex *b){
    return a->id==b->id&&a->w==b->w&&a->h==b->h&&a->filter==b->filter&&a->cms==b->cms&&a->cmt==b->cmt;
}
/* Linked GLSL uniform locations describe the actual register inputs of
 * this program. Keep every live register, including independent blend
 * weight and alpha threshold. Only ignore registers optimized out by
 * the linker. Texture generations and fixed-function state are still
 * compared strictly, and only adjacent batches may coalesce. */
/* Exactly the values uniform_fog_color and alpha_cutoff upload.
 * Fog RGB is never rounded here. Independent blend weight below
 * still compares raw fog alpha, including on a merged batch. */
static int effective_fog_equal(const struct ShaderProgram *p,const uint8_t *a,const uint8_t *b){
    if(!memcmp(a,b,4))return 1;
    return RGDS_P2_EFFECTIVE_STATE&&!s.raw_registers&&fog_register_weight(p->flags)&&
           !memcmp(a,b,3)&&(a[3]>>3)==(b[3]>>3);
}
static int effective_ref_equal(const struct ShaderProgram *p,uint8_t a,uint8_t b){
    return a==b||(RGDS_P2_EFFECTIVE_STATE&&!s.raw_registers&&
           effective_alpha_ref(p->flags,a)==effective_alpha_ref(p->flags,b));
}
static int cc_registers_equal(const struct ReplayBatch *a,const struct ReplayBatch *b){
    const struct ShaderProgram *p=a->program;
    return ((RGDS_P2_EFFECTIVE_STATE&&p->prim<0)||!memcmp(a->cc.prim,b->cc.prim,4))&&
        ((RGDS_P2_EFFECTIVE_STATE&&p->env<0)||!memcmp(a->cc.env,b->cc.env,4))&&
        ((RGDS_P2_EFFECTIVE_STATE&&p->fog<0)||effective_fog_equal(p,a->cc.fog,b->cc.fog))&&
        ((RGDS_P2_EFFECTIVE_STATE&&p->lod<0)||a->cc.lod_frac==b->cc.lod_frac)&&
        ((RGDS_P2_EFFECTIVE_STATE&&p->plod<0)||a->cc.prim_lod_frac==b->cc.prim_lod_frac)&&
        (p->blend_weight<0||a->cc.fog[3]==b->cc.fog[3])&&
        (p->alpha_ref<0||effective_ref_equal(p,a->cc.alpha_ref,b->cc.alpha_ref));
}
/* No homogeneous-clip, occlusion or viewport-area guesses. Only an
 * enabled, empty scissor or one wholly beyond a target edge. All
 * supported upper targets scale canonical edges monotonically and
 * map 0/W/H exactly; equal edges stay equal. Bound inputs so the
 * existing signed scaled_edge conversion cannot overflow. Preview
 * and diagnostic records remain entirely outside this optimization. */
static int empty_record_scissor(const struct ReplayBatch *b){
    if(!b->sc_on)return 0;
    const int *r=b->sc;
    if(r[0]<-32768||r[0]>32768||r[1]<-32768||r[1]>32768||
       r[2]<0||r[2]>32768||r[3]<0||r[3]>32768)return 0;
    return !r[2]||!r[3]||r[0]>=RGDS_W||r[1]>=RGDS_H||
        (int64_t)r[0]+r[2]<=0||(int64_t)r[1]+r[3]<=0;
}
/* Conservative exact constant subset of the optimized CC9 alpha
 * emitter. Only direct D (A=B, zero C, or initial zero COMBINED).
 * Do not infer texture/shade values, or reassociate signed products.
 * Known raw D values are [0,256], already in ABD's [-128,383];
 * clamping to the threshold byte domain changes only ONE (256). */
static int constant_alpha_lane(uint64_t key,int cycle,int prev,const struct GfxCombineConsts *cc){
    unsigned a=CC_SRC(key,cycle,1,0),b=CC_SRC(key,cycle,1,1);
    unsigned c=CC_SRC(key,cycle,1,2),d=CC_SRC(key,cycle,1,3);
    /* A runtime-zero C from cycle 0 does not prove the generator
     * eliminated an unknown product (e.g. nonfinite interpolant).
     * Accept only the initial COMBINED=0 collapse, never infer that
     * multiplying an unknown runtime expression by zero is safe. */
    if(a!=b&&c!=CCS_0&&!(cycle==0&&cc9_is_combined(c)))return -1;
    switch(d){
    case CCS_0:return 0;
    case CCS_1:return 256;
    case CCS_PRIM:case CCS_PRIMA:return cc->prim[3];
    case CCS_ENV:case CCS_ENVA:return cc->env[3];
    case CCS_LODF:return cc->lod_frac;
    case CCS_PRIMLODF:return cc->prim_lod_frac;
    case CCS_COMB:case CCS_COMBA:return prev;
    default:return -1;
    }
}
static int alpha_below(int raw,unsigned ref){
    return raw>=0&&(unsigned)(raw>255?255:raw)<ref;
}
static int constant_alpha_reject(const struct ReplayBatch *b){
    uint32_t f=b->program->flags;
    const uint32_t need=RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD;
    /* Threshold tests occur before coverage replacement or blend
     * weights. An integer byte is below either ref or (ref-.5)/255
     * iff it is strictly below ref. Ordered alpha pattern can rescue
     * an otherwise rejected fragment; exclude it and COPY entirely. */
    if(!RGDS_P2_CC9_SPECIALIZE||(f&need)!=need||
       (f&(RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_COPY_ALPHA)))return 0;
    int first=constant_alpha_lane(b->program->key,0,0,&b->cc);
    unsigned ref=b->cc.alpha_ref;
    if(f&RGDS_SHADER_OPT_ALPHA_CYCLE0){
        if(alpha_below(first,ref))return 1;
        if(!(f&RGDS_SHADER_OPT_COVERAGE32))return 0;
        return alpha_below(constant_alpha_lane(b->program->key,1,first,&b->cc),32);
    }
    if((f&RGDS_SHADER_OPT_COVERAGE32)&&ref<32)ref=32;
    return alpha_below(constant_alpha_lane(b->program->key,1,first,&b->cc),ref);
}
/* R.5 diagnostic: prove redundant threshold tests per immutable input
 * batch. Do not remove flags, create variants or change raster state
 * until this opportunity is shown on the Mali. Other discard causes
 * remain excluded, and the final coverage test must also pass. */
static void census_alpha_pass(const struct ReplayBatch *b){
    uint32_t f=b->program->flags;
    const uint32_t need=RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD;
    const uint32_t exclude=SHADER_OPT_TEXTURE_EDGE|RGDS_SHADER_OPT_ALPHA_DITHER|
        RGDS_SHADER_OPT_ALPHA_PATTERN|RGDS_SHADER_OPT_COPY_ALPHA|RGDS_SHADER_OPT_DECAL_COMPARE|
        RGDS_SHADER_OPT_DEPTH_ONLY|RGDS_SHADER_OPT_KEEP_COLOR;
    if(!RGDS_P2_CC9_SPECIALIZE||!b->depthtest||b->preview||
       (f&need)!=need||(f&exclude))return;
    struct RgdsWorkStats *w=&s.stats.work;
    w->alpha_pass_examined++;
    int first=constant_alpha_lane(b->program->key,0,0,&b->cc);
    unsigned ref=b->cc.alpha_ref;
    if(f&RGDS_SHADER_OPT_ALPHA_CYCLE0){
        if(first<0||alpha_below(first,ref))return;
        if(f&RGDS_SHADER_OPT_COVERAGE32){
            int final=constant_alpha_lane(b->program->key,1,first,&b->cc);
            if(final<0||alpha_below(final,32))return;
        }
    }else{
        if((f&RGDS_SHADER_OPT_COVERAGE32)&&ref<32)ref=32;
        int final=constant_alpha_lane(b->program->key,1,first,&b->cc);
        if(final<0||alpha_below(final,ref))return;
    }
    w->alpha_pass_candidates++;
    w->alpha_pass_candidate_triangles+=b->count/3u;
}
enum { SKIP_EMPTY_SCISSOR=1, SKIP_CONST_ALPHA=2 };
static unsigned batch_skip_reason(const struct ReplayBatch *b){
    if(b->preview)return 0;
    if(RGDS_P2_ELIDE_EMPTY_SCISSOR&&empty_record_scissor(b))return SKIP_EMPTY_SCISSOR;
    if(RGDS_P2_ELIDE_CONST_ALPHA&&constant_alpha_reject(b))return SKIP_CONST_ALPHA;
    return 0;
}
static int batch_equal(const struct ReplayBatch *a,const struct ReplayBatch *b){
    return a->program==b->program&&a->preview==b->preview&&a->skip_reason==b->skip_reason&&a->dither_mode==b->dither_mode&&
        a->first+a->count==b->first&&
        cc_registers_equal(a,b)&&
        batch_tex_equal(&a->tex[0],&b->tex[0])&&batch_tex_equal(&a->tex[1],&b->tex[1])&&
        a->tex_slot[0]==b->tex_slot[0]&&a->tex_slot[1]==b->tex_slot[1]&&
        !memcmp(a->vp,b->vp,sizeof a->vp)&&a->sc_on==b->sc_on&&
        (!a->sc_on||!memcmp(a->sc,b->sc,sizeof a->sc))&&
        a->blend==b->blend&&a->depthtest==b->depthtest&&a->depthmask==b->depthmask&&a->decal==b->decal;
}
/* Only the real console-logo DL marks this one diagnostic record. */
void rgds_gles_record_logo_mark(int end){
    if(!rec.recording)return;
    if(!end){rec.logo_first=rec.nv;rec.logo_open=1;rec.logo_done=0;}
    else if(rec.logo_open){rec.logo_end=rec.nv;rec.logo_open=0;rec.logo_done=1;
        fprintf(stderr,"[native-logo] model vertices=%zu triangles=%zu\n",
            rec.logo_end-rec.logo_first,(rec.logo_end-rec.logo_first)/3);}
}
int rgds_gles_record_batch(const float *v,const float *alt,size_t n){
    if(!rec.recording||!s.frame||!v||!alt||!n||n%3||n>REC_VERTEX_LIMIT-rec.nv||!draw_textures())return fail("invalid donor replay batch");
    if(!reserve_record((void**)&rec.vertices,&rec.cv,rec.nv+n,REC_VERTEX_LIMIT,sizeof *rec.vertices))return 0;
    struct ReplayBatch next;
    struct ReplayBatch *b=&next;
    memset(b,0,sizeof *b);
    b->program=draw_program(s.current,s.depthtest,s.depthmask,s.decal,s.blend);
    if(!b->program)return 0;
    b->cc=s.cc;
    if(b->program->flags&RGDS_SHADER_OPT_RGB555)b->dither_mode=s.dither_mode;
    for(unsigned i=0;i<2;i++)if(b->program->flags&(SHADER_OPT_TEX0<<i)){
        /* A sampler optimized out by the GLES linker cannot observe
         * the texture generation or its wrap/filter state. Do not
         * pin it in this batch. Earlier live references keep their
         * original pin/retirement ownership. Zero-initialized batch
         * descriptors also permit adjacent equivalent dead draws to
         * merge; never skip or reorder actual geometry. */
        if(RGDS_P2_LIVE_SAMPLERS&&b->program->sampler_loc[i]<0){
            s.stats.dead_sampler_batches++;continue;
        }
        unsigned id=s.selected[i];b->tex[i]=s.tex[id];b->tex_slot[i]=id;rec.pinned[id]=s.tex[id].id;
        b->tex[i].filter=effective_filter(b->program,i,&b->tex[i],s.tile_sampler[i].filter);
        b->tex[i].cms=s.tile_sampler[i].cms;b->tex[i].cmt=s.tile_sampler[i].cmt;
    }
    memcpy(b->vp,s.vp,sizeof b->vp);memcpy(b->sc,s.sc,sizeof b->sc);
    b->sc_on=s.sc_on;b->blend=s.blend;b->depthtest=s.depthtest;b->depthmask=s.depthmask;b->decal=s.decal;
    b->first=(unsigned)rec.nv;b->count=(unsigned)n;b->preview=rec.target;
    b->skip_reason=batch_skip_reason(b);
    if(!b->skip_reason&&!rec.logo_open&&!rec.logo_done&&!preview.dst)census_alpha_pass(b);
    int logo_boundary=(rec.logo_open&&rec.nv==rec.logo_first)||(rec.logo_done&&rec.nv==rec.logo_end);
    if(rec.nb&&!logo_boundary&&batch_equal(&rec.batches[rec.nb-1],b)){
        struct ReplayBatch *last=&rec.batches[rec.nb-1];
        /* Count only merges enabled by a changed live quantized
         * register; dead-register merges already existed. */
        if(RGDS_P2_EFFECTIVE_STATE&&!s.raw_registers&&
           ((b->program->fog>=0&&memcmp(last->cc.fog,b->cc.fog,4))||
            (b->program->alpha_ref>=0&&last->cc.alpha_ref!=b->cc.alpha_ref)))
            s.stats.work.quantized_register_merges++;
        last->count+=b->count;
        s.stats.replay_merged_batches++;
    }else{
        if(!reserve_record((void**)&rec.batches,&rec.cb,rec.nb+1,REC_BATCH_LIMIT,sizeof *rec.batches))return 0;
        rec.batches[rec.nb++]=next;
    }
    s.stats.replay_input_batches++;
    if(b->preview)rec.preview_batches++;
    /* Input-batch opportunity census. Equal generation alone is NOT
     * proof: two RDP tiles can have different wraps, filtering or UVs.
     * Only compare the coordinates during the existing copy loop for
     * the rare same-generation/same-sampler candidate. Raw UV bits are
     * a necessary condition, not a claim of equal GPU sampling cost. */
    int dual=b->program->sampler_loc[0]>=0&&b->program->sampler_loc[1]>=0;
    int generation=dual&&b->tex[0].id&&b->tex[0].id==b->tex[1].id;
    int sampler=generation&&b->tex[0].filter==b->tex[1].filter&&
        wrap(b->tex[0].cms)==wrap(b->tex[1].cms)&&wrap(b->tex[0].cmt)==wrap(b->tex[1].cmt);
    int same_uv=sampler;
    for(size_t i=0;i<n;i++){
        struct ReplayVertex *d=&rec.vertices[rec.nv+i];
        memcpy(d->v,v+i*13,sizeof d->v);memcpy(d->alt,alt+i*8,sizeof d->alt);
        if(same_uv&&memcmp(d->v+4,d->v+6,2*sizeof(float)))same_uv=0;
    }
    if(dual){
        struct RgdsWorkStats *w=&s.stats.work;
        w->dual_record_batches++;w->dual_record_triangles+=n/3;
        if(generation){w->same_generation_batches++;w->same_generation_triangles+=n/3;}
        if(sampler){w->same_sampler_batches++;w->same_sampler_triangles+=n/3;}
        if(same_uv){w->same_uv_batches++;w->same_uv_triangles+=n/3;}
    }
    rec.nv+=n;return 1;
}
int rgds_gles_record_seal(void){
    if(preview.dst&&!rec.preview_batches)fail("requested preview has no recorded draws");
    if(!rec.recording||!s.frame||!rec.nv||s.error[0]){rgds_gles_record_abort();return 0;}
    /* Vertex attrib pointers are VAO state and reference the buffer
     * object, not its current data store. BufferData may replace storage
     * without changing the layout. Set it up only on first use. */
    if(!rec.vao){
        gl.GenVertexArrays(1,&rec.vao);gl.GenBuffers(1,&rec.vbo);
        gl.BindVertexArray(rec.vao);gl.BindBuffer(GL_ARRAY_BUFFER,rec.vbo);
        for(unsigned i=0;i<5;i++){
            size_t off=i<3?i*4*sizeof(float):offsetof(struct ReplayVertex,alt)+(i-3)*4*sizeof(float);
            gl.EnableVertexAttribArray(i);
            gl.VertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,sizeof(struct ReplayVertex),(void*)(uintptr_t)off);
        }
        s.stats.replay_layout_setups++;
    }else gl.BindBuffer(GL_ARRAY_BUFFER,rec.vbo);
    gl.BufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(rec.nv*sizeof *rec.vertices),rec.vertices,GL_STREAM_DRAW);
    rec.recording=0;s.frame=0;
    if(!check("seal donor replay")){rgds_gles_record_abort();return 0;}
    rec.sealed=1;s.stats.replay_records++;s.stats.replay_upload_bytes+=rec.nv*sizeof *rec.vertices;
    return 1;
}
static void replay_tex(unsigned unit,const struct Tex *t){
    bind(unit,t->id);
    bind_sampler(unit,t->cms,t->cmt);
}
/* Replay is ordered, never sort draws by state. The first batch of
 * every pose/target transition installs full state; subsequent batches
 * only issue changes. No assumptions about external GL state survive
 * a pose, a preview clear, composition, or readback. */
static int replay_same_wrap(const struct Tex *a,const struct Tex *b){
    return a->id==b->id&&wrap(a->cms)==wrap(b->cms)&&wrap(a->cmt)==wrap(b->cmt);
}
/* A replay scope spans one actual target pass only. All batches and
 * textures are immutable for this interval; DEC aliases use unit 2
 * exclusively. No draw changes other program uniforms, nor units 0/1.
 * Reset before preview/upper target changes, on every pose and lazy
 * canonical reconstruction. Never persist a cached binding across
 * composition, resource updates, readbacks, or resume. */
struct ReplayScope {
    const struct ReplayBatch *by_program[SHADER_LIMIT];
    const struct Tex *tex[2];
};
#define REPLAY_GL(expr) do{expr;s.stats.replay_batch_state_calls++;}while(0)
static int scaled_edge(int64_t edge,int source,int target){
    int64_t scaled=edge*target;
    return (int)((scaled+(scaled<0?-source/2:source/2))/source);
}
static void replay_rect(const int r[4],const struct UpperTarget *upper,int scissor_test){
    int x=r[0],y=r[1],w=r[2],h=r[3];
    if(upper){
        /* Scale edges together so adjacent rectangles share a boundary. */
        w=scaled_edge((int64_t)x+w,RGDS_W,upper->width);
        h=scaled_edge((int64_t)y+h,RGDS_H,upper->height);
        x=scaled_edge(x,RGDS_W,upper->width);
        y=scaled_edge(y,RGDS_H,upper->height);
        w-=x;h-=y;
    }
    if(scissor_test)gl.Scissor(x,y,w,h);else gl.Viewport(x,y,w,h);
}
/* A probe never changes the immutable record, pinning, merge/elision
 * decisions or canonical/preview passes. Only high-resolution gameplay
 * presentation may select a different linked program. */
static enum GpuProbe upper_probe(const struct UpperTarget *upper){
    return s.gpu_probe&&upper&&!rec.preview_batches&&!preview.dst&&
           !rec.logo_open&&!rec.logo_done?s.gpu_probe:GPU_PROBE_EXACT;
}
static const struct ShaderProgram *probe_program(struct ShaderProgram *p,enum GpuProbe mode){
    if(mode==GPU_PROBE_EXACT)return p;
    uint32_t extra=0;
    if(mode==GPU_PROBE_FLAT_RGB&&!(p->flags&RGDS_SHADER_OPT_DEPTH_ONLY))
        extra=RGDS_SHADER_OPT_PROBE_FLAT_RGB;
    else if((mode==GPU_PROBE_DEC_ALIAS||mode==GPU_PROBE_DEC_MAIN)&&
            (p->flags&RGDS_SHADER_OPT_DECAL_COMPARE))
        extra=RGDS_SHADER_OPT_PROBE_DEC_UNCHECKED;
    if(!extra)return p;
    if(!p->probe_variant){
        struct ShaderProgram *saved=s.current;
        p->probe_variant=new_shader(p->key,p->flags|extra);
        s.current=saved;
    }
    return p->probe_variant;
}
static int replay_depth_test(const struct ReplayBatch *b,enum GpuProbe mode){
    /* The alias has no depth attachment. The no-alias control must also
     * accept every DEC fragment before the unchanged material alpha
     * tests. DEC is only derived for test && !write; no depth is changed. */
    return b->depthtest&&!(mode==GPU_PROBE_DEC_MAIN&&
                          (b->program->flags&RGDS_SHADER_OPT_DECAL_COMPARE));
}
static void replay_state(const struct ReplayBatch *b,const struct ReplayBatch *prev,unsigned pose,
                         const struct UpperTarget *upper,struct ReplayScope *scope,
                         const struct ShaderProgram *p,enum GpuProbe mode){
    /* The mapping from recorded program to probe program is one-to-one
     * for the entire pass. Scoped caches index the actual linked program. */
    int program_changed=!prev||prev->program!=b->program;
    const struct ReplayBatch *uniform_prev=program_changed?NULL:prev;
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_filter(p,b->tex[0].filter,b->tex[1].filter);
#endif
    if(RGDS_P2_SCOPED_REPLAY){
        unsigned slot=(unsigned)(p-s.prog);
        uniform_prev=scope->by_program[slot];
        if(program_changed&&uniform_prev)s.stats.replay_uniform_revisits++;
        scope->by_program[slot]=b;
    }
    if(program_changed)REPLAY_GL(gl.UseProgram(p->id));
    if(!uniform_prev){
        REPLAY_GL(gl.Uniform1i(p->pose,pose==3?0:(int)pose));
        if(p->dither_width>=0)REPLAY_GL(gl.Uniform1i(p->dither_width,upper?upper->width:0));
    }
    if(p->decal_slope>=0){
        float slope=-decal_factor(rec.vanishing_paths,b->depthtest,b->depthmask,b->decal,b->preview,upper);
        if(!uniform_prev||(RGDS_P2_SCOPED_REPLAY&&
            slope!=-decal_factor(rec.vanishing_paths,uniform_prev->depthtest,uniform_prev->depthmask,
                                 uniform_prev->decal,uniform_prev->preview,upper)))
            REPLAY_GL(gl.Uniform1f(p->decal_slope,slope));
    }
    if((!RGDS_P2_EFFECTIVE_STATE||p->prim>=0)&&(!uniform_prev||memcmp(b->cc.prim,uniform_prev->cc.prim,4)))REPLAY_GL(uniform_cc_color(p,p->prim,b->cc.prim));
    if((!RGDS_P2_EFFECTIVE_STATE||p->env>=0)&&(!uniform_prev||memcmp(b->cc.env,uniform_prev->cc.env,4)))REPLAY_GL(uniform_cc_color(p,p->env,b->cc.env));
    if(!RGDS_P2_EFFECTIVE_STATE||p->fog>=0){
        if(!uniform_prev||!effective_fog_equal(p,b->cc.fog,uniform_prev->cc.fog))
            REPLAY_GL(uniform_fog_color(p,b->cc.fog));
        else if(p->fog>=0&&memcmp(b->cc.fog,uniform_prev->cc.fog,4))
            s.stats.work.quantized_fog_uniform_skips++;
    }
    if((!RGDS_P2_EFFECTIVE_STATE||p->lod>=0)&&(!uniform_prev||b->cc.lod_frac!=uniform_prev->cc.lod_frac))REPLAY_GL(uniform_cc_scalar(p,p->lod,b->cc.lod_frac));
    if((!RGDS_P2_EFFECTIVE_STATE||p->plod>=0)&&(!uniform_prev||b->cc.prim_lod_frac!=uniform_prev->cc.prim_lod_frac))REPLAY_GL(uniform_cc_scalar(p,p->plod,b->cc.prim_lod_frac));
    if(p->alpha_ref>=0){
        if(!uniform_prev||!effective_ref_equal(p,b->cc.alpha_ref,uniform_prev->cc.alpha_ref))
            REPLAY_GL(gl.Uniform1f(p->alpha_ref,alpha_cutoff(p->flags,b->cc.alpha_ref)));
        else if(b->cc.alpha_ref!=uniform_prev->cc.alpha_ref)
            s.stats.work.quantized_alpha_uniform_skips++;
    }
    if(p->blend_weight>=0&&(!uniform_prev||b->cc.fog[3]!=uniform_prev->cc.fog[3]))
        REPLAY_GL(gl.Uniform1f(p->blend_weight,blend_weight(p->flags,b->cc.fog[3])));
    if((!RGDS_P2_EFFECTIVE_STATE||p->filter0>=0)&&(!uniform_prev||b->tex[0].filter!=uniform_prev->tex[0].filter))REPLAY_GL(gl.Uniform1i(p->filter0,b->tex[0].filter));
    if((!RGDS_P2_EFFECTIVE_STATE||p->filter1>=0)&&(!uniform_prev||b->tex[1].filter!=uniform_prev->tex[1].filter))REPLAY_GL(gl.Uniform1i(p->filter1,b->tex[1].filter));
    if((!RGDS_P2_EFFECTIVE_STATE||p->blend>=0)&&(!uniform_prev||b->blend!=uniform_prev->blend))REPLAY_GL(gl.Uniform1i(p->blend,b->blend));
    if(p->dither>=0&&(!uniform_prev||b->dither_mode!=uniform_prev->dither_mode))
        REPLAY_GL(gl.Uniform1i(p->dither,dither_uniform(b->dither_mode)));
    /* Compare actual per-unit bindings instead of the last shader's
     * logical descriptors. A sampler that is inactive for one batch
     * leaves the binding intact. Texture names and sampler objects can
     * change independently. Keep first use of each unit fully explicit. */
    for(unsigned u=0;u<2;u++)if(b->tex[u].id){
        const struct Tex *now=&b->tex[u];
        int old_need=!prev||!replay_same_wrap(now,&prev->tex[u]);
        if(!RGDS_P2_SCOPED_REPLAY){
            if(old_need){replay_tex(u,now);s.stats.replay_batch_state_calls+=3;}
        }else{
            const struct Tex *last=scope->tex[u];
            if(!last||now->id!=last->id){
                bind(u,now->id);s.stats.replay_batch_state_calls+=2;
            }else if(old_need)s.stats.replay_texture_bind_skips++;
            if(!last||wrap(now->cms)!=wrap(last->cms)||wrap(now->cmt)!=wrap(last->cmt)){
                REPLAY_GL(bind_sampler(u,now->cms,now->cmt));
            }else if(old_need)s.stats.replay_sampler_bind_skips++;
            scope->tex[u]=now;
        }
    }
    if(!prev||memcmp(b->vp,prev->vp,sizeof b->vp))REPLAY_GL(replay_rect(b->vp,upper,0));
    if(!prev||b->sc_on!=prev->sc_on)REPLAY_GL(enable(GL_SCISSOR_TEST,b->sc_on));
    if(b->sc_on&&(!prev||!prev->sc_on||memcmp(b->sc,prev->sc,sizeof b->sc)))REPLAY_GL(replay_rect(b->sc,upper,1));
    int test=replay_depth_test(b,mode),prev_test=prev?replay_depth_test(prev,mode):0;
    if(!prev||(test||b->depthmask)!=(prev_test||prev->depthmask))REPLAY_GL(enable(GL_DEPTH_TEST,test||b->depthmask));
    if(!prev||test!=prev_test)REPLAY_GL(gl.DepthFunc(test?GL_LEQUAL:GL_ALWAYS));
    if(!prev||b->depthmask!=prev->depthmask)REPLAY_GL(gl.DepthMask(b->depthmask));
    int offset=!RGDS_P195_DECAL_COMPARE_ENABLED&&decal_offset_active(b->depthtest,b->depthmask,b->decal);
    if(!prev||offset!=(!RGDS_P195_DECAL_COMPARE_ENABLED&&decal_offset_active(prev->depthtest,prev->depthmask,prev->decal)))
        REPLAY_GL(enable(GL_POLYGON_OFFSET_FILL,offset));
    /* The selected option is immutable across the three poses. Restore
     * the old factor on a non-decal/depth-writing draw or preview target.
     * Disabled replay has exactly the original state-call count. */
    if(!prev||rec.vanishing_paths){
        float factor=decal_factor(rec.vanishing_paths,b->depthtest,b->depthmask,b->decal,b->preview,upper);
        if(!prev||factor!=decal_factor(rec.vanishing_paths,prev->depthtest,prev->depthmask,
                                      prev->decal,prev->preview,upper))
            REPLAY_GL(gl.PolygonOffset(factor,-1.0f));
    }
    if(!prev||b->blend!=prev->blend)REPLAY_GL(enable(GL_BLEND,b->blend));
    if(!prev||((p->flags^prev->program->flags)&RGDS_SHADER_OPT_KEEP_COLOR))REPLAY_GL(blend_factors(p->flags));
}
#undef REPLAY_GL
static int submit_replay_batch(const struct ReplayBatch *b,const struct ReplayBatch *prev,
                               unsigned pose,const struct UpperTarget *upper,struct ReplayScope *scope,
                               enum GpuProbe mode){
    const struct ShaderProgram *p=probe_program(b->program,mode);
    if(!p)return 0;
    uint32_t target_flags=b->program->flags;
    if(mode==GPU_PROBE_DEC_MAIN)target_flags&=~RGDS_SHADER_OPT_DECAL_COMPARE;
    if(!select_decal_target(target_flags,upper,b->preview))return 0;
    replay_state(b,prev,pose,upper,scope,p,mode);
    /* Attribute material counts to the original record, not linked-out
     * samplers in a diagnostic shader. Geometry and ordering stay fixed. */
    draw_geometry(b->program,b->blend,b->preview?RGDS_WORK_PREVIEW:
                  upper?RGDS_WORK_UPPER:RGDS_WORK_CANONICAL,
                  (GLint)b->first,(GLsizei)b->count,b->depthtest,b->depthmask,b->sc_on?b->sc:NULL);
    return 1;
}
static void report_logo_pixels(const uint8_t *before,const uint8_t *model,const uint8_t *final){
    unsigned changed=0,retained=0,nonblack=0;
    int x0=RGDS_W,y0=RGDS_H,x1=-1,y1=-1;
    for(int y=0;y<RGDS_H;y++)for(int x=0;x<RGDS_W;x++){
        size_t k=((size_t)y*RGDS_W+x)*4;
        if(!memcmp(before+k,model+k,3))continue;
        changed++;
        if(model[k]||model[k+1]||model[k+2])nonblack++;
        if(!memcmp(model+k,final+k,3))retained++;
        if(x<x0)x0=x;
        if(y<y0)y0=y;
        if(x>x1)x1=x;
        if(y>y1)y1=y;
    }
    fprintf(stderr,"[native-logo] changed_rgb=%u nonblack=%u retained_after_overlays=%u bbox_bottom_up=%d,%d..%d,%d\n",
        changed,nonblack,retained,x0,y0,x1,y1);
}
void rgds_gles_require_canonical(void){
    if(rec.sealed&&!s.frame)s.canonical_force=1;
}
/* These shaders have no storage writes, atomics, query side effects,
 * stencil operations or explicit depth output. With KEEP blend actually
 * enabled and depth writes disabled, neither color nor depth can change.
 * Alpha discard and depth compare are then unobservable. Preserve the
 * first actual draw of every pass, and all diagnostic/preview boundaries.
 * Do not update prev: it describes state actually installed in GLES. */
static int elide_replay_batch(const struct ReplayBatch *b,const struct ReplayBatch *prev){
    /* Keep an actual submission even on a clear-only frame, and do
     * not affect any preview capture or logo diagnostic boundary.
     * prev and ReplayScope still describe the actual installed state.
     * Resource validation, pins, geometry and record ownership already
     * happened and are not bypassed by this replay-only decision. */
    if(!prev||rec.logo_open||rec.logo_done||rec.preview_batches||preview.dst||b->preview)return 0;
    if(b->skip_reason==SKIP_EMPTY_SCISSOR){
        s.stats.work.empty_scissor_draws_elided++;
        s.stats.work.empty_scissor_triangles_elided+=b->count/3u;
        return 1;
    }
    if(b->skip_reason==SKIP_CONST_ALPHA){
        s.stats.work.const_alpha_draws_elided++;
        s.stats.work.const_alpha_triangles_elided+=b->count/3u;
        return 1;
    }
    if(RGDS_P2_ELIDE_NO_EFFECT&&!b->depthmask&&depth_only_draw(b->program->flags,b->blend)){
        s.stats.elided_no_effect_draws++;
        s.stats.elided_no_effect_triangles+=b->count/3u;
        return 1;
    }
    return 0;
}
static int draw_recorded_impl(unsigned pose,int hidden){
    if(!rec.sealed||s.frame||pose<1||pose>3||s.error[0])return 0;
    if(hidden&&(pose!=3||preview.dst||rec.preview_batches))return 0;
    GLuint held_top=present_top;
    const int lazy=RGDS_P2_LAZY_CANONICAL&&!hidden&&pose==3&&upper_selected&&
        !s.canonical_force&&!preview.dst&&!rec.preview_batches&&!rec.logo_done;
    if(pose==3)s.canonical_force=0;
    const struct UpperTarget *upper=pose==3&&!lazy?NULL:upper_selected;
    enum GpuProbe mode=upper_probe(upper);
    start_impl(1,upper);
    s.canonical=(pose==3);
    gl.BindVertexArray(rec.vao);
    int target=0,preview_drawn=0;
    const struct ReplayBatch *prev=NULL;
    struct ReplayScope scope={0};
    const size_t probe_bytes=RGDS_W*RGDS_H*4u;
    uint8_t *probe=NULL;
    int before_read=0,model_read=0;
    if(pose==3&&rec.logo_done){
        if(rec.logo_end>rec.logo_first)probe=malloc(3*probe_bytes);
        if(!probe)fprintf(stderr,"[native-logo] no model pixel probe (empty draw span or allocation failure)\n");
    }
    for(size_t i=0;i<rec.nb;i++){
        const struct ReplayBatch *b=&rec.batches[i];
        if(b->preview&&pose!=3)continue;
        if(elide_replay_batch(b,prev))continue;
        if(b->preview!=target){
            end_decal_target();
            target=b->preview;prev=NULL;
            if(RGDS_P2_SCOPED_REPLAY)memset(&scope,0,sizeof scope);
            if(target&&!preview_drawn){
                if(!preview_open()){free(probe);s.frame=0;return 0;}
                work_bind_fbo(GL_FRAMEBUFFER,preview.fbo);
                gl.Disable(GL_SCISSOR_TEST);gl.DepthMask(GL_TRUE);
                gl.ClearColor(0,0,0,1);gl.ClearDepthf(1);
                work_clear(RGDS_WORK_PREVIEW);
                preview_drawn=1;
            }else work_bind_fbo(GL_FRAMEBUFFER,target?preview.fbo:s.fbo);
        }
        if(probe&&!target&&b->first==rec.logo_first){
            work_read(0,0,RGDS_W,RGDS_H,GL_RGBA,GL_UNSIGNED_BYTE,probe);
            before_read=1;
        }
        if(!submit_replay_batch(b,prev,pose,upper,&scope,mode)){end_decal_target();free(probe);s.frame=0;return 0;}
        prev=b;drawn(b->count);
        if(probe&&!target&&b->first+b->count==rec.logo_end){
            work_read(0,0,RGDS_W,RGDS_H,GL_RGBA,GL_UNSIGNED_BYTE,probe+probe_bytes);
            model_read=1;
        }
    }
    end_decal_target();
    /* The selected presentation FBO is bound after a complete pass;
     * eager pose 3 initially targets canonical instead. */
    discard_upper_depth(upper);
    if(preview_drawn&&!preview_capture()){free(probe);s.frame=0;return 0;}
    /* end_decal_target restored the actual last draw target; the
     * preview readback also restored both bindings. A logo probe or
     * a final preview target still needs the canonical bind. Otherwise
     * the current target is correct and compose/captures bind explicitly. */
    if(!RGDS_P2_REPLAY_FBO||target||probe)work_bind_fbo(GL_FRAMEBUFFER,s.fbo);
    else s.stats.replay_canonical_bind_skips++;
    if(probe){
        if(before_read&&model_read){
            work_read(0,0,RGDS_W,RGDS_H,GL_RGBA,GL_UNSIGNED_BYTE,probe+2*probe_bytes);
            if(check("logo probe"))report_logo_pixels(probe,probe+probe_bytes,probe+2*probe_bytes);
        }else fprintf(stderr,"[native-logo] incomplete batch boundaries\n");
        free(probe);
    }
    if(pose==3&&upper_selected&&!lazy&&!hidden){
        /* Keep the real canonical color/depth and preview for the game.
         * Replay the same current pose at the presentation resolution. */
        upper=upper_selected;
        mode=upper_probe(upper);
        work_bind_fbo(GL_FRAMEBUFFER,upper->fbo);
        gl.Disable(GL_SCISSOR_TEST);gl.DepthMask(GL_TRUE);
        work_clear(RGDS_WORK_UPPER);
        prev=NULL;
        if(RGDS_P2_SCOPED_REPLAY)memset(&scope,0,sizeof scope);
        for(size_t i=0;i<rec.nb;i++){
            const struct ReplayBatch *b=&rec.batches[i];
            if(b->preview)continue;
            if(elide_replay_batch(b,prev))continue;
            if(!submit_replay_batch(b,prev,pose,upper,&scope,mode)){end_decal_target();s.frame=0;return 0;}
            prev=b;drawn(b->count);
        }
        end_decal_target();
        discard_upper_depth(upper);
        present_top=upper->color;
        /* No intermediate canonical DRAW activation after the upper
         * pass. The next composition binds default FBO before sampling
         * present_top; any canonical CPU capture names s.fbo itself. */
        if(!RGDS_P2_REPLAY_FBO)work_bind_fbo(GL_FRAMEBUFFER,s.fbo);
        else s.stats.replay_canonical_bind_skips++;
    }
    /* No texture-object wrap mutation: no per-pose restore required. */
    if(s.current){gl.UseProgram(s.current->id);gl.Uniform1i(s.current->pose,0);}
    apply_depth();blend(s.blend);
    if(!check("draw donor replay")){s.frame=0;return 0;}
    if(lazy){
        s.canonical_pending=1;s.canonical_dither_epoch=s.dither_epoch;
        s.canonical_dither_disabled=s.dither_disabled;s.stats.canonical_deferred++;
    }
    /* Hidden canonicals are still real 320x240 draws, but are not
     * presentation work. Preserve the last available upper texture for
     * a settings-menu repaint; never overwrite it with a hidden replay. */
    if(hidden){
        if(held_top)present_top=held_top;
        s.stats.hidden_canonical_only++;
    }
    s.stats.replay_pose_draws++;return 1;
}
int rgds_gles_draw_recorded(unsigned pose){return draw_recorded_impl(pose,0);}
int rgds_gles_draw_hidden_canonical(void){return draw_recorded_impl(3,1);}

/* Resolve the previous canonical image only at a real consumer. No
 * extra GBI walk, simulation update, pose, composition or swap. Render
 * from the same sealed geometry, material order and pinned generations.
 * It may be requested after composing the default framebuffer; restore
 * split bindings and all fixed-function state touched by the replay.
 * Program uniforms are renderer-owned and explicitly installed by the
 * next immediate draw or first batch, never borrowed by game code. */
static int ensure_canonical(void){
    if(!s.canonical_pending)return 1;
    if(!s.ready||s.frame||!s.depth_ready||!rec.sealed||rec.recording||
       rec.preview_batches||rec.logo_done||s.error[0])return fail("invalid deferred canonical lifetime");
    GLint fb,read_fb,view[4],scissor[4],program,vao,active,tex[3],sampler_id[3];
    GLint depth_func,depth_mask,blend_src,blend_dst,blend_as,blend_ad,color_mask[4];
    GLfloat clear_color[4],clear_depth,offset_factor,offset_units;
    const GLenum caps[]={GL_DEPTH_TEST,GL_SCISSOR_TEST,GL_BLEND,GL_POLYGON_OFFSET_FILL};
    GLboolean enabled[sizeof caps/sizeof caps[0]];
    gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);
    gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read_fb);
    gl.GetIntegerv(GL_VIEWPORT,view);gl.GetIntegerv(GL_SCISSOR_BOX,scissor);
    gl.GetIntegerv(GL_CURRENT_PROGRAM,&program);gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
    gl.GetIntegerv(GL_ACTIVE_TEXTURE,&active);
    for(unsigned i=0;i<3;i++){
        gl.ActiveTexture(GL_TEXTURE0+i);
        gl.GetIntegerv(GL_TEXTURE_BINDING_2D,&tex[i]);
        gl.GetIntegerv(GL_SAMPLER_BINDING,&sampler_id[i]);
    }
    gl.GetIntegerv(GL_DEPTH_FUNC,&depth_func);gl.GetIntegerv(GL_DEPTH_WRITEMASK,&depth_mask);
    gl.GetIntegerv(GL_COLOR_WRITEMASK,color_mask);
    gl.GetIntegerv(GL_BLEND_SRC_RGB,&blend_src);gl.GetIntegerv(GL_BLEND_DST_RGB,&blend_dst);
    gl.GetIntegerv(GL_BLEND_SRC_ALPHA,&blend_as);gl.GetIntegerv(GL_BLEND_DST_ALPHA,&blend_ad);
    gl.GetFloatv(GL_COLOR_CLEAR_VALUE,clear_color);gl.GetFloatv(GL_DEPTH_CLEAR_VALUE,&clear_depth);
    gl.GetFloatv(GL_POLYGON_OFFSET_FACTOR,&offset_factor);gl.GetFloatv(GL_POLYGON_OFFSET_UNITS,&offset_units);
    for(unsigned i=0;i<sizeof caps/sizeof caps[0];i++)enabled[i]=gl.IsEnabled(caps[i]);
    unsigned epoch=s.dither_epoch;int disabled=s.dither_disabled;
    s.dither_epoch=s.canonical_dither_epoch;s.dither_disabled=s.canonical_dither_disabled;
    work_bind_fbo(GL_FRAMEBUFFER,s.fbo);gl.BindVertexArray(rec.vao);
    if(RGDS_P2_DEPTH_ONLY)gl.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    gl.Disable(GL_SCISSOR_TEST);gl.DepthMask(GL_TRUE);
    gl.ClearColor(0,0,0,1);gl.ClearDepthf(1);
    work_clear(RGDS_WORK_CANONICAL);s.stats.top_clears++;
    const struct ReplayBatch *prev=NULL;struct ReplayScope scope={0};int ok=1;
    for(size_t i=0;i<rec.nb;i++){
        const struct ReplayBatch *b=&rec.batches[i];
        if(elide_replay_batch(b,prev))continue;
        if(b->preview||!submit_replay_batch(b,prev,3,NULL,&scope,GPU_PROBE_EXACT)){ok=0;break;}
        prev=b;
        s.stats.draws++;s.stats.triangles+=b->count/3u;
    }
    end_decal_target();
    s.dither_epoch=epoch;s.dither_disabled=disabled;
    work_bind_fbo(GL_DRAW_FRAMEBUFFER,(GLuint)fb);
    work_bind_fbo(GL_READ_FRAMEBUFFER,(GLuint)read_fb);
    gl.Viewport(view[0],view[1],view[2],view[3]);
    gl.Scissor(scissor[0],scissor[1],scissor[2],scissor[3]);
    gl.UseProgram((GLuint)program);gl.BindVertexArray((GLuint)vao);
    for(unsigned i=0;i<3;i++){bind(i,(GLuint)tex[i]);gl.BindSampler(i,(GLuint)sampler_id[i]);}
    gl.ActiveTexture((GLenum)active);
    gl.DepthFunc((GLenum)depth_func);gl.DepthMask(depth_mask?GL_TRUE:GL_FALSE);
    if(RGDS_P2_DEPTH_ONLY)gl.ColorMask(!!color_mask[0],!!color_mask[1],!!color_mask[2],!!color_mask[3]);
    gl.BlendFuncSeparate((GLenum)blend_src,(GLenum)blend_dst,(GLenum)blend_as,(GLenum)blend_ad);
    gl.PolygonOffset(offset_factor,offset_units);
    gl.ClearColor(clear_color[0],clear_color[1],clear_color[2],clear_color[3]);
    gl.ClearDepthf(clear_depth);
    for(unsigned i=0;i<sizeof caps/sizeof caps[0];i++)enable(caps[i],enabled[i]);
    s.canonical_pending=0;
    if(!ok||!prev||!check("deferred canonical replay")){
        s.depth_ready=s.depth_cached=0;
        return fail("deferred canonical replay failed");
    }
    s.stats.canonical_materialized++;
    return 1;
}

static void api_init(void){if(!s.ready)fail("platform must create GLES context and call rgds_gles_open first");}
struct GfxRenderingAPI gfx_rgds_gles_api={z01,unload,load,new_shader,lookup,shader_info,constants,new_texture,select_tile,upload,sampler,depth_test,depth_mask,decal,viewport,scissor,blend,draw,api_init,start};
int rgds_gles_finish_top(void){end_decal_target();if(!s.frame||!s.frame_draws)return fail("top frame has no draw");s.frame=0;if(!check("top finish"))return 0;s.depth_ready=s.canonical;s.stats.top_frames++;return 1;}
int rgds_gles_read_top(int x,int y,uint8_t rgba[4]){if(!s.ready||x<0||x>=RGDS_W||y<0||y>=RGDS_H||!rgba||!ensure_canonical())return 0;return read_rgba_target(s.fbo,x,y,1,1,rgba,"readback");}
int rgds_gles_debug_capture_top(uint8_t *rgba,size_t bytes){
    if(!s.ready||s.frame||!s.depth_ready||s.error[0]||!rgba||
       bytes!=RGDS_W*RGDS_H*4u||!ensure_canonical())return 0;
    return read_rgba_target(s.fbo,0,0,RGDS_W,RGDS_H,rgba,"desktop canonical capture");
}
/* Read the actual stacked default framebuffer after canonical composition.
 * Call before swap, with dimensions from SDL's current drawable. */
int rgds_gles_debug_capture_stacked(int w,int h,uint8_t *rgba,size_t bytes){
    if(!s.ready||s.frame||!s.depth_ready||s.error[0]||!rgba||
       w<=0||h<=0||w>4096||h>4096||bytes!=(size_t)w*h*4u)return 0;
    return read_rgba_target(0,0,0,w,h,rgba,"desktop stacked capture");
}
/* GLES3 does not guarantee glReadPixels on a depth attachment. Sample the
 * D24 texture in a separate RGBA8 FBO, then read standard RGBA/UNSIGNED_BYTE.
 * This runs only on the first CPU query of the previous canonical frame,
 * outside active top rendering; all queries for that frame share the copy.
 * Save actual GL state because direct fixture reads and compose can leave
 * different framebuffer/viewport/texture bindings. */
/* Only explicit pause/transition captures may read color back. The
 * donor expects a top-down RGBA5551 image in native u64 texture order.
 * glReadPixels is bottom-up. Never expose an intermediate pose, and
 * do not modify the caller's destination if the GL operation fails. */
int rgds_gles_capture_top5551(void *dst,size_t bytes){
    static uint8_t rgba[RGDS_W*RGDS_H*4];
    if(!s.ready||s.frame||!s.depth_ready||s.error[0]||!dst||
       ((uintptr_t)dst&7u)||bytes!=RGDS_W*RGDS_H*2u)return 0;
    if(!ensure_canonical()||!read_rgba_target(s.fbo,0,0,RGDS_W,RGDS_H,rgba,"canonical color snapshot"))return 0;
    uint16_t *out=dst;
    for(unsigned y=0;y<RGDS_H;y++)for(unsigned x=0;x<RGDS_W;x++){
        const uint8_t *q=rgba+4*((RGDS_H-1-y)*RGDS_W+x);
        out[(y*RGDS_W+x)^3u]=(uint16_t)(((q[0]>>3)<<11)|((q[1]>>3)<<6)|((q[2]>>3)<<1)|1);
    }
    s.stats.color_readbacks++;
    return 1;
}
static int capture_depth(void){
    GLint fb,read_fb,view[4],program,vao,active,tex,sampler0,color_mask[4];
    const GLenum caps[]={GL_DEPTH_TEST,GL_SCISSOR_TEST,GL_BLEND,GL_POLYGON_OFFSET_FILL,GL_DITHER};
    GLboolean enabled[sizeof caps/sizeof caps[0]];
    gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);
    gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read_fb);
    gl.GetIntegerv(GL_VIEWPORT,view);
    gl.GetIntegerv(GL_CURRENT_PROGRAM,&program);
    gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
    gl.GetIntegerv(GL_ACTIVE_TEXTURE,&active);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.GetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
    gl.GetIntegerv(GL_SAMPLER_BINDING,&sampler0);gl.BindSampler(0,0);
    for(unsigned i=0;i<sizeof caps/sizeof caps[0];i++){
        enabled[i]=gl.IsEnabled(caps[i]);
        gl.Disable(caps[i]);
    }
    gl.GetIntegerv(GL_COLOR_WRITEMASK,color_mask);
    gl.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    work_bind_fbo(GL_FRAMEBUFFER,s.depth_fbo);
    gl.Viewport(0,0,RGDS_W,RGDS_H);
    gl.UseProgram(s.depth_program);
    gl.BindVertexArray(s.cvao);
    gl.BindTexture(GL_TEXTURE_2D,s.depth);
    gl.DrawArrays(GL_TRIANGLES,0,3);
    work_read(0,0,RGDS_W,RGDS_H,GL_RGBA,GL_UNSIGNED_BYTE,s.depth_cpu);
    gl.ColorMask(!!color_mask[0],!!color_mask[1],!!color_mask[2],!!color_mask[3]);
    gl.BindTexture(GL_TEXTURE_2D,(GLuint)tex);gl.BindSampler(0,(GLuint)sampler0);
    gl.ActiveTexture((GLenum)active);
    gl.BindVertexArray((GLuint)vao);
    gl.UseProgram((GLuint)program);
    work_bind_fbo(GL_DRAW_FRAMEBUFFER,(GLuint)fb);
    work_bind_fbo(GL_READ_FRAMEBUFFER,(GLuint)read_fb);
    gl.Viewport(view[0],view[1],view[2],view[3]);
    for(unsigned i=0;i<sizeof caps/sizeof caps[0];i++)enable(caps[i],enabled[i]);
    if(!check("canonical depth snapshot"))return 0;
    /* Decode bytes in place; no dependency on host endianness. */
    const uint8_t *bytes=(const uint8_t*)s.depth_cpu;
    for(unsigned i=0;i<RGDS_W*RGDS_H;i++){
        uint32_t value=(uint32_t)bytes[4*i]|((uint32_t)bytes[4*i+1]<<8)|((uint32_t)bytes[4*i+2]<<16);
        s.depth_cpu[i]=value;
    }
    s.depth_cached=1;s.stats.depth_readbacks++;
    return 1;
}
void Port3ds_RequestDepth(void){s.depth_requested=1;}
const uint32_t *Port3ds_GetDepth(int *width,int *height){
    if(width)*width=RGDS_W;
    if(height)*height=RGDS_H;
    if(!s.ready||s.frame||!s.depth_ready||s.error[0])return NULL;
    if(!s.depth_cached&&(!s.depth_requested||!ensure_canonical()||!capture_depth()))return NULL;
    s.depth_requested=0;
    return s.depth_cpu;
}
int rgds_gles_bottom(const uint8_t rgba[RGDS_W*RGDS_H*4]){
    if(!s.ready||!rgba||s.error[0])return 0;
    const size_t stride=RGDS_W*4u;
    int first=0,end=RGDS_H;
    if(RGDS_P2_PANEL_DIRTY&&s.bottom_shadow_valid){
        /* Find the smallest contiguous row span containing all changes.
         * Whole rows keep the old unpack stride, no PixelStore changes,
         * staging allocations or per-pixel scans. Far-apart changes
         * naturally fall back to a larger span/full upload. */
        while(first<end&&!memcmp(rgba+(size_t)first*stride,
            s.bottom_shadow+(size_t)first*stride,stride))first++;
        if(first==end){
            if(!check("bottom unchanged"))return 0;
            s.stats.bottom_unchanged++;return 1;
        }
        while(end>first+1&&!memcmp(rgba+(size_t)(end-1)*stride,
            s.bottom_shadow+(size_t)(end-1)*stride,stride))end--;
    }
    bind(0,s.bottom);
    gl.TexSubImage2D(GL_TEXTURE_2D,0,0,first,RGDS_W,end-first,
        GL_RGBA,GL_UNSIGNED_BYTE,rgba+(size_t)first*stride);
    if(!check("bottom upload")){s.bottom_shadow_valid=0;return 0;}
    size_t bytes=(size_t)(end-first)*stride;
    if(RGDS_P2_PANEL_DIRTY){
        memcpy(s.bottom_shadow+(size_t)first*stride,rgba+(size_t)first*stride,bytes);
        s.bottom_shadow_valid=1;
    }
    s.stats.bottom_uploads++;s.stats.bottom_upload_bytes+=bytes;
    if(first||end!=RGDS_H)s.stats.bottom_partial_uploads++;
    return 1;
}
/* Dobra coordinates are top-left, GLES viewports bottom-left. The
 * framebuffer texture has its top at v=1; CPU rows have top at v=0. */
/* All composition calls below are within one renderer-owned scope.
 * No cached global GL bindings or uniforms across external draws. */
static void compose_use(GLuint program){
    gl.UseProgram(program);s.stats.compose_program_binds++;
}
static void compose_i(GLint loc,int value){
    if(loc>=0){gl.Uniform1i(loc,value);s.stats.compose_uniform_calls++;}
}
static void compose_f(GLint loc,float value){
    if(loc>=0){gl.Uniform1f(loc,value);s.stats.compose_uniform_calls++;}
}
static void compose_layer(int h,DobraRect r,GLuint tex,int top_at_v0,GLint flip,int plain){
    gl.Viewport(r.x,h-r.y-r.h,r.w,r.h);bind(0,tex);
    if(flip>=0)compose_i(flip,top_at_v0);
    else s.stats.compose_flip_skips++;
    gl.DrawArrays(GL_TRIANGLES,0,3);
    if(plain)s.stats.compose_plain_layers++;
    else s.stats.compose_effect_layers++;
}
/* Full-height adjacent rectangles, no bars or uncovered pixels.
 * Drawable dimensions come from SDL_GL_GetDrawableSize in production.
 * All compose draws overwrite RGBA (blend/depth/scissor disabled);
 * cull, stencil and sample state are owned by this GLES renderer.
 * A partial write mask must retain the previous framebuffer channels.
 *
 * A tile renderer may implement glClear as a cheap load-op, so merely
 * dropping the clear can force a load of the previous image. Discard
 * its old contents instead when every channel will be overwritten.
 * This is an optional core GLES3 hint, not a measured Mali speedup. */
static int compose_full_overwrite(const DobraLayout *l,int w,int h){
    if(!RGDS_P2_COMPOSE_DISCARD||s.force_compose_clear||!l->has_lower||
       l->upper.x!=0||l->lower.x!=0||l->upper.w!=w||l->lower.w!=w||
       l->upper.y!=0||l->upper.h<=0||l->upper.h>=h||
       l->lower.y!=l->upper.h||l->lower.h!=h-l->upper.h)return 0;
    GLint mask[4];
    gl.GetIntegerv(GL_COLOR_WRITEMASK,mask);
    return mask[0]&&mask[1]&&mask[2]&&mask[3];
}
int rgds_gles_compose(int w,int h){
    DobraLayout l;
    DobraLayer upper={present_top?present_top:s.top,RGDS_W,RGDS_H,0},lower={s.bottom,RGDS_W,RGDS_H,0};
    /* Do not invalidate the default framebuffer after an earlier
     * renderer failure. A failed frame must not become a swap candidate. */
    if(!s.ready||s.frame||s.error[0]||w<4||h<8||!dobra_layout(w,h,w,h/2,&upper,&lower,&l))
        return fail("invalid composition");
    work_bind_fbo(GL_FRAMEBUFFER,0);gl.Disable(GL_DEPTH_TEST);gl.Disable(GL_SCISSOR_TEST);
    gl.Disable(GL_BLEND);gl.Disable(GL_POLYGON_OFFSET_FILL);
    /* Clear/invalidate ignores the viewport with scissor disabled.
     * Both layers and the overlay install their own viewports. */
    if(!RGDS_P2_COMPOSE_STATE)gl.Viewport(0,0,w,h);
    else s.stats.compose_viewport_skips++;
    gl.ClearColor(0,0,0,1);
    if(compose_full_overwrite(&l,w,h)){
        /* Default FBO uses GL_COLOR, not GL_COLOR_ATTACHMENT0. */
        const GLenum old=GL_COLOR;
        gl.InvalidateFramebuffer(GL_FRAMEBUFFER,1,&old);
        s.stats.compose_full_overwrites++;
    }else{
        gl.Clear(GL_COLOR_BUFFER_BIT);
        s.stats.compose_clears++;
    }
    const int plain=RGDS_P2_COMPOSE_PLAIN&&s.compose_plain!=0;
    const int upper_plain=plain&&!s.filter_mode&&!s.menu_visible;
    compose_use(upper_plain?s.compose_plain:s.compose);
    gl.BindVertexArray(s.cvao);gl.BindSampler(0,0);
    if(!upper_plain){
        /* A filtered/dim upper remains the original shader. With a
         * distinct plain program there is no need to reset its state
         * for the following layers; explicitly install every live value
         * when using the effects shader again. */
        if(plain||s.menu_visible)compose_i(s.compose_dim,s.menu_visible);
        compose_i(s.compose_filter_mode,s.filter_mode);
        compose_f(s.compose_filter_intensity,s.filter_intensity);
    }
    compose_layer(h,l.upper,upper.image,0,upper_plain?s.compose_plain_flip:s.compose_flip,upper_plain);
    GLint flip=plain?s.compose_plain_flip:s.compose_flip;
    if(plain){
        if(!upper_plain)compose_use(s.compose_plain);
    }else{
        compose_i(s.compose_filter_mode,0);
        if(s.menu_visible)compose_i(s.compose_dim,0);
    }
    /* The opaque overlay uses the unfiltered compositor and sets flip=1
     * if it draws. It never changes the program/VAO/sampler or FBO. */
    int overlay=rgds_perf_overlay_compose(&gl,h,l.upper.x,l.upper.y,l.upper.w,l.upper.h,flip);
    if(overlay)s.stats.compose_uniform_calls++;
    compose_layer(h,l.lower,s.bottom,1,(RGDS_P2_COMPOSE_STATE&&overlay)?-1:flip,plain);
    if(s.current)gl.UseProgram(s.current->id);
    apply_depth();blend(s.blend);
    if(!check("compose"))return 0;
    s.stats.compositions++;return 1;
}
int rgds_gles_verify_state(void){
    if(!s.ready||s.frame)return 0;
    while(gl.GetError()!=GL_NO_ERROR){}
    const char *version=(const char*)gl.GetString(GL_VERSION);
    if(!version||strncmp(version,"OpenGL ES 3",11))return fail("GLES 3 context lost on resume");
    s.selected[0]=s.selected[1]=UINT32_MAX;
    last_tile=0;
    /* Force a complete lower-panel restore even when CPU pixels match. */
    s.bottom_shadow_valid=0;
    drain_retired_pool();
    work_bind_fbo(GL_FRAMEBUFFER,0);
    gl.ActiveTexture(GL_TEXTURE0);
    return check("resume verify");
}
int rgds_gles_probe_top(void){
    if(!s.ready||s.frame)return fail("invalid display probe");
    forget_pending_canonical();
    static const float colors[4][3]={{1,0,0},{0,1,0},{0,0,1},{1,1,0}};
    work_bind_fbo(GL_FRAMEBUFFER,s.fbo);gl.Enable(GL_SCISSOR_TEST);
    for(unsigned i=0;i<4;i++){
        gl.Scissor((i&1)*160,i<2?120:0,160,120);
        gl.ClearColor(colors[i][0],colors[i][1],colors[i][2],1);
        gl.Clear(GL_COLOR_BUFFER_BIT);
    }
    gl.Disable(GL_SCISSOR_TEST);s.depth_ready=s.depth_cached=0;
    present_top=s.top;
    return check("display probe");
}
int rgds_gles_open(RgdsGetProc get){if(s.ready||!get)return 0;memset(&s,0,sizeof s);last_tile=0;s.selected[0]=s.selected[1]=UINT32_MAX;s.dither_mode=3;
#define LOAD(ret,name,args) do{void *p=get("gl" #name);if(!p)return fail("missing GLES function gl%s",#name);_Static_assert(sizeof p==sizeof gl.name,"proc pointer ABI");memcpy(&gl.name,&p,sizeof p);}while(0);
RGDS_GL_FUNCTIONS(LOAD)
#undef LOAD
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_dir=getenv("RGDS_P2_SHADER_DUMP_DIR");
    if(audit_dir&&!*audit_dir)audit_dir=NULL;
    memset(audit,0,sizeof audit);
#endif
    const char *probe=getenv("RGDS_P2_GPU_PROBE");
    if(!probe||!strcmp(probe,"exact"))s.gpu_probe=GPU_PROBE_EXACT;
    else if(!strcmp(probe,"flat-rgb"))s.gpu_probe=GPU_PROBE_FLAT_RGB;
    else if(!strcmp(probe,"dec-alias"))s.gpu_probe=GPU_PROBE_DEC_ALIAS;
    else if(!strcmp(probe,"dec-main"))s.gpu_probe=GPU_PROBE_DEC_MAIN;
    else return fail("unknown RGDS_P2_GPU_PROBE (exact, flat-rgb, dec-alias, dec-main)");
    fprintf(stderr,"[p2-gpu-probe] mode=%s scope=upper-presentation-only diagnostic=%d\n",
            probe?probe:"exact",s.gpu_probe!=GPU_PROBE_EXACT);
    const char *trace=getenv("RGDS_P2_MATERIAL_TRACE");
    s.material_trace=trace&&strcmp(trace,"1")==0;
    const char *clear=getenv("RGDS_P2R_COMPOSE_CLEAR"),*keep=getenv("RGDS_P2R_KEEP_UPPER_DEPTH");
    s.force_compose_clear=clear&&strcmp(clear,"1")==0;
    s.keep_upper_depth=keep&&strcmp(keep,"1")==0;
    const char *raw=getenv("RGDS_P2R_RAW_REGISTERS");
    s.raw_registers=raw&&strcmp(raw,"1")==0;
    fprintf(stderr,"[p2r-register-policy] effective_quantized=%d\n",
            RGDS_P2_EFFECTIVE_STATE&&!s.raw_registers);
    fprintf(stderr,"[p2r-fbo-policy] compose_invalidate=%d upper_depth_invalidate=%d\n",
            RGDS_P2_COMPOSE_DISCARD&&!s.force_compose_clear,
            RGDS_P2_DISCARD_UPPER_DEPTH&&!s.keep_upper_depth);
    const char *pool=getenv("RGDS_P2_EXPERIMENTAL_RETIRED_POOL");
    rec.pool_enabled=pool&&strcmp(pool,"1")==0;
    const char *version=(const char*)gl.GetString(GL_VERSION);if(!version||strncmp(version,"OpenGL ES 3",11))return fail("GLES 3 context required");
    gl.GenSamplers(9,s.samplers);
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++){
        GLuint obj=s.samplers[i*3+j];
        gl.SamplerParameteri(obj,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        gl.SamplerParameteri(obj,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        gl.SamplerParameteri(obj,GL_TEXTURE_WRAP_S,wrap(i));
        gl.SamplerParameteri(obj,GL_TEXTURE_WRAP_T,wrap(j));
    }
    if(!check("tile samplers"))goto error;
    s.vs=shader(GL_VERTEX_SHADER,vsrc);if(!s.vs)goto error;
    GLuint cv=shader(GL_VERTEX_SHADER,"#version 300 es\nout vec2 uv;void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=p;gl_Position=vec4(p*2.0-1.0,0,1);}");
    GLuint cf=shader(GL_FRAGMENT_SHADER,
        "#version 300 es\nprecision highp float;in vec2 uv;uniform sampler2D tex;"
        "uniform bool flip_y,dim;uniform int filter_mode;uniform float filter_intensity;out vec4 c;"
        "void main(){c=texture(tex,vec2(uv.x,flip_y?1.0-uv.y:uv.y));"
        "if(filter_mode==1){float sl=0.5-0.5*cos(uv.y*1507.96447);c.rgb*=1.0-filter_intensity*0.45*sl;}"
        "else if(filter_mode==2){float sl=0.5-0.5*cos(uv.y*1507.96447);float gr=0.5-0.5*cos(uv.x*2010.61930);"
        "vec2 e=uv*2.0-1.0;float vig=clamp(1.0-0.18*dot(e,e),0.75,1.0);"
        "c.rgb*=(1.0-filter_intensity*(0.38*sl+0.12*gr))*mix(1.0,vig,filter_intensity);}"
        "if(dim)c.rgb*=0.55;}");
    GLuint df=shader(GL_FRAGMENT_SHADER,
        "#version 300 es\nprecision highp float;precision highp int;\n"
        "uniform highp sampler2D depth_tex;out vec4 c;\n"
        "void main(){float z=texelFetch(depth_tex,ivec2(gl_FragCoord.xy),0).r;"
        "uint d=min(uint(roundEven(clamp(z,0.0,1.0)*16777215.0)),16777215u);"
        "c=vec4(vec3(uvec3(d&255u,(d>>8u)&255u,(d>>16u)&255u))/255.0,1.0);}");
    s.compose=link_program(cv,cf);s.depth_program=link_program(cv,df);
    /* One extra program, sharing the existing vertex shader. Same
     * texture sampling, precision, coordinates and RGBA as effects
     * mode zero. No dynamic filter/dim branch in plain composition. */
    if(RGDS_P2_COMPOSE_PLAIN){
        GLuint pf=shader(GL_FRAGMENT_SHADER,
            "#version 300 es\nprecision highp float;in vec2 uv;uniform sampler2D tex;"
            "uniform bool flip_y;out vec4 c;"
            "void main(){c=texture(tex,vec2(uv.x,flip_y?1.0-uv.y:uv.y));}");
        s.compose_plain=link_program(cv,pf);
        if(pf)gl.DeleteShader(pf);
    }
    if(cv)gl.DeleteShader(cv);
    if(cf)gl.DeleteShader(cf);
    if(df)gl.DeleteShader(df);
    if(!s.compose||!s.depth_program||(RGDS_P2_COMPOSE_PLAIN&&!s.compose_plain))goto error;
    gl.UseProgram(s.depth_program);gl.Uniform1i(gl.GetUniformLocation(s.depth_program,"depth_tex"),0);
    gl.UseProgram(s.compose);gl.Uniform1i(gl.GetUniformLocation(s.compose,"tex"),0);gl.GenVertexArrays(1,&s.cvao);
    s.compose_flip=gl.GetUniformLocation(s.compose,"flip_y");
    s.compose_dim=gl.GetUniformLocation(s.compose,"dim");
    s.compose_filter_mode=gl.GetUniformLocation(s.compose,"filter_mode");
    s.compose_filter_intensity=gl.GetUniformLocation(s.compose,"filter_intensity");
    if(s.compose_plain){
        gl.UseProgram(s.compose_plain);
        gl.Uniform1i(gl.GetUniformLocation(s.compose_plain,"tex"),0);
        s.compose_plain_flip=gl.GetUniformLocation(s.compose_plain,"flip_y");
    }
    gl.GenTextures(1,&s.top);init_tex(s.top,RGDS_W,RGDS_H,NULL);gl.GenTextures(1,&s.bottom);uint8_t *zero=calloc(RGDS_W*RGDS_H,4);if(!zero){fail("bottom allocation");goto error;}init_tex(s.bottom,RGDS_W,RGDS_H,zero);free(zero);
    gl.GenTextures(1,&s.depth);bind(0,s.depth);
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    gl.TexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,RGDS_W,RGDS_H,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    gl.GenFramebuffers(1,&s.fbo);work_bind_fbo(GL_FRAMEBUFFER,s.fbo);
    work_attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s.top,0);
    work_attach(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,s.depth,0);
    if(work_check_fbo(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fail("incomplete native target");goto error;}
    gl.GenTextures(1,&s.depth_rgba);init_tex(s.depth_rgba,RGDS_W,RGDS_H,NULL);
    gl.GenFramebuffers(1,&s.depth_fbo);work_bind_fbo(GL_FRAMEBUFFER,s.depth_fbo);
    work_attach(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s.depth_rgba,0);
    if(work_check_fbo(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fail("incomplete depth snapshot target");goto error;}
    work_bind_fbo(GL_FRAMEBUFFER,s.fbo);
    gl.GenVertexArrays(1,&s.vao);gl.GenBuffers(1,&s.stream);layout(s.vao,s.stream);gl.Disable(GL_CULL_FACE);gl.Disable(GL_BLEND);gl.Disable(GL_SCISSOR_TEST);apply_depth();if(!check("init"))goto error;s.ready=1;return 1;
error:rgds_gles_close();return 0;
}
void rgds_gles_close(void){
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_close();
#endif
    if(s.decal_fbo)gl.DeleteFramebuffers(1,&s.decal_fbo);
    /* Delete all color aliases before deleting any borrowed storage. */
    if(gl.DeleteFramebuffers)gl.DeleteFramebuffers(5,s.decal_aliases);
    memset(s.decal_aliases,0,sizeof s.decal_aliases);
    s.decal_fbo=s.decal_color=s.decal_original=0;s.decal_active=0;
    for(unsigned i=0;i<sizeof upper_targets/sizeof upper_targets[0];i++)
        if(upper_targets[i].fbo)free_upper_target(&upper_targets[i]);
    upper_selected=NULL;
    present_top=0;
    rgds_perf_overlay_gl_close(&gl);
    if(gl.DeleteSamplers)gl.DeleteSamplers(9,s.samplers);
    memset(s.samplers,0,sizeof s.samplers);
    if(preview.fbo)gl.DeleteFramebuffers(1,&preview.fbo);
    if(preview.color)gl.DeleteTextures(1,&preview.color);
    if(preview.depth)gl.DeleteTextures(1,&preview.depth);
    memset(&preview,0,sizeof preview);
    replay_reset(0);
    if(rec.vao)gl.DeleteVertexArrays(1,&rec.vao);
    if(rec.vbo)gl.DeleteBuffers(1,&rec.vbo);
    free(rec.vertices);
    free(rec.batches);
    memset(&rec,0,sizeof rec);
    for(unsigned i=0;i<s.np;i++)gl.DeleteProgram(s.prog[i].id);
    for(unsigned i=0;i<s.nt;i++)gl.DeleteTextures(1,&s.tex[i].id);
    if(s.vs)gl.DeleteShader(s.vs);
    if(s.compose)gl.DeleteProgram(s.compose);
    if(s.compose_plain)gl.DeleteProgram(s.compose_plain);
    s.compose_plain=0;s.bottom_shadow_valid=0;
    if(s.stream)gl.DeleteBuffers(1,&s.stream);
    if(s.vao)gl.DeleteVertexArrays(1,&s.vao);
    if(s.cvao)gl.DeleteVertexArrays(1,&s.cvao);
    if(s.depth_program)gl.DeleteProgram(s.depth_program);
    if(s.depth)gl.DeleteTextures(1,&s.depth);
    if(s.depth_rgba)gl.DeleteTextures(1,&s.depth_rgba);
    if(s.depth_fbo)gl.DeleteFramebuffers(1,&s.depth_fbo);
    if(s.fbo)gl.DeleteFramebuffers(1,&s.fbo);
    if(s.top)gl.DeleteTextures(1,&s.top);
    if(s.bottom)gl.DeleteTextures(1,&s.bottom);
    s.ready=0;s.np=s.nt=0;
#if RGDS_P2_SHADER_INDEX
    memset(&s.shader_index,0,sizeof s.shader_index);
#endif
    s.vs=s.compose=s.stream=s.vao=s.cvao=s.depth=s.fbo=s.top=s.bottom=s.depth_program=s.depth_rgba=s.depth_fbo=0;
    s.current=NULL;s.frame=s.depth_ready=s.depth_cached=s.depth_requested=0;
}
