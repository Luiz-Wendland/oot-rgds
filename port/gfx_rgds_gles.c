#define _POSIX_C_SOURCE 200809L
#include "gfx_rgds_gles.h"
#include "perf_overlay.h"
#include "dobra_frame.h"
#include "gl_dispatch.h"
#include "rgds_shader_pool.h"
#include "rgds_shader_source.h"
#include "rgds_texture_resources.h"
#include "rgds_replay_record.h"
#include "rgds_replay_state.h"
#include "rgds_compositor.h"
#include "rgds_render_targets.h"
#include "record_trace_timing.h"
#include "p3_pass_census.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <limits.h>
#include <math.h>
#include <time.h>
#define SHADER_LIMIT RGDS_SHADER_INDEX_LIMIT
static struct rgds_gl_dispatch gl;
#ifdef RGDS_HOST_SHADER_AUDIT
static const char *audit_dir;
struct HostShaderAudit {uint64_t draws,triangles,pixel_bound,scissor_bound,early_depth,depth_writes,blended; unsigned filter_pairs,filter[2],source_bytes;};
static struct HostShaderAudit audit[SHADER_LIMIT];
#endif
static struct {
    struct ShaderProgram *current;
    GLuint vs,stream,vao;
    int canonical,depth_ready,depth_cached,depth_requested;
    int canonical_pending,canonical_force,canonical_dither_disabled;
    unsigned canonical_dither_epoch;
    uint32_t depth_cpu[RGDS_W*RGDS_H];
    struct GfxCombineConsts cc;
    unsigned dither_mode,dither_epoch;
    int dither_disabled,vanishing_paths;
    struct RgdsRenderStats stats;
    struct RgdsStallSpan shader_stall;
    int material_trace;
    unsigned shader_exact;
    int record_trace_enabled,record_trace_active;
    uint64_t record_trace_start_ns,record_trace_begin_end_ns;
    /* Diagnostic, fixed for a context lifetime. These disable only
     * GLES invalidate hints, never shader equations or target sizes. */
    int raw_registers;
    enum GpuProbe gpu_probe;
    unsigned material_trace_lines;
    uint32_t material_trace_seen[SHADER_LIMIT];
    int vp[4],sc[4],sc_on;
    int blend,depthtest,depthmask,decal,ready,frame,frame_draws;
    unsigned presentation_epoch;
    char error[1024];
} s;
static struct RgdsShaderPool shaders;
static struct RgdsReplayRecord rec;
static struct RgdsCompositor compositor;
static struct RgdsRenderTargets targets;
static struct RgdsTextureResources textures;
static const struct RgdsTextureServices texture_services;
/* A deferred target is valid only while this exact sealed record owns
 * its VBO and pinned texture generations. Retirement is a hard boundary;
 * never return stale color/depth as if the missing pass had happened. */
static void forget_pending_canonical(void){
    if(s.canonical_pending){
        s.canonical_pending=0;s.depth_ready=s.depth_cached=0;
        s.stats.canonical_unneeded++;
        if(rgds_p3_pass_census_enabled())
            rgds_p3_pass_census_note_lazy(RGDS_P3_LAZY_UNNEEDED);
    }
}
static void replay_reset(int retain) {
    forget_pending_canonical();s.canonical_force=0;
    /* Only record_begin may retain retired images. Abort/close drain
     * everything. No batch from this record can be replayed. */
    rgds_textures_retire_record(&textures,&texture_services,retain);
    rgds_record_reset(&rec);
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
int rgds_gles_batch_census(struct RgdsBatchCensus *out){
    if(!s.ready||!rec.census_enabled||!out)return 0;
    *out=rec.census_total;return 1;
}
struct RgdsStallSpan rgds_gles_take_shader_stall_window(void){
    struct RgdsStallSpan out=s.shader_stall;
    s.shader_stall=(struct RgdsStallSpan){0};
    return out;
}
static int check(const char *where){GLenum e=gl.GetError();return e==GL_NO_ERROR&&!s.error[0]?1:fail("%s: GLES error 0x%x",where,e);}
static uint64_t record_trace_now(void){
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)||t.tv_sec<=0||t.tv_nsec<0||
       t.tv_nsec>=1000000000L)return 0;
    if((uint64_t)t.tv_sec>(UINT64_MAX-(uint64_t)t.tv_nsec)/1000000000u)return 0;
    return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;
}
static void record_trace_clear(void){
    s.record_trace_active=0;
    s.record_trace_start_ns=s.record_trace_begin_end_ns=0;
}
static const struct RgdsComposeServices compose_services={&gl,&s.stats,fail,check};
static const struct RgdsTargetServices target_services={&gl,&s.stats,fail,check};
static GLuint shader(GLenum kind,const char *src){GLuint sh=gl.CreateShader(kind);GLint ok=0;if(!sh){fail("CreateShader");return 0;}gl.ShaderSource(sh,1,&src,NULL);gl.CompileShader(sh);gl.GetShaderiv(sh,GL_COMPILE_STATUS,&ok);if(!ok){char log[768]={0};gl.GetShaderInfoLog(sh,sizeof log,NULL,log);fail("shader compile: %s",log);gl.DeleteShader(sh);return 0;}return sh;}
static GLuint link_program(GLuint vs,GLuint fs){if(!vs||!fs)return 0;GLuint p=gl.CreateProgram();GLint ok=0;if(!p){fail("CreateProgram");return 0;}gl.AttachShader(p,vs);gl.AttachShader(p,fs);gl.LinkProgram(p);gl.GetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){char log[768]={0};gl.GetProgramInfoLog(p,sizeof log,NULL,log);fail("shader link: %s",log);gl.DeleteProgram(p);return 0;}return p;}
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
    unsigned slot=(unsigned)(p-shaders.slots);char name[80];
    snprintf(name,sizeof name,"%016llx-%08x.frag",(unsigned long long)p->key,(unsigned)p->flags);
    FILE *fp=audit_file(name,"wb");size_t n=strlen(src);
    if(fwrite(src,1,n,fp)!=n||fclose(fp))abort();
    audit[slot].source_bytes=(unsigned)n;
}
static void audit_filter(const struct ShaderProgram *p,int a,int b){
    if(!audit_dir)return;
    unsigned slot=(unsigned)(p-shaders.slots);
    if(a<0||a>3||b<0||b>3)abort();
    audit[slot].filter[0]=(unsigned)a;audit[slot].filter[1]=(unsigned)b;
}
/* Host-only per-submission bound. A full target per triangle is the
 * fallback when scissor inputs are extreme. This never estimates
 * projected geometry, clip-W behavior or occlusion. */
