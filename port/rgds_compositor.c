#include "rgds_compositor.h"
#include "dobra_frame.h"
#include "perf_overlay.h"
#include <stdlib.h>
#include <string.h>

/* Phase III opt-in pass census hooks (see port/p3_pass_census.h). Weak so
 * standalone compositor fixtures remain link-compatible; one global load/
 * branch when disabled. No GL query, sync or timer is added here. */
#if defined(__GNUC__)
#define P3PC_WEAK __attribute__((weak))
#else
#define P3PC_WEAK
#endif
#ifndef RGDS_P3_PASS_CENSUS_GLOBAL_DEFINED
#define RGDS_P3_PASS_CENSUS_GLOBAL_DEFINED 1
int gRgdsP3PassCensusEnabled P3PC_WEAK = 0;
#endif
void rgds_p3_pass_census_note_bind(unsigned target,unsigned fbo) P3PC_WEAK;
void rgds_p3_pass_census_note_compose_begin(unsigned kind,unsigned width,unsigned height) P3PC_WEAK;
void rgds_p3_pass_census_note_compose_clear(int clear_path,int full_overwrite,
    unsigned width,unsigned height) P3PC_WEAK;
void rgds_p3_pass_census_note_compose_layer(int plain,unsigned width,unsigned height) P3PC_WEAK;
void rgds_p3_pass_census_note_compose_overlay(unsigned width,unsigned height) P3PC_WEAK;
void rgds_p3_pass_census_note_compose_end(void) P3PC_WEAK;
void rgds_p3_pass_census_note_bottom_upload(unsigned bytes,unsigned partial,
    unsigned unchanged) P3PC_WEAK;
static inline int p3pc_enabled(void){return gRgdsP3PassCensusEnabled!=0;}
static inline void bind(const struct rgds_gl_dispatch *gl,unsigned unit,GLuint t){
    gl->ActiveTexture(GL_TEXTURE0+unit);gl->BindTexture(GL_TEXTURE_2D,t);
}
/* Caller installs GL_TEXTURE0 once per renderer-owned compose scope; no
 * external GL call may change ActiveTexture between layers in that scope. */
