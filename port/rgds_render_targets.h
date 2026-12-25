#ifndef RGDS_RENDER_TARGETS_H
#define RGDS_RENDER_TARGETS_H
#include "gfx_rgds_gles.h"
#include "rgds_target_types.h"

/* Phase III opt-in pass census hooks. Weak so host fixtures that build this
 * owner alone remain link-compatible; the global is one load/branch when off.
 * See port/p3_pass_census.h for schema, counters and D4 model disclaimer. */
#if defined(__GNUC__)
#define RGDS_P3_PASS_CENSUS_WEAK __attribute__((weak))
#else
#define RGDS_P3_PASS_CENSUS_WEAK
#endif
#ifndef RGDS_P3_PASS_CENSUS_GLOBAL_DEFINED
#define RGDS_P3_PASS_CENSUS_GLOBAL_DEFINED 1
int gRgdsP3PassCensusEnabled RGDS_P3_PASS_CENSUS_WEAK = 0;
#endif
void rgds_p3_pass_census_note_bind(unsigned target,unsigned fbo) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_clear(unsigned work_target) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_decal_request(void) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_decal_enter(int alias,int target_kind,
    unsigned original_fbo,unsigned bound_fbo,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_decal_exit(void) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_depth_discard(unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_read(unsigned bytes) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_preview_capture(unsigned bytes) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_canonical_opened(unsigned fbo,unsigned depth_fbo) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_upper_prepared(unsigned fbo,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_preview_opened(unsigned fbo) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_scanout_upper_opened(unsigned fbo,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_WEAK;
void rgds_p3_pass_census_note_scanout_lower_opened(unsigned fbo,unsigned width,unsigned height) RGDS_P3_PASS_CENSUS_WEAK;
static inline int rgds_target_p3pc_enabled(void){return gRgdsP3PassCensusEnabled!=0;}

/* Context resources are distinct from record/canonical scheduling.
 * The preview borrows game memory until the renderer completes or
 * aborts the corresponding record. Upper presets never resize in place. */
#define PREVIEW_W 64
#define PREVIEW_H 112
struct RgdsPreviewTarget {GLuint fbo,color,depth;void *dst;int complete;};
/* Phase 3 opt-in scanout targets: color textures are imported EGLImages of
 * LINEAR GBM BOs owned by p3_kms. Upper slots share one D24 texture so DEC
 * can still sample depth; lower slots are color-only (nearest full-screen). */
#define RGDS_SCANOUT_UPPER_SLOTS 3
#define RGDS_SCANOUT_LOWER_SLOTS 2
struct RgdsScanoutLower {GLuint fbo,color;int width,height;};
struct RgdsRenderTargets {
    struct RgdsPreviewTarget preview;
    struct UpperTarget upper_targets[3],*upper_selected;
    struct UpperTarget scanout_upper[RGDS_SCANOUT_UPPER_SLOTS],*scanout_selected;
    struct RgdsScanoutLower scanout_lower[RGDS_SCANOUT_LOWER_SLOTS];
    GLuint scanout_depth;
    int scanout_upper_count,scanout_lower_count;
    GLuint present_top,fbo,depth,top;
    GLuint depth_fbo,depth_rgba,depth_program;
    GLuint decal_fbo,decal_color,decal_original;
    /* One color-only alias for canonical, preview, each upper preset and
     * each scanout upper slot. Borrows existing color storage. */
    GLuint decal_aliases[8];
    int decal_active;
    int keep_upper_depth;
};
struct RgdsTargetServices {
    const struct rgds_gl_dispatch *gl;
    struct RgdsRenderStats *stats;
    int (*fail)(const char *,...);
    int (*check)(const char *);
};
/* Resource operations deliberately leave frame/record policy to the
 * renderer. No GL synchronization or additional allocation is added. */
void rgds_targets_open_top(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
int rgds_targets_open_canonical(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
int rgds_targets_prepare_upper(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,int preset,int width,int height);
int rgds_targets_select_upper(struct RgdsRenderTargets *t,int preset);
int rgds_targets_open_scanout_upper(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,
    const GLuint colors[RGDS_SCANOUT_UPPER_SLOTS],int count,int width,int height);
int rgds_targets_open_scanout_lower(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,
    const GLuint colors[RGDS_SCANOUT_LOWER_SLOTS],int count,int width,int height);
int rgds_targets_select_scanout_upper(struct RgdsRenderTargets *t,int slot);
void rgds_targets_close_scanout_upper(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
void rgds_targets_close_scanout_lower(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
int rgds_targets_open_preview(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
int rgds_targets_read_rgba(const struct RgdsTargetServices *svc,GLuint fbo,int x,int y,int w,int h,void *out,const char *label);
int rgds_targets_capture_preview(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
void rgds_targets_end_decal(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
void rgds_targets_discard_upper_depth(const struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,const struct UpperTarget *upper);
int rgds_targets_select_decal(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,uint32_t flags,const struct UpperTarget *upper,int is_preview,GLuint sampler);
/* Alias FBOs must be destroyed before their borrowed color storage. */
void rgds_targets_close_aliases_upper(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
void rgds_targets_close_preview(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
void rgds_targets_close_canonical(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc);
/* Count exact submissions without introducing GL queries or sync. */
static inline void rgds_target_bind(const struct RgdsTargetServices *svc,GLenum target,GLuint id){
    svc->gl->BindFramebuffer(target,id);
    svc->stats->work.fbo_binds++;
    if(target==GL_READ_FRAMEBUFFER)svc->stats->work.fbo_read_binds++;
    if(rgds_target_p3pc_enabled())rgds_p3_pass_census_note_bind((unsigned)target,(unsigned)id);
}
static inline void rgds_target_attach(const struct RgdsTargetServices *svc,GLenum target,GLenum attachment,GLenum textarget,GLuint texture,GLint level){
    svc->gl->FramebufferTexture2D(target,attachment,textarget,texture,level);
    svc->stats->work.fbo_attachments++;
}
static inline GLenum rgds_target_check_fbo(const struct RgdsTargetServices *svc,GLenum target){
    svc->stats->work.fbo_checks++;
    return svc->gl->CheckFramebufferStatus(target);
}
static inline void rgds_target_read(const struct RgdsTargetServices *svc,GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,void *pixels){
    svc->gl->ReadPixels(x,y,w,h,format,type,pixels);
    svc->stats->work.read_calls++;
    if(w>0&&h>0&&format==GL_RGBA&&type==GL_UNSIGNED_BYTE)
        svc->stats->work.read_rgba_bytes+=(uint64_t)w*(uint64_t)h*4u;
}
static inline void rgds_target_bind_texture(const struct RgdsTargetServices *svc,unsigned unit,GLuint t){svc->gl->ActiveTexture(GL_TEXTURE0+unit);svc->gl->BindTexture(GL_TEXTURE_2D,t);}
static inline void rgds_target_init_texture(const struct RgdsTargetServices *svc,GLuint t,int w,int h,const void *data){rgds_target_bind_texture(svc,0,t);svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);svc->gl->TexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);}

#endif
