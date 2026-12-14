#ifndef RGDS_DRAW_STATE_H
#define RGDS_DRAW_STATE_H
#include "rgds_replay_record.h"

struct UpperTarget {GLuint fbo,color,depth;int width,height;};
enum GpuProbe { GPU_PROBE_EXACT, GPU_PROBE_FLAT_RGB, GPU_PROBE_DEC_ALIAS, GPU_PROBE_DEC_MAIN };

/* Miyoo gfx_tri.c uses 2 * resolution_scale * (abs(dz/dx)+abs(dz/dy)).
 * GLES polygon offset uses the implementation's maximum depth slope and a
 * constant depth-buffer unit term. Use a conservative 2-pixel slope at
 * canonical 320x240, scaled for the actual render target. Do not import
 * the RDP's compressed Z18 constant into D24 or widen depth-writing draws.
 * This is an opt-in approximation, not RDP DZ/coverage emulation. */
static inline float rgds_decal_factor(int enabled,int test,int write,int decal_mode,int is_preview,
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
static inline int rgds_decal_offset_active(int test,int write,int mode){
    return test&&!write&&mode;
}

static inline void rgds_blend_factors(const struct rgds_gl_dispatch *g,uint32_t flags){
    if(flags&RGDS_SHADER_OPT_KEEP_COLOR)g->BlendFunc(GL_ZERO,GL_ONE);
    else g->BlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}

static inline void rgds_uniform_color(const struct rgds_gl_dispatch *g,GLint loc,const uint8_t *c){g->Uniform4f(loc,c[0]/255.f,c[1]/255.f,c[2]/255.f,c[3]/255.f);}
static inline void rgds_uniform_cc_color(const struct rgds_gl_dispatch *g,const struct ShaderProgram *p,GLint loc,const uint8_t *c){
    if(RGDS_P2_CC9_SPECIALIZE&&(p->flags&RGDS_SHADER_OPT_CC9))g->Uniform4f(loc,c[0],c[1],c[2],c[3]);
    else rgds_uniform_color(g,loc,c);
}
/* Byte RGB and CPU prequantized primitive-fog weight are independent.
 * The final blend_weight uniform is still computed from the raw register. */
static inline void rgds_uniform_fog_color(const struct rgds_gl_dispatch *g,const struct ShaderProgram *p,const uint8_t *c){
    float a=rgds_shader_fog_register_weight(p->flags)?(float)(c[3]>>3):c[3]/255.f;
    if(rgds_shader_cc9_byte_color(p->flags)&&(p->flags&SHADER_OPT_FOG))
        g->Uniform4f(p->fog,c[0],c[1],c[2],a);
    else if(rgds_shader_fog_register_weight(p->flags))
        g->Uniform4f(p->fog,c[0]/255.f,c[1]/255.f,c[2]/255.f,a);
    else rgds_uniform_color(g,p->fog,c);
}
static inline void rgds_uniform_cc_scalar(const struct rgds_gl_dispatch *g,const struct ShaderProgram *p,GLint loc,uint8_t v){
    g->Uniform1f(loc,RGDS_P2_CC9_SPECIALIZE&&(p->flags&RGDS_SHADER_OPT_CC9)?(float)v:v/255.f);
}

static inline GLint rgds_dither_uniform(unsigned mode,unsigned epoch,int disabled){
    /* The same noise epoch for all three poses of a recorded update. */
    return (GLint)((epoch<<2)|(disabled?3u:mode));
}
static inline float rgds_alpha_cutoff(uint32_t flags,uint8_t ref){
    ref=rgds_effective_alpha_ref(flags,ref);
    return rgds_shader_cc9_byte_alpha(flags)?(float)ref:((float)ref-0.5f)/255.0f;
}
static inline float rgds_blend_weight(uint32_t flags,uint8_t fog_alpha){
    return (flags&RGDS_SHADER_OPT_BLEND_FOG_ADD)?
        (float)fog_alpha/(255.f+fog_alpha):fog_alpha/255.f;
}

static inline int rgds_scaled_edge(int64_t edge,int source,int target){
    int64_t scaled=edge*target;
    return (int)((scaled+(scaled<0?-source/2:source/2))/source);
}

#endif