static inline void bind_active0(const struct rgds_gl_dispatch *gl,GLuint t){
    gl->BindTexture(GL_TEXTURE_2D,t);
}
int rgds_compositor_open_programs(struct RgdsCompositor *c,
    const struct RgdsComposeServices *svc,GLuint *depth_program,
    GLuint (*shader)(GLenum,const char *),GLuint (*link_program)(GLuint,GLuint)){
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
    c->compose=link_program(cv,cf);(*depth_program)=link_program(cv,df);
    /* One extra program, sharing the existing vertex shader. Same
     * texture sampling, precision, coordinates and RGBA as effects
     * mode zero. No dynamic filter/dim branch in plain composition. */
    if(RGDS_P2_COMPOSE_PLAIN){
        GLuint pf=shader(GL_FRAGMENT_SHADER,
            "#version 300 es\nprecision highp float;in vec2 uv;uniform sampler2D tex;"
            "uniform bool flip_y;out vec4 c;"
            "void main(){c=texture(tex,vec2(uv.x,flip_y?1.0-uv.y:uv.y));}");
        c->compose_plain=link_program(cv,pf);
        if(pf)svc->gl->DeleteShader(pf);
    }
    if(cv)svc->gl->DeleteShader(cv);
    if(cf)svc->gl->DeleteShader(cf);
    if(df)svc->gl->DeleteShader(df);
    if(!c->compose||!(*depth_program)||(RGDS_P2_COMPOSE_PLAIN&&!c->compose_plain))return 0;
    svc->gl->UseProgram((*depth_program));svc->gl->Uniform1i(svc->gl->GetUniformLocation((*depth_program),"depth_tex"),0);
    svc->gl->UseProgram(c->compose);svc->gl->Uniform1i(svc->gl->GetUniformLocation(c->compose,"tex"),0);svc->gl->GenVertexArrays(1,&c->cvao);
    c->compose_flip=svc->gl->GetUniformLocation(c->compose,"flip_y");
    c->compose_dim=svc->gl->GetUniformLocation(c->compose,"dim");
    c->compose_filter_mode=svc->gl->GetUniformLocation(c->compose,"filter_mode");
    c->compose_filter_intensity=svc->gl->GetUniformLocation(c->compose,"filter_intensity");
    if(c->compose_plain){
        svc->gl->UseProgram(c->compose_plain);
        svc->gl->Uniform1i(svc->gl->GetUniformLocation(c->compose_plain,"tex"),0);
        c->compose_plain_flip=svc->gl->GetUniformLocation(c->compose_plain,"flip_y");
    }
    return 1;
}
int rgds_compositor_open_bottom(struct RgdsCompositor *c,
    const struct RgdsComposeServices *svc,void (*init_tex)(GLuint,int,int,const void *)){
    svc->gl->GenTextures(1,&c->bottom);
    uint8_t *zero=calloc(RGDS_W*RGDS_H,4);
    if(!zero)return svc->fail("bottom allocation");
    init_tex(c->bottom,RGDS_W,RGDS_H,zero);free(zero);return 1;
}
void rgds_compositor_close_programs(struct RgdsCompositor *c,const struct rgds_gl_dispatch *gl){
    if(c->compose)gl->DeleteProgram(c->compose);
    if(c->compose_plain)gl->DeleteProgram(c->compose_plain);
    c->compose=c->compose_plain=0;c->bottom_shadow_valid=0;
}
void rgds_compositor_close_vao(struct RgdsCompositor *c,const struct rgds_gl_dispatch *gl){
    if(c->cvao)gl->DeleteVertexArrays(1,&c->cvao);
    c->cvao=0;
}
void rgds_compositor_close_bottom(struct RgdsCompositor *c,const struct rgds_gl_dispatch *gl){
    if(c->bottom)gl->DeleteTextures(1,&c->bottom);
    c->bottom=0;c->bottom_shadow_valid=0;
}
void rgds_compositor_invalidate_bottom(struct RgdsCompositor *c){c->bottom_shadow_valid=0;}
void rgds_compositor_set_filter(struct RgdsCompositor *c,int mode,int intensity_pct){
    if(mode<0||mode>2)mode=0;
    if(intensity_pct<0)intensity_pct=0;
    if(intensity_pct>100)intensity_pct=100;
    c->filter_mode=mode;
    c->filter_intensity=(float)intensity_pct/100.0f;
}
void rgds_compositor_set_menu(struct RgdsCompositor *c,int visible){c->menu_visible=visible!=0;}

int rgds_compositor_bottom(struct RgdsCompositor *c,const struct RgdsComposeServices *svc,
                           const uint8_t rgba[RGDS_W*RGDS_H*4]){
    if(!rgba)return 0;
    const size_t stride=RGDS_W*4u;
    int first=0,end=RGDS_H;
    if(RGDS_P2_PANEL_DIRTY&&c->bottom_shadow_valid){
        /* Find the smallest contiguous row span containing all changes.
         * Whole rows keep the old unpack stride, no PixelStore changes,
         * staging allocations or per-pixel scans. Far-apart changes
         * naturally fall back to a larger span/full upload. */
        while(first<end&&!memcmp(rgba+(size_t)first*stride,
            c->bottom_shadow+(size_t)first*stride,stride))first++;
        if(first==end){
            if(!svc->check("bottom unchanged"))return 0;
            svc->stats->bottom_unchanged++;
            if(p3pc_enabled())rgds_p3_pass_census_note_bottom_upload(0,0,1);
            return 1;
        }
        while(end>first+1&&!memcmp(rgba+(size_t)(end-1)*stride,
            c->bottom_shadow+(size_t)(end-1)*stride,stride))end--;
    }
    bind(svc->gl,0,c->bottom);
    svc->gl->TexSubImage2D(GL_TEXTURE_2D,0,0,first,RGDS_W,end-first,
        GL_RGBA,GL_UNSIGNED_BYTE,rgba+(size_t)first*stride);
    if(!svc->check("bottom upload")){c->bottom_shadow_valid=0;return 0;}
    size_t bytes=(size_t)(end-first)*stride;
    if(RGDS_P2_PANEL_DIRTY){
        memcpy(c->bottom_shadow+(size_t)first*stride,rgba+(size_t)first*stride,bytes);
        c->bottom_shadow_valid=1;
    }
    svc->stats->bottom_uploads++;svc->stats->bottom_upload_bytes+=bytes;
    unsigned partial=first||end!=RGDS_H;
    if(partial)svc->stats->bottom_partial_uploads++;
    if(p3pc_enabled())rgds_p3_pass_census_note_bottom_upload((unsigned)bytes,partial,0);
    return 1;
}
/* Dobra coordinates are top-left, GLES viewports bottom-left. The
 * framebuffer texture has its top at v=1; CPU rows have top at v=0. */