static uint64_t audit_scissor_area(const int *r,int width,int height){
    if(!r)return (uint64_t)width*height;
    if(r[0]<-32768||r[0]>32768||r[1]<-32768||r[1]>32768||
       r[2]<0||r[2]>32768||r[3]<0||r[3]>32768)return (uint64_t)width*height;
    int x0=rgds_scaled_edge(r[0],RGDS_W,width),y0=rgds_scaled_edge(r[1],RGDS_H,height);
    int x1=rgds_scaled_edge((int64_t)r[0]+r[2],RGDS_W,width);
    int y1=rgds_scaled_edge((int64_t)r[1]+r[3],RGDS_H,height);
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>width)x1=width;
    if(y1>height)y1=height;
    return x1>x0&&y1>y0?(uint64_t)(x1-x0)*(y1-y0):0;
}
static void audit_draw(const struct ShaderProgram *p,enum RgdsWorkTarget target,uint64_t tris,
                       const int *scissor,int natural_depth,int depthmask,int blending){
    if(!audit_dir)return;
    struct HostShaderAudit *a=&audit[p-shaders.slots];
    unsigned f0=p->sampler_loc[0]>=0?a->filter[0]:0;
    unsigned f1=p->sampler_loc[1]>=0?a->filter[1]:0;
    a->draws++;a->triangles+=tris;a->filter_pairs|=1u<<(4u*f0+f1);
    int width=target==RGDS_WORK_UPPER&&targets.upper_selected?targets.upper_selected->width:RGDS_W;
    int height=target==RGDS_WORK_UPPER&&targets.upper_selected?targets.upper_selected->height:RGDS_H;
    a->pixel_bound+=(uint64_t)width*height*tris;
    a->scissor_bound+=audit_scissor_area(scissor,width,height)*tris;
    a->early_depth+=!!natural_depth;a->depth_writes+=!!depthmask;a->blended+=!!blending;
}
static void audit_close(void){
    if(!audit_dir)return;
    FILE *fp=audit_file("census.jsonl","w");
    for(unsigned i=0;i<shaders.count;i++){
        const struct ShaderProgram *p=&shaders.slots[i];
        const struct HostShaderAudit *a=&audit[i];
        unsigned live=(p->sampler_loc[0]>=0?1u:0u)|(p->sampler_loc[1]>=0?2u:0u);
        unsigned uniforms=(p->prim>=0)+(p->env>=0)+(p->fog>=0)+(p->lod>=0)+(p->plod>=0)+
            (p->filter0>=0)+(p->filter1>=0)+(p->blend>=0)+(p->dither>=0)+(p->dither_width>=0)+
            (p->alpha_ref>=0)+(p->blend_weight>=0)+(p->decal_slope>=0);
        if(fprintf(fp,"{\"key\":\"%016llx\",\"flags\":\"%08x\",\"live_samplers\":%u,\"active_material_uniforms\":%u,\"late_tex_mask\":%u,\"source_bytes\":%u,\"draws\":%llu,\"triangles\":%llu,\"full_target_triangle_pixel_bound\":%llu,\"scissor_triangle_pixel_bound\":%llu,\"natural_early_depth_draws\":%llu,\"depth_write_draws\":%llu,\"blended_draws\":%llu,\"filter_pairs\":%u}\n",
            (unsigned long long)p->key,(unsigned)p->flags,live,uniforms,rgds_shader_late_tex_mask(p->key,p->flags),
            a->source_bytes,(unsigned long long)a->draws,(unsigned long long)a->triangles,
            (unsigned long long)a->pixel_bound,(unsigned long long)a->scissor_bound,
            (unsigned long long)a->early_depth,(unsigned long long)a->depth_writes,(unsigned long long)a->blended,a->filter_pairs)<0)abort();
    }
    if(fclose(fp))abort();
    audit_dir=NULL;
}
#endif
static inline struct ShaderProgram *lookup(uint64_t k,uint32_t f){return rgds_shader_pool_lookup(&shaders,&s.stats,k,f);}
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
static struct ShaderProgram *new_shader(uint64_t k,uint32_t f){struct ShaderProgram *p=lookup(k,f);if(p){load(p);return p;}if(!rgds_shader_pool_can_create(&shaders,f)){fail("shader key capacity or flags");return NULL;}uint64_t begin=shader_now_ns();char b[8192];if(!rgds_shader_fragment_source_ex(b,sizeof b,k,f,s.shader_exact)){fail("fragment source overflow");return NULL;}GLuint fs=shader(GL_FRAGMENT_SHADER,b);GLuint id=link_program(s.vs,fs);if(fs)gl.DeleteShader(fs);if(!id)return NULL;
    p=rgds_shader_pool_publish(&shaders,k,f,id);
    if(!p){gl.DeleteProgram(id);fail("shader index insertion");return NULL;}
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
/* Shared resource-owner accounting, no extra GL operations. */
static inline void work_bind_fbo(GLenum target,GLuint id){rgds_target_bind(&target_services,target,id);}
static inline void work_read(GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,void *pixels){
    rgds_target_read(&target_services,x,y,w,h,format,type,pixels);
}
static void work_clear(enum RgdsWorkTarget target){
    gl.Clear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    s.stats.work.pass_clears[target]++;
    if(rgds_p3_pass_census_enabled())
        rgds_p3_pass_census_note_clear((unsigned)target);
}
static inline void bind(unsigned unit,GLuint t){rgds_target_bind_texture(&target_services,unit,t);}
static void init_tex(GLuint t,int w,int h,const void *data){rgds_target_init_texture(&target_services,t,w,h,data);}
int rgds_gles_prepare_resolution(int preset,int width,int height){
    if(!s.ready||s.frame||rec.recording||s.error[0])return 0;
    return rgds_targets_prepare_upper(&targets,&target_services,preset,width,height);
}
void rgds_gles_select_resolution(int preset){
    if(!s.ready||s.frame||rec.recording||s.error[0]||!rgds_targets_select_upper(&targets,preset))
        fprintf(stderr,"[rgds-gles] resolution selection rejected: preset=%d\n",preset);
}
/* The donor ABI retains its context-free callbacks. Resource operations
 * use the explicit context owner; draw policy stays in this backend. */
static const struct RgdsTextureServices texture_services={&gl,&s.stats,fail,check};
static uint32_t new_texture(void){
    if(!s.ready||s.error[0])return UINT32_MAX;
    return rgds_textures_new(&textures,&texture_services);
}
static void select_tile(int tile,uint32_t id){
    if(s.error[0])return;
    rgds_textures_select(&textures,&texture_services,tile,id,rec.recording);
}
static void upload(uint8_t *rgba,int w,int h){
    if(s.error[0])return;
    rgds_textures_upload(&textures,&texture_services,rgba,w,h,rec.recording||rec.sealed);
}
static void sampler(int unit,bool linear,uint32_t cms,uint32_t cmt){
    if(s.error[0])return;
    rgds_textures_sampler(&textures,&texture_services,unit,linear,cms,cmt);
}
static inline void bind_sampler(unsigned unit,unsigned cms,unsigned cmt){
    rgds_texture_bind_sampler(&textures,&gl,unit,cms,cmt);
}
static void enable(GLenum e,int v){if(v)gl.Enable(e);else gl.Disable(e);}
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
    int slot=rgds_shader_variant_slot(p->flags,flags);
    if(slot<=0){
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
    if(RGDS_P195_DECAL_COMPARE_ENABLED&&rgds_decal_offset_active(test,write,mode))
        flags|=RGDS_SHADER_OPT_DECAL_COMPARE;
#if RGDS_P2_DRAW_VARIANTS
    if(depth_only_draw(flags,blending)){
        struct ShaderProgram *v=resolve_draw_variant(p,flags|RGDS_SHADER_OPT_DEPTH_ONLY,
                                                    rgds_shader_pool_optional(&shaders));
        if(v||s.error[0])return v;
    }
    return resolve_draw_variant(p,flags,1);
#else
    /* Original indexed lookup path for isolated reference comparison. */
    if(depth_only_draw(flags,blending)&&
       (lookup(p->key,flags|RGDS_SHADER_OPT_DEPTH_ONLY)||rgds_shader_pool_optional(&shaders)))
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
                          int depthtest,int depthmask,const int *scissor,int replay){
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
    if(rgds_p3_pass_census_enabled())
        rgds_p3_pass_census_note_draw((unsigned)target,(unsigned)cls,
            (unsigned)tris,(unsigned)replay);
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
        unsigned slot=(unsigned)(p-shaders.slots);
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
                          int depthtest,int depthmask,const int *scissor,int replay){
    uint32_t flags=p->flags;
    int masked=depth_only_draw(flags,blending);
    /* GL_ZERO,GL_ONE preserves every destination RGBA component in the
     * existing normalized targets. Mask all four components instead.
     * Keep the real depth test/write and shader discard, never reorder.
     * Scope the mask to this draw: clears, composition, preview and
     * subsequent ordinary batches cannot inherit it. */
    if(masked)gl.ColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    gl.DrawArrays(GL_TRIANGLES,first,count);
    note_geometry(p,blending,target,count,depthtest,depthmask,scissor,replay);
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
static void end_decal_target(void){rgds_targets_end_decal(&targets,&target_services);}
static void discard_upper_depth(const struct UpperTarget *upper){
    rgds_targets_discard_upper_depth(&targets,&target_services,upper);
}
static int select_decal_target(uint32_t flags,const struct UpperTarget *upper,int is_preview){
    return rgds_targets_select_decal(&targets,&target_services,flags,upper,is_preview,textures.samplers[8]);
}
/* Depth write can be enabled independently of compare in the N64. */
static void apply_depth(void){
    if(defer_record(5))return;
    enable(GL_DEPTH_TEST,s.depthtest||s.depthmask);
    gl.DepthFunc(s.depthtest?GL_LEQUAL:GL_ALWAYS);
    gl.DepthMask(s.depthmask);
    enable(GL_POLYGON_OFFSET_FILL,!RGDS_P195_DECAL_COMPARE_ENABLED&&rgds_decal_offset_active(s.depthtest,s.depthmask,s.decal));
    gl.PolygonOffset(rgds_decal_factor(s.vanishing_paths,s.depthtest,s.depthmask,s.decal,0,NULL),-1.0f);
}
static void depth_test(bool v){s.depthtest=v;apply_depth();}
static void depth_mask(bool v){s.depthmask=v;apply_depth();}
static void decal(bool v){s.decal=v;apply_depth();}
static void blend(bool v){s.blend=v;if(defer_record(2))return;enable(GL_BLEND,v);rgds_blend_factors(&gl,s.current?s.current->flags:0);}
static void viewport(int x,int y,int w,int h){if(w<0||h<0){fail("invalid viewport");return;}s.vp[0]=x;s.vp[1]=y;s.vp[2]=w;s.vp[3]=h;if(!defer_record(1))gl.Viewport(x,y,w,h);}
static void scissor(int x,int y,int w,int h){if(w<0||h<0){fail("invalid scissor");return;}s.sc[0]=x;s.sc[1]=y;s.sc[2]=w;s.sc[3]=h;s.sc_on=1;if(!defer_record(2)){gl.Enable(GL_SCISSOR_TEST);gl.Scissor(x,y,w,h);}}
static bool z01(void){return false;}
static void layout(GLuint vao,GLuint vbo){gl.BindVertexArray(vao);gl.BindBuffer(GL_ARRAY_BUFFER,vbo);for(unsigned i=0;i<3;i++){gl.EnableVertexAttribArray(i);gl.VertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,13*sizeof(float),(void*)(uintptr_t)(i*4*sizeof(float)));}}
static int draw_textures(void) {
    if (!s.frame || !s.current || s.error[0])
        return fail("draw outside active frame/program");
    for (unsigned i=0; i<2; ++i) {
        if (!(s.current->flags & (SHADER_OPT_TEX0<<i))) continue;
        if (textures.selected[i]>=textures.nt || !textures.tex[textures.selected[i]].id || textures.tex[textures.selected[i]].w<=0 || textures.tex[textures.selected[i]].h<=0)
            return fail("missing texture data");
        /* Preserve the donor's validation even for an unused flagged
         * sampler. The linked program alone determines actual liveness. */
        if(!defer_record(3)&&(!RGDS_P2_LIVE_SAMPLERS||s.current->sampler_loc[i]>=0)){
            bind(i,textures.tex[textures.selected[i]].id);
            bind_sampler(i,textures.tile_sampler[i].cms,textures.tile_sampler[i].cmt);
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
    int old_mode=compositor.filter_mode;
    float old_intensity=compositor.filter_intensity;
    rgds_compositor_set_filter(&compositor,mode,intensity_pct);
    if(old_mode!=compositor.filter_mode||old_intensity!=compositor.filter_intensity)
        s.presentation_epoch++;
}
void rgds_gles_set_menu_visible(int visible){
    int old=compositor.menu_visible;
    rgds_compositor_set_menu(&compositor,visible);
    if(old!=compositor.menu_visible)s.presentation_epoch++;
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
        if(rgds_texture_constant_filter_bypass(textures.constant_bypass_enabled,
                                               p->flags,unit,t,filter)){
            textures.constant_filter_bypasses++;return 0;
        }
        if(RGDS_P2_STRIP_FILTER&&((t->w>1&&t->h==1)||(t->w==1&&t->h>1))){
            s.stats.strip_filter_batches++;return t->h==1?2:3;
        }
    }
    return filter;
}
static int immediate_filter(const struct ShaderProgram *p,unsigned unit){
    unsigned id=textures.selected[unit];
    return id<textures.nt?effective_filter(p,unit,&textures.tex[id],textures.tile_sampler[unit].filter):0;
}
static void common_uniforms(const struct ShaderProgram *p) {
    rgds_uniform_cc_color(&gl,p,p->prim,s.cc.prim);
    rgds_uniform_cc_color(&gl,p,p->env,s.cc.env);
    rgds_uniform_fog_color(&gl,p,s.cc.fog);
    rgds_uniform_cc_scalar(&gl,p,p->lod,s.cc.lod_frac);
    rgds_uniform_cc_scalar(&gl,p,p->plod,s.cc.prim_lod_frac);
    if(p->alpha_ref>=0)gl.Uniform1f(p->alpha_ref,rgds_alpha_cutoff(p->flags,s.cc.alpha_ref));
    if(p->blend_weight>=0)gl.Uniform1f(p->blend_weight,rgds_blend_weight(p->flags,s.cc.fog[3]));
    int f0=immediate_filter(p,0),f1=immediate_filter(p,1);
    gl.Uniform1i(p->filter0,f0);
    gl.Uniform1i(p->filter1,f1);
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_filter(p,f0,f1);
#endif
    gl.Uniform1i(p->blend,s.blend);
    if(p->dither>=0)gl.Uniform1i(p->dither,rgds_dither_uniform(s.dither_mode,s.dither_epoch,s.dither_disabled));
    if(p->dither_width>=0)gl.Uniform1i(p->dither_width,0);
}
static int prep_draw(const struct ShaderProgram **actual) {
    if (rec.recording) return fail("immediate draw during immutable recording");
    if (!draw_textures()) return 0;
    struct ShaderProgram *p=draw_program(s.current,s.depthtest,s.depthmask,s.decal,s.blend);
    if(!p||!select_decal_target(p->flags,NULL,0))return 0;
    gl.UseProgram(p->id);
    common_uniforms(p);
    if(p->decal_slope>=0)gl.Uniform1f(p->decal_slope,-rgds_decal_factor(s.vanishing_paths,s.depthtest,s.depthmask,s.decal,0,NULL));
    rgds_blend_factors(&gl,p->flags);
    gl.Uniform1i(p->pose,0);
    *actual=p;return 1;
}

static void drawn(size_t n){s.stats.draws++;s.stats.triangles+=n/3;s.frame_draws++;}
static void draw(float *v,size_t len,size_t tris){if(!tris)return;if(!v||tris>(size_t)INT_MAX/3||tris>SIZE_MAX/39||len!=tris*3*13||len>PTRDIFF_MAX/sizeof(float)){fail("donor vertex stride/count mismatch");return;}const struct ShaderProgram *actual=NULL;if(!prep_draw(&actual)||!actual)return;gl.BindVertexArray(s.vao);gl.BindBuffer(GL_ARRAY_BUFFER,s.stream);gl.BufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(len*sizeof(float)),v,GL_STREAM_DRAW);draw_geometry(actual,s.blend,RGDS_WORK_CANONICAL,0,(GLsizei)(tris*3),s.depthtest,s.depthmask,s.sc_on?s.sc:NULL,0);s.stats.streamed_bytes+=len*sizeof(float);drawn(tris*3);}
static void start_impl(int replay,const struct UpperTarget *upper){
    if(!s.ready||s.frame){fail("invalid top frame lifetime");return;}
    end_decal_target();
    forget_pending_canonical();
    if(!replay)s.dither_epoch=(s.dither_epoch+1u)&0x1fffffffu;
    s.canonical=1;s.depth_ready=s.depth_cached=0;
    if(!rec.recording)targets.present_top=upper?upper->color:targets.top;
    if(!defer_record(1))work_bind_fbo(GL_FRAMEBUFFER,upper?upper->fbo:targets.fbo);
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
static void start(void){
    if(!rec.recording&&s.ready&&!s.frame&&!s.error[0]&&rgds_p3_pass_census_enabled())
        rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_IMMEDIATE,0,0,
            RGDS_P3_TGT_CANONICAL,RGDS_W,RGDS_H,0);
    start_impl(0,NULL);
}

/* These entry points run on the context owner. Record failure is explicit:
 * never count a copied image or an incomplete record as a rendered pose. */
int rgds_gles_record_begin(void){
    if(s.record_trace_enabled)record_trace_clear();
    uint64_t trace_start=s.record_trace_enabled?record_trace_now():0;
    if(!s.ready||s.frame||rec.recording||s.error[0])return 0;
    replay_reset(1);rgds_record_begin(&rec,s.vanishing_paths);
    if(s.record_trace_enabled){
        uint64_t trace_end=record_trace_now();
        if(trace_start&&trace_end>=trace_start){
            s.record_trace_active=1;s.record_trace_start_ns=trace_start;
            s.record_trace_begin_end_ns=trace_end;
        }
    }
    return 1;
}
void rgds_gles_record_abort(void){
    if(s.record_trace_enabled)record_trace_clear();
    end_decal_target();s.frame=0;replay_reset(0);
    /* The game-owned destination must never survive a rejected record. */
    targets.preview.dst=NULL;targets.preview.complete=0;
}
int rgds_gles_preview_pending(void){return targets.preview.dst!=NULL;}
int rgds_gles_request_preview(void *dst,unsigned w,unsigned h){
    if(!s.ready||s.frame||rec.recording||!dst||((uintptr_t)dst&7u)||w!=PREVIEW_W||h!=PREVIEW_H)return 0;
    if(targets.preview.dst)return targets.preview.dst==dst&&!targets.preview.complete;
    targets.preview.dst=dst;targets.preview.complete=0;return 1;
}
int rgds_gles_record_target(const void *addr,unsigned width){
    if(!rec.recording)return 0;
    rec.target=targets.preview.dst&&addr==targets.preview.dst;
    return !rec.target||width==PREVIEW_W||fail("preview color image width mismatch");
}
void *rgds_gles_take_preview(size_t *bytes){
    if(bytes)*bytes=0;
    if(!targets.preview.complete||s.frame)return NULL;
    void *dst=targets.preview.dst;targets.preview.dst=NULL;targets.preview.complete=0;
    if(bytes)*bytes=PREVIEW_W*PREVIEW_H*2u;
    return dst;
}
static int preview_open(void){return rgds_targets_open_preview(&targets,&target_services);}
static int read_rgba_target(GLuint fbo,int x,int y,int w,int h,void *out,const char *label){
    return rgds_targets_read_rgba(&target_services,fbo,x,y,w,h,out,label);
}
static int preview_capture(void){return rgds_targets_capture_preview(&targets,&target_services);}
void rgds_gles_record_logo_mark(int end){rgds_record_logo_mark(&rec,end);}
int rgds_gles_record_batch(const float *v,const float *alt,size_t n){
    if(!rec.recording||!s.frame||!v||!alt||!n||n%3||n>REC_VERTEX_LIMIT-rec.nv||!draw_textures())return fail("invalid donor replay batch");
    if(!rgds_record_prepare_vertices(&rec,n,fail))return 0;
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
        unsigned id=textures.selected[i];b->tex[i]=rgds_textures_pin(&textures,id);b->tex_slot[i]=id;
        b->tex[i].filter=effective_filter(b->program,i,&b->tex[i],textures.tile_sampler[i].filter);
        b->tex[i].cms=textures.tile_sampler[i].cms;b->tex[i].cmt=textures.tile_sampler[i].cmt;
    }
    memcpy(b->vp,s.vp,sizeof b->vp);memcpy(b->sc,s.sc,sizeof b->sc);
    b->sc_on=s.sc_on;b->blend=s.blend;b->depthtest=s.depthtest;b->depthmask=s.depthmask;b->decal=s.decal;
    return rgds_record_append(&rec,b,v,alt,n,targets.preview.dst!=NULL,s.raw_registers,&s.stats,fail);
}
int rgds_gles_record_seal(void){
    int trace_active=s.record_trace_enabled&&s.record_trace_active;
    uint64_t trace_start=trace_active?s.record_trace_start_ns:0;
    uint64_t begin_end_ns=trace_active?s.record_trace_begin_end_ns:0;
    uint64_t seal_start=trace_active?record_trace_now():0;
    if(targets.preview.dst&&!rec.preview_batches)fail("requested preview has no recorded draws");
    if(!rec.recording||!s.frame||!rec.nv||s.error[0]){rgds_gles_record_abort();return 0;}
    rgds_record_upload(&rec,&gl,&s.stats);
    s.frame=0;
    if(!check("seal donor replay")){rgds_gles_record_abort();return 0;}
    rgds_record_publish_sealed(&rec,&s.stats);
    if(rgds_p3_pass_census_enabled())
        rgds_p3_pass_census_note_record_sealed((unsigned)rec.nb,(unsigned)rec.nv);
    uint64_t seal_end=trace_active?record_trace_now():0;
    if(trace_active)record_trace_clear();
    struct RgdsRecordTraceTiming timing;
    if(trace_active&&rgds_record_trace_timing(trace_start,begin_end_ns,seal_start,seal_end,&timing)){
        fprintf(stderr,"[rgds-record-trace] start_ns=%llu end_ns=%llu begin_ns=%llu seal_ns=%llu mixed_ns=%llu\n",
            (unsigned long long)trace_start,(unsigned long long)seal_end,
            (unsigned long long)timing.begin_ns,
            (unsigned long long)timing.seal_ns,
            (unsigned long long)timing.mixed_ns);
    }
    return 1;
}
/* A probe never changes the immutable record, pinning, merge/elision
 * decisions or canonical/preview passes. Only high-resolution gameplay
 * presentation may select a different linked program. */