/* All composition calls below are within one renderer-owned scope.
 * No cached global GL bindings or uniforms across external draws. */
static void compose_use(const struct RgdsComposeServices *svc,GLuint program){
    svc->gl->UseProgram(program);svc->stats->compose_program_binds++;
}
static void compose_i(const struct RgdsComposeServices *svc,GLint loc,int value){
    if(loc>=0){svc->gl->Uniform1i(loc,value);svc->stats->compose_uniform_calls++;}
}
static void compose_f(const struct RgdsComposeServices *svc,GLint loc,float value){
    if(loc>=0){svc->gl->Uniform1f(loc,value);svc->stats->compose_uniform_calls++;}
}
static void compose_layer(const struct RgdsComposeServices *svc,int h,DobraRect r,GLuint tex,int top_at_v0,GLint flip,int plain){
    svc->gl->Viewport(r.x,h-r.y-r.h,r.w,r.h);bind_active0(svc->gl,tex);
    if(flip>=0)compose_i(svc,flip,top_at_v0);
    else svc->stats->compose_flip_skips++;
    svc->gl->DrawArrays(GL_TRIANGLES,0,3);
    if(plain)svc->stats->compose_plain_layers++;
    else svc->stats->compose_effect_layers++;
    if(p3pc_enabled())rgds_p3_pass_census_note_compose_layer(plain,(unsigned)r.w,(unsigned)r.h);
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
static int compose_full_overwrite(const struct RgdsCompositor *c,const struct RgdsComposeServices *svc,const DobraLayout *l,int w,int h){
    if(!RGDS_P2_COMPOSE_DISCARD||c->force_compose_clear||!l->has_lower||
       l->upper.x!=0||l->lower.x!=0||l->upper.w!=w||l->lower.w!=w||
       l->upper.y!=0||l->upper.h<=0||l->upper.h>=h||
       l->lower.y!=l->upper.h||l->lower.h!=h-l->upper.h)return 0;
    GLint mask[4];
    svc->gl->GetIntegerv(GL_COLOR_WRITEMASK,mask);
    return mask[0]&&mask[1]&&mask[2]&&mask[3];
}
int rgds_compositor_draw(struct RgdsCompositor *c,const struct RgdsComposeServices *svc,GLuint top,int w,int h){
    DobraLayout l;
    DobraLayer upper={top,RGDS_W,RGDS_H,0},lower={c->bottom,RGDS_W,RGDS_H,0};
    if(w<4||h<8||!dobra_layout(w,h,w,h/2,&upper,&lower,&l))
        return svc->fail("invalid composition");
    if(p3pc_enabled())rgds_p3_pass_census_note_compose_begin(0,(unsigned)w,(unsigned)h);
    svc->gl->BindFramebuffer(GL_FRAMEBUFFER,0);svc->stats->work.fbo_binds++;
    if(p3pc_enabled())rgds_p3_pass_census_note_bind((unsigned)GL_FRAMEBUFFER,0);
    svc->gl->Disable(GL_DEPTH_TEST);svc->gl->Disable(GL_SCISSOR_TEST);
    svc->gl->Disable(GL_BLEND);svc->gl->Disable(GL_POLYGON_OFFSET_FILL);
    /* Clear/invalidate ignores the viewport with scissor disabled.
     * Both layers and the overlay install their own viewports. */
    if(!RGDS_P2_COMPOSE_STATE)svc->gl->Viewport(0,0,w,h);
    else svc->stats->compose_viewport_skips++;
    svc->gl->ClearColor(0,0,0,1);
    if(compose_full_overwrite(c,svc,&l,w,h)){
        /* Default FBO uses GL_COLOR, not GL_COLOR_ATTACHMENT0. */
        const GLenum old=GL_COLOR;
        svc->gl->InvalidateFramebuffer(GL_FRAMEBUFFER,1,&old);
        svc->stats->compose_full_overwrites++;
        if(p3pc_enabled())rgds_p3_pass_census_note_compose_clear(0,1,(unsigned)w,(unsigned)h);
    }else{
        svc->gl->Clear(GL_COLOR_BUFFER_BIT);
        svc->stats->compose_clears++;
        if(p3pc_enabled())rgds_p3_pass_census_note_compose_clear(1,0,(unsigned)w,(unsigned)h);
    }
    const int plain=RGDS_P2_COMPOSE_PLAIN&&c->compose_plain!=0;
    const int upper_plain=plain&&!c->filter_mode&&!c->menu_visible;
    compose_use(svc,upper_plain?c->compose_plain:c->compose);
    svc->gl->BindVertexArray(c->cvao);svc->gl->BindSampler(0,0);
    svc->gl->ActiveTexture(GL_TEXTURE0);
    if(!upper_plain){
        /* A filtered/dim upper remains the original shader. With a
         * distinct plain program there is no need to reset its state
         * for the following layers; explicitly install every live value
         * when using the effects shader again. */
        if(plain||c->menu_visible)compose_i(svc,c->compose_dim,c->menu_visible);
        compose_i(svc,c->compose_filter_mode,c->filter_mode);
        compose_f(svc,c->compose_filter_intensity,c->filter_intensity);
    }
    compose_layer(svc,h,l.upper,upper.image,0,upper_plain?c->compose_plain_flip:c->compose_flip,upper_plain);
    GLint flip=plain?c->compose_plain_flip:c->compose_flip;
    if(plain){
        if(!upper_plain)compose_use(svc,c->compose_plain);
    }else{
        compose_i(svc,c->compose_filter_mode,0);
        if(c->menu_visible)compose_i(svc,c->compose_dim,0);
    }
    /* The opaque overlay uses the unfiltered compositor and sets flip=1
     * if it draws. It never changes the program/VAO/sampler or FBO. */
    int overlay=rgds_perf_overlay_compose(svc->gl,h,l.upper.x,l.upper.y,l.upper.w,l.upper.h,flip);
    if(overlay){
        svc->stats->compose_uniform_calls++;
        if(p3pc_enabled())
            rgds_p3_pass_census_note_compose_overlay((unsigned)l.upper.w,(unsigned)l.upper.h);
    }
    compose_layer(svc,h,l.lower,c->bottom,1,(RGDS_P2_COMPOSE_STATE&&overlay)?-1:flip,plain);
    if(p3pc_enabled())rgds_p3_pass_census_note_compose_end();
    return 1;
}

static int scanout_prepare(const struct RgdsComposeServices *svc,GLuint fbo,int w,int h,int kind){
    if(!svc||!svc->gl||!fbo||w<=0||h<=0)return svc->fail("invalid scanout composition");
    if(p3pc_enabled())rgds_p3_pass_census_note_compose_begin((unsigned)kind,(unsigned)w,(unsigned)h);
    svc->gl->BindFramebuffer(GL_FRAMEBUFFER,fbo);svc->stats->work.fbo_binds++;
    if(p3pc_enabled())rgds_p3_pass_census_note_bind((unsigned)GL_FRAMEBUFFER,(unsigned)fbo);
    svc->gl->Disable(GL_DEPTH_TEST);svc->gl->Disable(GL_SCISSOR_TEST);
    svc->gl->Disable(GL_BLEND);svc->gl->Disable(GL_POLYGON_OFFSET_FILL);
    const GLenum att=GL_COLOR_ATTACHMENT0;
    svc->gl->InvalidateFramebuffer(GL_FRAMEBUFFER,1,&att);
    svc->stats->compose_full_overwrites++;
    if(p3pc_enabled())rgds_p3_pass_census_note_compose_clear(0,1,(unsigned)w,(unsigned)h);
    return 1;
}
int rgds_compositor_upper_to_fbo(struct RgdsCompositor *c,const struct RgdsComposeServices *svc,
                                 GLuint top,GLuint fbo,int w,int h,int with_overlay){
    if(!c||!scanout_prepare(svc,fbo,w,h,1))return 0;
    const int plain=RGDS_P2_COMPOSE_PLAIN&&c->compose_plain!=0;
    const int upper_plain=plain&&!c->filter_mode&&!c->menu_visible;
    compose_use(svc,upper_plain?c->compose_plain:c->compose);
    svc->gl->BindVertexArray(c->cvao);svc->gl->BindSampler(0,0);
    svc->gl->ActiveTexture(GL_TEXTURE0);
    if(!upper_plain){
        compose_i(svc,c->compose_dim,c->menu_visible);
        compose_i(svc,c->compose_filter_mode,c->filter_mode);
        compose_f(svc,c->compose_filter_intensity,c->filter_intensity);
    }
    compose_layer(svc,h,(DobraRect){0,0,w,h},top,0,
                  upper_plain?c->compose_plain_flip:c->compose_flip,upper_plain);
    if(with_overlay){
        if(plain&&!upper_plain)compose_use(svc,c->compose_plain);
        GLint flip=plain?c->compose_plain_flip:c->compose_flip;
        int overlay=rgds_perf_overlay_compose(svc->gl,h,0,0,w,h,flip);
        if(overlay){
            svc->stats->compose_uniform_calls++;
            if(p3pc_enabled())rgds_p3_pass_census_note_compose_overlay((unsigned)w,(unsigned)h);
        }
    }
    if(p3pc_enabled())rgds_p3_pass_census_note_compose_end();
    return 1;
}
int rgds_compositor_lower_to_fbo(struct RgdsCompositor *c,const struct RgdsComposeServices *svc,
                                 GLuint fbo,int w,int h){
    if(!c||!scanout_prepare(svc,fbo,w,h,2))return 0;
    const int plain=RGDS_P2_COMPOSE_PLAIN&&c->compose_plain!=0;
    if(plain){
        compose_use(svc,c->compose_plain);svc->gl->BindVertexArray(c->cvao);
        svc->gl->BindSampler(0,0);
        svc->gl->ActiveTexture(GL_TEXTURE0);
        compose_layer(svc,h,(DobraRect){0,0,w,h},c->bottom,1,c->compose_plain_flip,1);
    }else{
        compose_use(svc,c->compose);svc->gl->BindVertexArray(c->cvao);
        svc->gl->BindSampler(0,0);
        svc->gl->ActiveTexture(GL_TEXTURE0);
        compose_i(svc,c->compose_dim,0);compose_i(svc,c->compose_filter_mode,0);
        compose_f(svc,c->compose_filter_intensity,0);
        compose_layer(svc,h,(DobraRect){0,0,w,h},c->bottom,1,c->compose_flip,0);
    }
    if(p3pc_enabled())rgds_p3_pass_census_note_compose_end();
    return 1;
}