static enum GpuProbe upper_probe(const struct UpperTarget *upper){
    return s.gpu_probe&&upper&&!rec.preview_batches&&!targets.preview.dst&&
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
static int submit_replay_batch(const struct ReplayBatch *b,const struct ReplayBatch *prev,
                               unsigned pose,const struct UpperTarget *upper,struct ReplayScope *scope,
                               enum GpuProbe mode){
    const struct ShaderProgram *p=probe_program(b->program,mode);
    if(!p)return 0;
    uint32_t target_flags=b->program->flags;
    if(mode==GPU_PROBE_DEC_MAIN)target_flags&=~RGDS_SHADER_OPT_DECAL_COMPARE;
    int decal_was_active=targets.decal_active;
    GLuint decal_was_original=targets.decal_original;
    if(!select_decal_target(target_flags,upper,b->preview))return 0;
    if(decal_was_active!=targets.decal_active||
       (decal_was_active&&targets.decal_active&&decal_was_original!=targets.decal_original))
        rgds_replay_invalidate_active_texture(scope);
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_filter(p,b->tex[0].filter,b->tex[1].filter);
#endif
    const struct RgdsReplayContext context={
        &gl,&textures,shaders.slots,&s.stats,s.dither_epoch,
        s.dither_disabled,rec.vanishing_paths,s.raw_registers
    };
    rgds_replay_apply(&context,b,prev,pose,upper,scope,p,mode);
    /* Attribute material counts to the original record, not linked-out
     * samplers in a diagnostic shader. Geometry and ordering stay fixed. */
    draw_geometry(b->program,b->blend,b->preview?RGDS_WORK_PREVIEW:
                  upper?RGDS_WORK_UPPER:RGDS_WORK_CANONICAL,
                  (GLint)b->first,(GLsizei)b->count,b->depthtest,b->depthmask,b->sc_on?b->sc:NULL,1);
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
    if(!prev||rec.logo_open||rec.logo_done||rec.preview_batches||targets.preview.dst||b->preview)return 0;
    if(b->skip_reason==SKIP_EMPTY_SCISSOR){
        s.stats.work.empty_scissor_draws_elided++;
        s.stats.work.empty_scissor_triangles_elided+=b->count/3u;
        if(rgds_p3_pass_census_enabled())
            rgds_p3_pass_census_note_elide(1,b->count/3u);
        return 1;
    }
    if(b->skip_reason==SKIP_CONST_ALPHA){
        s.stats.work.const_alpha_draws_elided++;
        s.stats.work.const_alpha_triangles_elided+=b->count/3u;
        if(rgds_p3_pass_census_enabled())
            rgds_p3_pass_census_note_elide(2,b->count/3u);
        return 1;
    }
    if(RGDS_P2_ELIDE_NO_EFFECT&&!b->depthmask&&depth_only_draw(b->program->flags,b->blend)){
        s.stats.elided_no_effect_draws++;
        s.stats.elided_no_effect_triangles+=b->count/3u;
        if(rgds_p3_pass_census_enabled())
            rgds_p3_pass_census_note_elide(3,b->count/3u);
        return 1;
    }
    return 0;
}
static int draw_recorded_impl(unsigned pose,int hidden){
    if(!rec.sealed||s.frame||pose<1||pose>3||s.error[0])return 0;
    if(hidden&&(pose!=3||targets.preview.dst||rec.preview_batches))return 0;
    GLuint held_top=targets.present_top;
    const struct UpperTarget *selected=hidden?targets.upper_selected:
        targets.scanout_selected?targets.scanout_selected:targets.upper_selected;
    const int lazy=RGDS_P2_LAZY_CANONICAL&&!hidden&&pose==3&&selected&&
        !s.canonical_force&&!targets.preview.dst&&!rec.preview_batches&&!rec.logo_done;
    if(pose==3)s.canonical_force=0;
    const struct UpperTarget *upper=pose==3&&!lazy?NULL:selected;
    enum GpuProbe mode=upper_probe(upper);
    if(rgds_p3_pass_census_enabled()){
        rgds_p3_pass_census_note_pose(pose,(unsigned)hidden);
        unsigned kind=pose==1?RGDS_P3_PASS_POSE_1:
            pose==2?RGDS_P3_PASS_POSE_2:
            hidden?RGDS_P3_PASS_HIDDEN_CANONICAL:
            lazy?RGDS_P3_PASS_POSE_3_UPPER_LAZY:RGDS_P3_PASS_POSE_3_CANONICAL;
        unsigned role=upper?RGDS_P3_TGT_UPPER:RGDS_P3_TGT_CANONICAL;
        unsigned w=upper?(unsigned)upper->width:RGDS_W;
        unsigned h=upper?(unsigned)upper->height:RGDS_H;
        rgds_p3_pass_census_note_pass_begin(kind,(unsigned)pose,(unsigned)hidden,
            role,w,h,(unsigned)lazy);
    }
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
                if(rgds_p3_pass_census_enabled())
                    rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_PREVIEW,
                        (unsigned)pose,0,RGDS_P3_TGT_PREVIEW,RGDS_W,RGDS_H,0);
                if(!preview_open()){free(probe);s.frame=0;return 0;}
                work_bind_fbo(GL_FRAMEBUFFER,targets.preview.fbo);
                gl.Disable(GL_SCISSOR_TEST);gl.DepthMask(GL_TRUE);
                gl.ClearColor(0,0,0,1);gl.ClearDepthf(1);
                work_clear(RGDS_WORK_PREVIEW);
                preview_drawn=1;
            }else work_bind_fbo(GL_FRAMEBUFFER,target?targets.preview.fbo:targets.fbo);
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
    if(!RGDS_P2_REPLAY_FBO||target||probe)work_bind_fbo(GL_FRAMEBUFFER,targets.fbo);
    else s.stats.replay_canonical_bind_skips++;
    if(probe){
        if(before_read&&model_read){
            work_read(0,0,RGDS_W,RGDS_H,GL_RGBA,GL_UNSIGNED_BYTE,probe+2*probe_bytes);
            if(check("logo probe"))report_logo_pixels(probe,probe+probe_bytes,probe+2*probe_bytes);
        }else fprintf(stderr,"[native-logo] incomplete batch boundaries\n");
        free(probe);
    }
    if(pose==3&&selected&&!lazy&&!hidden){
        /* Keep the real canonical color/depth and preview for the game.
         * Replay the same current pose at the presentation resolution. */
        upper=selected;
        mode=upper_probe(upper);
        if(rgds_p3_pass_census_enabled())
            rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_POSE_3_UPPER_EAGER,
                (unsigned)pose,0,RGDS_P3_TGT_UPPER,
                (unsigned)upper->width,(unsigned)upper->height,0);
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
        targets.present_top=upper->color;
        /* No intermediate canonical DRAW activation after the upper
         * pass. The next composition binds default FBO before sampling
         * present_top; any canonical CPU capture names targets.fbo itself. */
        if(!RGDS_P2_REPLAY_FBO)work_bind_fbo(GL_FRAMEBUFFER,targets.fbo);
        else s.stats.replay_canonical_bind_skips++;
    }
    /* No texture-object wrap mutation: no per-pose restore required. */
    if(s.current){gl.UseProgram(s.current->id);gl.Uniform1i(s.current->pose,0);}
    apply_depth();blend(s.blend);
    if(!check("draw donor replay")){s.frame=0;return 0;}
    if(lazy){
        s.canonical_pending=1;s.canonical_dither_epoch=s.dither_epoch;
        s.canonical_dither_disabled=s.dither_disabled;s.stats.canonical_deferred++;
        if(rgds_p3_pass_census_enabled())
            rgds_p3_pass_census_note_lazy(RGDS_P3_LAZY_DEFERRED);
    }
    /* Hidden canonicals are still real 320x240 draws, but are not
     * presentation work. Preserve the last available upper texture for
     * a settings-menu repaint; never overwrite it with a hidden replay. */
    if(hidden){
        if(held_top)targets.present_top=held_top;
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
    if(rgds_p3_pass_census_enabled())
        rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_LAZY_CANONICAL,3,0,
            RGDS_P3_TGT_CANONICAL,RGDS_W,RGDS_H,0);
    work_bind_fbo(GL_FRAMEBUFFER,targets.fbo);gl.BindVertexArray(rec.vao);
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
    if(rgds_p3_pass_census_enabled())
        rgds_p3_pass_census_note_lazy(RGDS_P3_LAZY_MATERIALIZED);
    return 1;
}

static void api_init(void){if(!s.ready)fail("platform must create GLES context and call rgds_gles_open first");}
struct GfxRenderingAPI gfx_rgds_gles_api={z01,unload,load,new_shader,lookup,shader_info,constants,new_texture,select_tile,upload,sampler,depth_test,depth_mask,decal,viewport,scissor,blend,draw,api_init,start};
int rgds_gles_finish_top(void){end_decal_target();if(!s.frame||!s.frame_draws)return fail("top frame has no draw");s.frame=0;if(!check("top finish"))return 0;s.depth_ready=s.canonical;s.stats.top_frames++;
    if(rgds_p3_pass_census_enabled()){
        rgds_p3_pass_census_note_pass_end();
        rgds_p3_pass_census_note_frame_finished();
    }
    return 1;}
int rgds_gles_read_top(int x,int y,uint8_t rgba[4]){if(!s.ready||x<0||x>=RGDS_W||y<0||y>=RGDS_H||!rgba||!ensure_canonical())return 0;return read_rgba_target(targets.fbo,x,y,1,1,rgba,"readback");}
int rgds_gles_debug_capture_top(uint8_t *rgba,size_t bytes){
    if(!s.ready||s.frame||!s.depth_ready||s.error[0]||!rgba||
       bytes!=RGDS_W*RGDS_H*4u||!ensure_canonical())return 0;
    return read_rgba_target(targets.fbo,0,0,RGDS_W,RGDS_H,rgba,"desktop canonical capture");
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
    if(!ensure_canonical()||!read_rgba_target(targets.fbo,0,0,RGDS_W,RGDS_H,rgba,"canonical color snapshot"))return 0;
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
    work_bind_fbo(GL_FRAMEBUFFER,targets.depth_fbo);
    gl.Viewport(0,0,RGDS_W,RGDS_H);
    gl.UseProgram(targets.depth_program);
    gl.BindVertexArray(compositor.cvao);
    gl.BindTexture(GL_TEXTURE_2D,targets.depth);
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
    return rgds_compositor_bottom(&compositor,&compose_services,rgba);
}
int rgds_gles_open_scanout_upper(const unsigned *colors,int count,int width,int height){
    if(!s.ready||s.frame||rec.recording||s.error[0])return fail("invalid scanout upper open");
    return rgds_targets_open_scanout_upper(&targets,&target_services,colors,count,width,height);
}
int rgds_gles_open_scanout_lower(const unsigned *colors,int count,int width,int height){
    if(!s.ready||s.frame||rec.recording||s.error[0])return fail("invalid scanout lower open");
    return rgds_targets_open_scanout_lower(&targets,&target_services,colors,count,width,height);
}
int rgds_gles_select_scanout_upper(int slot){
    if(!s.ready||s.frame||rec.recording||s.error[0])return 0;
    return rgds_targets_select_scanout_upper(&targets,slot);
}
int rgds_gles_bind_scanout_fbo(int panel,int slot){
    if(!s.ready||s.frame||s.error[0])return 0;
    if(panel==0){
        if(slot<0||slot>=targets.scanout_upper_count||!targets.scanout_upper[slot].fbo)return 0;
        rgds_target_bind(&target_services,GL_FRAMEBUFFER,targets.scanout_upper[slot].fbo);
        return 1;
    }
    if(panel==1){
        if(slot<0||slot>=targets.scanout_lower_count||!targets.scanout_lower[slot].fbo)return 0;
        rgds_target_bind(&target_services,GL_FRAMEBUFFER,targets.scanout_lower[slot].fbo);
        return 1;
    }
    return 0;
}
int rgds_gles_can_direct_upper(int width,int height){
    if(!s.ready||s.frame||s.error[0])return 0;
    const struct UpperTarget *u=targets.upper_selected;
    return u&&u->fbo&&u->width==width&&u->height==height&&
           !compositor.filter_mode&&!compositor.menu_visible&&
           !rgds_perf_overlay_enabled();
}
int rgds_gles_presentation_epoch(void){return (int)s.presentation_epoch;}
int rgds_gles_present_top_scanout_slot(void){
    if(!targets.present_top)return -1;
    for(int i=0;i<targets.scanout_upper_count;i++)
        if(targets.scanout_upper[i].color==targets.present_top)return i;
    return -1;
}
void rgds_gles_restore_present_top(int slot){
    if(slot>=0&&slot<targets.scanout_upper_count)
        targets.present_top=targets.scanout_upper[slot].color;
    else
        targets.present_top=targets.top;
}
int rgds_gles_compose_scanout_upper(int slot,int width,int height,int with_overlay){
    if(!s.ready||s.frame||s.error[0]||slot<0||slot>=targets.scanout_upper_count||
       !targets.scanout_upper[slot].fbo)return fail("invalid scanout upper compose");
    GLuint top=targets.present_top?targets.present_top:targets.top;
    if(top==targets.scanout_upper[slot].color)return fail("scanout compose feedback loop rejected");
    if(!rgds_compositor_upper_to_fbo(&compositor,&compose_services,top,
            targets.scanout_upper[slot].fbo,width,height,with_overlay))return 0;
    if(s.current)gl.UseProgram(s.current->id);
    apply_depth();blend(s.blend);
    if(!check("scanout upper compose"))return 0;
    s.stats.compositions++;
    return 1;
}
int rgds_gles_draw_lower_scanout(int slot,int width,int height){
    if(!s.ready||s.frame||s.error[0]||slot<0||slot>=targets.scanout_lower_count||
       !targets.scanout_lower[slot].fbo)return fail("invalid scanout lower draw");
    if(!rgds_compositor_lower_to_fbo(&compositor,&compose_services,
            targets.scanout_lower[slot].fbo,width,height))return 0;
    if(s.current)gl.UseProgram(s.current->id);
    apply_depth();blend(s.blend);
    if(!check("scanout lower draw"))return 0;
    return 1;
}
int rgds_gles_debug_capture_kms(int upper_slot,int lower_slot,int w,int h,
                                uint8_t *rgba,size_t bytes){
    if(!s.ready||s.frame||s.error[0]||!rgba||w<=0||h<=0||(h&1)||
       bytes!=(size_t)w*(size_t)h*4u)return 0;
    int ph=h/2;
    if(upper_slot<0||upper_slot>=targets.scanout_upper_count||
       lower_slot<0||lower_slot>=targets.scanout_lower_count||
       !targets.scanout_upper[upper_slot].fbo||!targets.scanout_lower[lower_slot].fbo)
        return 0;
    if(targets.scanout_upper[upper_slot].width!=w||
       targets.scanout_upper[upper_slot].height!=ph||
       targets.scanout_lower[lower_slot].width!=w||
       targets.scanout_lower[lower_slot].height!=ph)return 0;
    size_t half=(size_t)w*(size_t)ph*4u;
    if(!rgds_targets_read_rgba(&target_services,targets.scanout_lower[lower_slot].fbo,
                               0,0,w,ph,rgba,"kms lower capture"))return 0;
    if(!rgds_targets_read_rgba(&target_services,targets.scanout_upper[upper_slot].fbo,
                               0,0,w,ph,rgba+half,"kms upper capture"))return 0;
    return 1;
}
int rgds_gles_compose(int w,int h){
    /* A failed frame must never become a swap candidate. */
    if(!s.ready||s.frame||s.error[0])return fail("invalid composition");
    if(!rgds_compositor_draw(&compositor,&compose_services,targets.present_top?targets.present_top:targets.top,w,h))return 0;
    if(s.current)gl.UseProgram(s.current->id);
    apply_depth();blend(s.blend);
    if(!check("compose"))return 0;
    s.stats.compositions++;return 1;
}
int rgds_gles_verify_state(void){
    if(!s.ready||s.frame)return 0;
    /* A reset may keep returning GL_CONTEXT_LOST. Never spin on the
     * owner thread: it must still be able to flush SRAM and shut down. */
    for(unsigned i=0;;i++){
        GLenum error=gl.GetError();
        if(error==GL_NO_ERROR)break;
        if(error==GL_CONTEXT_LOST)return fail("GLES context lost on resume");
        if(i>=15)return fail("persistent GLES errors on resume: 0x%x",error);
    }
    const char *version=(const char*)gl.GetString(GL_VERSION);
    if(!version||strncmp(version,"OpenGL ES 3",11))return fail("GLES 3 context lost on resume");
    if(!gl.IsFramebuffer(targets.fbo)||!gl.IsTexture(targets.top)||
       !gl.IsTexture(compositor.bottom)||!gl.IsProgram(compositor.compose))
        return fail("GLES panel resources missing on resume");
    rgds_textures_reset_selection(&textures);
    /* Force a complete lower-panel restore even when CPU pixels match. */
    rgds_compositor_invalidate_bottom(&compositor);
    rgds_textures_drain_pool(&textures,&texture_services);
    work_bind_fbo(GL_FRAMEBUFFER,0);
    gl.ActiveTexture(GL_TEXTURE0);
    return check("resume verify");
}
int rgds_gles_probe_top(void){
    if(!s.ready||s.frame)return fail("invalid display probe");
    forget_pending_canonical();
    static const float colors[4][3]={{1,0,0},{0,1,0},{0,0,1},{1,1,0}};
    work_bind_fbo(GL_FRAMEBUFFER,targets.fbo);gl.Enable(GL_SCISSOR_TEST);
    for(unsigned i=0;i<4;i++){
        gl.Scissor((i&1)*160,i<2?120:0,160,120);
        gl.ClearColor(colors[i][0],colors[i][1],colors[i][2],1);
        gl.Clear(GL_COLOR_BUFFER_BIT);
    }
    gl.Disable(GL_SCISSOR_TEST);s.depth_ready=s.depth_cached=0;
    targets.present_top=targets.top;
    return check("display probe");
}
int rgds_gles_open(RgdsGetProc get){if(s.ready||!get)return 0;memset(&s,0,sizeof s);
    if(rgds_p3_pass_census_init)rgds_p3_pass_census_init();
    const char *record_trace=getenv("RGDS_INPUT_TRACE");s.record_trace_enabled=record_trace&&strcmp(record_trace,"1")==0;memset(&shaders,0,sizeof shaders);memset(&targets,0,sizeof targets);memset(&compositor,0,sizeof compositor);memset(&textures,0,sizeof textures);rgds_textures_reset_selection(&textures);s.dither_mode=3;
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
    const char *census=getenv("RGDS_P6_BATCH_CENSUS");
    rec.census_enabled=census&&strcmp(census,"1")==0;
    if(rec.census_enabled)fprintf(stderr,"[p6-batch-policy] enabled=1 scope=sealed-records diagnostic=1\n");
    const char *trace=getenv("RGDS_P2_MATERIAL_TRACE");
    s.material_trace=trace&&strcmp(trace,"1")==0;
    const char *clear=getenv("RGDS_P2R_COMPOSE_CLEAR"),*keep=getenv("RGDS_P2R_KEEP_UPPER_DEPTH");
    compositor.force_compose_clear=clear&&strcmp(clear,"1")==0;
    targets.keep_upper_depth=keep&&strcmp(keep,"1")==0;
    const char *raw=getenv("RGDS_P2R_RAW_REGISTERS");
    s.raw_registers=raw&&strcmp(raw,"1")==0;
    fprintf(stderr,"[p2r-register-policy] effective_quantized=%d\n",
            RGDS_P2_EFFECTIVE_STATE&&!s.raw_registers);
    fprintf(stderr,"[p2r-fbo-policy] compose_invalidate=%d upper_depth_invalidate=%d\n",
            RGDS_P2_COMPOSE_DISCARD&&!compositor.force_compose_clear,
            RGDS_P2_DISCARD_UPPER_DEPTH&&!targets.keep_upper_depth);
    const char *pool=getenv("RGDS_P2_EXPERIMENTAL_RETIRED_POOL");
    textures.pool_enabled=pool&&strcmp(pool,"1")==0;
    /* P3 exact shader/constant-texture profile: read once for this context
     * lifetime. Default off preserves the reference source and filters. */
    const char *exact=getenv("RGDS_P3_SHADER_EXACT");
    s.shader_exact=exact&&strcmp(exact,"1")==0?RGDS_SHADER_EXACT_ALL:0;
    /* R2-035/036 exact clamps are controlled by RGDS_P3_SHADER_EXACT; R2-041
     * constant-texture detection is controlled independently by
     * RGDS_P3_TEXTURE_CONST. If the latter is unset, the historical single-env
     * behavior (SHADER_EXACT=1 enabling all exact variants) is preserved. */
    const char *texture_const=getenv("RGDS_P3_TEXTURE_CONST");
    textures.constant_bypass_enabled=texture_const?strcmp(texture_const,"1")==0:!!s.shader_exact;
    fprintf(stderr,"[p3-shader-exact] enabled=%u point_clamp=%u final_clamp=%u constant_texture=%u\n",
            !!s.shader_exact,!!(s.shader_exact&RGDS_SHADER_EXACT_POINT_CLAMP),
            !!(s.shader_exact&RGDS_SHADER_EXACT_FINAL_CLAMP),!!textures.constant_bypass_enabled);
    const char *version=(const char*)gl.GetString(GL_VERSION);if(!version||strncmp(version,"OpenGL ES 3",11))return fail("GLES 3 context required");
    if(!rgds_textures_open_samplers(&textures,&texture_services))goto error;
    s.vs=shader(GL_VERTEX_SHADER,rgds_shader_vertex_source);if(!s.vs)goto error;
    if(!rgds_compositor_open_programs(&compositor,&compose_services,&targets.depth_program,shader,link_program))goto error;
    rgds_targets_open_top(&targets,&target_services);
    if(!rgds_compositor_open_bottom(&compositor,&compose_services,init_tex))goto error;
    if(!rgds_targets_open_canonical(&targets,&target_services))goto error;
    gl.GenVertexArrays(1,&s.vao);gl.GenBuffers(1,&s.stream);layout(s.vao,s.stream);gl.Disable(GL_CULL_FACE);gl.Disable(GL_BLEND);gl.Disable(GL_SCISSOR_TEST);apply_depth();if(!check("init"))goto error;s.ready=1;return 1;
error:rgds_gles_close();return 0;
}
void rgds_gles_close(void){
    record_trace_clear();
#ifdef RGDS_HOST_SHADER_AUDIT
    audit_close();
#endif
    rgds_targets_close_aliases_upper(&targets,&target_services);
    rgds_targets_close_scanout_lower(&targets,&target_services);
    rgds_perf_overlay_gl_close(&gl);
    rgds_textures_close_samplers(&textures,&texture_services);
    rgds_targets_close_preview(&targets,&target_services);
    replay_reset(0);
    rgds_record_destroy(&rec,&gl);
    rgds_shader_pool_close(&shaders,&gl);
    rgds_textures_close_slots(&textures,&texture_services);
    if(s.vs)gl.DeleteShader(s.vs);
    rgds_compositor_close_programs(&compositor,&gl);
    if(s.stream)gl.DeleteBuffers(1,&s.stream);
    if(s.vao)gl.DeleteVertexArrays(1,&s.vao);
    rgds_compositor_close_vao(&compositor,&gl);
    rgds_targets_close_canonical(&targets,&target_services);
    rgds_compositor_close_bottom(&compositor,&gl);
    s.ready=0;
    s.record_trace_enabled=0;
    s.shader_exact=0;
    s.vs=s.stream=s.vao=0;
    s.current=NULL;s.frame=s.depth_ready=s.depth_cached=s.depth_requested=0;
    if(rgds_p3_pass_census_shutdown)rgds_p3_pass_census_shutdown();
}
