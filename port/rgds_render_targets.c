#include "rgds_render_targets.h"
#include <stdio.h>
#include <string.h>

void rgds_targets_open_top(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    svc->gl->GenTextures(1,&t->top);rgds_target_init_texture(svc,t->top,RGDS_W,RGDS_H,NULL);
}
int rgds_targets_open_canonical(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    svc->gl->GenTextures(1,&t->depth);rgds_target_bind_texture(svc,0,t->depth);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    svc->gl->TexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,RGDS_W,RGDS_H,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    svc->gl->GenFramebuffers(1,&t->fbo);rgds_target_bind(svc,GL_FRAMEBUFFER,t->fbo);
    rgds_target_attach(svc,GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t->top,0);
    rgds_target_attach(svc,GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,t->depth,0);
    if(rgds_target_check_fbo(svc,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return svc->fail("incomplete native target");
    svc->gl->GenTextures(1,&t->depth_rgba);rgds_target_init_texture(svc,t->depth_rgba,RGDS_W,RGDS_H,NULL);
    svc->gl->GenFramebuffers(1,&t->depth_fbo);rgds_target_bind(svc,GL_FRAMEBUFFER,t->depth_fbo);
    rgds_target_attach(svc,GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t->depth_rgba,0);
    if(rgds_target_check_fbo(svc,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return svc->fail("incomplete depth snapshot target");
    rgds_target_bind(svc,GL_FRAMEBUFFER,t->fbo);
    if(rgds_target_p3pc_enabled())rgds_p3_pass_census_note_canonical_opened(t->fbo,t->depth_fbo);
    return 1;
}
static void free_upper_target(const struct RgdsTargetServices *svc,struct UpperTarget *target){
    svc->gl->DeleteFramebuffers(1,&target->fbo);
    svc->gl->DeleteTextures(1,&target->color);
    svc->gl->DeleteTextures(1,&target->depth);
    *target=(struct UpperTarget){0};
}
/* Prepare an inactive target without changing what is drawn. Apply only
 * selects it after the settings file has been written successfully. */
int rgds_targets_prepare_upper(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,int preset,int width,int height){
    static const int sizes[4][2]={{320,240},{480,360},{640,480},{1024,768}};
    if(preset<0||preset>3)return 0;
    if(width!=sizes[preset][0]||height!=sizes[preset][1])return 0;
    if(!preset)return 1;
    struct UpperTarget *target=&t->upper_targets[preset-1];
    if(target->fbo)return target->width==width&&target->height==height&&target->color&&target->depth;
    GLint fb,read_fb,active,tex;
    svc->gl->GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fb);
    svc->gl->GetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read_fb);
    svc->gl->GetIntegerv(GL_ACTIVE_TEXTURE,&active);
    svc->gl->ActiveTexture(GL_TEXTURE0);
    svc->gl->GetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
    /* Inactive storage is a transaction. A zero name or failed
     * stage must never be bound/attached, especially framebuffer 0.
     * Do not publish even a partial target to the persistent array. */
    struct UpperTarget pending={.width=width,.height=height};
    GLenum status=0,error=svc->gl->GetError();
    if(error!=GL_NO_ERROR)goto restore;
    svc->gl->GenTextures(1,&pending.color);
    error=svc->gl->GetError();
    if(!pending.color||error!=GL_NO_ERROR)goto restore;
    rgds_target_init_texture(svc,pending.color,width,height,NULL);
    error=svc->gl->GetError();
    if(error!=GL_NO_ERROR)goto restore;
    svc->gl->GenTextures(1,&pending.depth);
    error=svc->gl->GetError();
    if(!pending.depth||error!=GL_NO_ERROR)goto restore;
    rgds_target_bind_texture(svc,0,pending.depth);
    svc->gl->TexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,width,height,0,
                GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    error=svc->gl->GetError();
    if(error!=GL_NO_ERROR)goto restore;
    svc->gl->GenFramebuffers(1,&pending.fbo);
    error=svc->gl->GetError();
    if(!pending.fbo||error!=GL_NO_ERROR)goto restore;
    rgds_target_bind(svc,GL_FRAMEBUFFER,pending.fbo);
    rgds_target_attach(svc,GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,pending.color,0);
    rgds_target_attach(svc,GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,pending.depth,0);
    status=rgds_target_check_fbo(svc,GL_FRAMEBUFFER);
    error=svc->gl->GetError();
restore:;
    /* Consume remaining errors from a failed allocation sequence
     * before distinguishing restoration failure. Bound the drain. */
    int drained=0;
    for(unsigned i=0;i<8;i++){
        GLenum extra=svc->gl->GetError();
        if(extra==GL_NO_ERROR){drained=1;break;}
        if(error==GL_NO_ERROR)error=extra;
    }
    rgds_target_bind(svc,GL_DRAW_FRAMEBUFFER,(GLuint)fb);
    rgds_target_bind(svc,GL_READ_FRAMEBUFFER,(GLuint)read_fb);
    rgds_target_bind_texture(svc,0,(GLuint)tex);
    svc->gl->ActiveTexture((GLenum)active);
    GLenum restore_error=svc->gl->GetError();
    if(drained&&restore_error==GL_NO_ERROR&&status==GL_FRAMEBUFFER_COMPLETE&&error==GL_NO_ERROR&&
       pending.fbo&&pending.color&&pending.depth){
        *target=pending;
        if(rgds_target_p3pc_enabled())rgds_p3_pass_census_note_upper_prepared(pending.fbo,(unsigned)width,(unsigned)height);
        return 1;
    }
    free_upper_target(svc,&pending);
    if(!drained||restore_error!=GL_NO_ERROR||svc->gl->GetError()!=GL_NO_ERROR)
        return svc->fail("upper target rollback failed");
    fprintf(stderr,"[rgds-gles] upper resolution %d unavailable: framebuffer=0x%x GLES=0x%x\n",
            preset,status,error);
    return 0;
}
int rgds_targets_select_upper(struct RgdsRenderTargets *t,int preset){
    /* The settings transaction first validates/prepares the target and
     * only then commits selection. Defend direct callers, too. Never
     * point at absent storage, alter an in-progress draw or publish a
     * newly allocated but unrendered image to the compositor. */
    if(preset<0||preset>3||
       (preset&&(!t->upper_targets[preset-1].fbo||!t->upper_targets[preset-1].color||!t->upper_targets[preset-1].depth))){
        return 0;
    }
    t->upper_selected=preset?&t->upper_targets[preset-1]:NULL;return 1;
}


/* Imported scanout targets. The EGLImage color textures and BOs belong to
 * the KMS owner; this module owns only the FBOs, DEC aliases and the shared
 * D24 texture. A failed transaction never publishes partial slots. */
int rgds_targets_open_scanout_upper(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,
    const GLuint colors[RGDS_SCANOUT_UPPER_SLOTS],int count,int width,int height){
    if(!t||!svc||!svc->gl||!colors||count<1||count>RGDS_SCANOUT_UPPER_SLOTS||width<=0||height<=0)
        return 0;
    if(t->scanout_upper_count)
        return svc->fail("scanout upper targets already open");
    GLuint depth=0;
    for(unsigned i=0;i<(unsigned)count;i++)
        if(!colors[i])return svc->fail("scanout upper color texture missing");
    svc->gl->GenTextures(1,&depth);
    if(!depth)return svc->fail("scanout depth allocation");
    rgds_target_bind_texture(svc,0,depth);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    svc->gl->TexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,width,height,0,
                        GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    for(int i=0;i<count;i++){
        struct UpperTarget u={.width=width,.height=height,.color=colors[i],.depth=depth};
        svc->gl->GenFramebuffers(1,&u.fbo);
        if(!u.fbo){
            for(int k=0;k<i;k++)svc->gl->DeleteFramebuffers(1,&t->scanout_upper[k].fbo);
            svc->gl->DeleteTextures(1,&depth);
            memset(t->scanout_upper,0,sizeof t->scanout_upper);
            return svc->fail("scanout upper framebuffer allocation");
        }
        rgds_target_bind(svc,GL_FRAMEBUFFER,u.fbo);
        rgds_target_attach(svc,GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,u.color,0);
        rgds_target_attach(svc,GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth,0);
        if(rgds_target_check_fbo(svc,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
            for(int k=0;k<i;k++)svc->gl->DeleteFramebuffers(1,&t->scanout_upper[k].fbo);
            svc->gl->DeleteFramebuffers(1,&u.fbo);
            svc->gl->DeleteTextures(1,&depth);
            memset(t->scanout_upper,0,sizeof t->scanout_upper);
            return svc->fail("incomplete scanout upper target");
        }
        t->scanout_upper[i]=u;
    }
    t->scanout_depth=depth;
    t->scanout_upper_count=count;
    if(rgds_target_p3pc_enabled())for(int i=0;i<count;i++)
        rgds_p3_pass_census_note_scanout_upper_opened(t->scanout_upper[i].fbo,(unsigned)width,(unsigned)height);
    return 1;
}
int rgds_targets_open_scanout_lower(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,
    const GLuint colors[RGDS_SCANOUT_LOWER_SLOTS],int count,int width,int height){
    if(!t||!svc||!svc->gl||!colors||count<1||count>RGDS_SCANOUT_LOWER_SLOTS||width<=0||height<=0)
        return 0;
    if(t->scanout_lower_count)
        return svc->fail("scanout lower targets already open");
    for(int i=0;i<count;i++)
        if(!colors[i])return svc->fail("scanout lower color texture missing");
    for(int i=0;i<count;i++){
        struct RgdsScanoutLower l={.color=colors[i],.width=width,.height=height};
        svc->gl->GenFramebuffers(1,&l.fbo);
        if(!l.fbo){
            for(int k=0;k<i;k++)svc->gl->DeleteFramebuffers(1,&t->scanout_lower[k].fbo);
            memset(t->scanout_lower,0,sizeof t->scanout_lower);
            return svc->fail("scanout lower framebuffer allocation");
        }
        rgds_target_bind(svc,GL_FRAMEBUFFER,l.fbo);
        rgds_target_attach(svc,GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,l.color,0);
        if(rgds_target_check_fbo(svc,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
            for(int k=0;k<i;k++)svc->gl->DeleteFramebuffers(1,&t->scanout_lower[k].fbo);
            svc->gl->DeleteFramebuffers(1,&l.fbo);
            memset(t->scanout_lower,0,sizeof t->scanout_lower);
            return svc->fail("incomplete scanout lower target");
        }
        t->scanout_lower[i]=l;
    }
    t->scanout_lower_count=count;
    if(rgds_target_p3pc_enabled())for(int i=0;i<count;i++)
        rgds_p3_pass_census_note_scanout_lower_opened(t->scanout_lower[i].fbo,(unsigned)width,(unsigned)height);
    return 1;
}
int rgds_targets_select_scanout_upper(struct RgdsRenderTargets *t,int slot){
    if(!t)return 0;
    if(slot<0||slot>=t->scanout_upper_count||!t->scanout_upper[slot].fbo){
        t->scanout_selected=NULL;return 0;
    }
    t->scanout_selected=&t->scanout_upper[slot];return 1;
}
void rgds_targets_close_scanout_upper(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    if(!t||!svc||!svc->gl)return;
    if(svc->gl->DeleteFramebuffers)svc->gl->DeleteFramebuffers(3,t->decal_aliases+5);
    memset(t->decal_aliases+5,0,3*sizeof t->decal_aliases[0]);
    for(int i=0;i<t->scanout_upper_count;i++)
        if(t->scanout_upper[i].fbo)svc->gl->DeleteFramebuffers(1,&t->scanout_upper[i].fbo);
    memset(t->scanout_upper,0,sizeof t->scanout_upper);
    t->scanout_upper_count=0;t->scanout_selected=NULL;
    if(t->scanout_depth){svc->gl->DeleteTextures(1,&t->scanout_depth);t->scanout_depth=0;}
}
void rgds_targets_close_scanout_lower(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    if(!t||!svc||!svc->gl)return;
    for(int i=0;i<t->scanout_lower_count;i++)
        if(t->scanout_lower[i].fbo)svc->gl->DeleteFramebuffers(1,&t->scanout_lower[i].fbo);
    memset(t->scanout_lower,0,sizeof t->scanout_lower);
    t->scanout_lower_count=0;
}

void rgds_targets_end_decal(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    if(!t->decal_active)return;
    rgds_target_bind(svc,GL_FRAMEBUFFER,t->decal_original);
    rgds_target_bind_texture(svc,2,0);svc->gl->BindSampler(2,0);svc->gl->ActiveTexture(GL_TEXTURE0);
    t->decal_active=0;svc->stats->decal_target_exits++;
    if(rgds_target_p3pc_enabled())rgds_p3_pass_census_note_decal_exit();
}
/* Only upper presentation depth dies at the end of an entire pass.
 * Each subsequent upper pass clears depth before drawing. DEC may sample
 * that depth within this pass, so discard only after every DEC draw has
 * completed and its color-only alias has been closed. Never discard
 * canonical or preview depth, or any color attachment. GLES3 core;
 * permits tile drivers to avoid writing a dead attachment to memory. */
void rgds_targets_discard_upper_depth(const struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,const struct UpperTarget *upper){
    if(RGDS_P2_DISCARD_UPPER_DEPTH&&!t->keep_upper_depth&&upper){
        const GLenum dead=GL_DEPTH_ATTACHMENT;
        svc->gl->InvalidateFramebuffer(GL_FRAMEBUFFER,1,&dead);
        svc->stats->upper_depth_discards++;
        if(rgds_target_p3pc_enabled())
            rgds_p3_pass_census_note_depth_discard((unsigned)upper->width,(unsigned)upper->height);
    }
}
int rgds_targets_select_decal(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc,uint32_t flags,const struct UpperTarget *upper,int is_preview,GLuint sampler){
    if(!(flags&RGDS_SHADER_OPT_DECAL_COMPARE)){rgds_targets_end_decal(t,svc);return 1;}
    int p3pc=rgds_target_p3pc_enabled();
    if(p3pc)rgds_p3_pass_census_note_decal_request();
    GLuint color=is_preview?t->preview.color:upper?upper->color:t->top;
    GLuint depth=is_preview?t->preview.depth:upper?upper->depth:t->depth;
    GLuint original=is_preview?t->preview.fbo:upper?upper->fbo:t->fbo;
    if(t->decal_active&&t->decal_original==original)return 1;
    rgds_targets_end_decal(t,svc);
    int alias_used=0;GLuint bound=0;
    if(RGDS_P2_DECAL_ALIASES){
        /* UpperTarget pointers always refer to the three fixed slots.
         * Each slot's images are created once and never resized in
         * place. The aliases die before those images at context close. */
        unsigned slot=0;
        uintptr_t up=(uintptr_t)upper,beg=(uintptr_t)t->upper_targets,
                  end=beg+sizeof t->upper_targets,scbeg=(uintptr_t)t->scanout_upper,
                  scend=scbeg+sizeof t->scanout_upper;
        if(is_preview)slot=1u;
        else if(upper&&up>=beg&&up<end)slot=2u+(unsigned)((up-beg)/sizeof t->upper_targets[0]);
        else if(upper&&up>=scbeg&&up<scend)slot=5u+(unsigned)((up-scbeg)/sizeof t->scanout_upper[0]);
        if(slot>=sizeof t->decal_aliases/sizeof t->decal_aliases[0]||
           (slot>=5u&&slot>=5u+(unsigned)t->scanout_upper_count))
            return svc->fail("invalid decal alias slot");
        GLuint alias=t->decal_aliases[slot];
        if(!alias){
            svc->gl->GenFramebuffers(1,&alias);
            if(!alias)return svc->fail("decal alias allocation");
            rgds_target_bind(svc,GL_FRAMEBUFFER,alias);
            rgds_target_attach(svc,GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
            svc->stats->decal_attachment_updates++;svc->stats->decal_completeness_checks++;
            GLenum complete=rgds_target_check_fbo(svc,GL_FRAMEBUFFER);
            if(complete!=GL_FRAMEBUFFER_COMPLETE||!svc->check("decal alias allocation")){
                rgds_target_bind(svc,GL_FRAMEBUFFER,original);
                svc->gl->DeleteFramebuffers(1,&alias);
                return svc->fail("incomplete decal alias framebuffer");
            }
            t->decal_aliases[slot]=alias;svc->stats->decal_alias_creates++;
        }else rgds_target_bind(svc,GL_FRAMEBUFFER,alias);
        alias_used=1;bound=alias;
    }else{
        if(!t->decal_fbo)svc->gl->GenFramebuffers(1,&t->decal_fbo);
        if(!t->decal_fbo)return svc->fail("decal color-only framebuffer allocation");
        rgds_target_bind(svc,GL_FRAMEBUFFER,t->decal_fbo);
        if(t->decal_color!=color){
            rgds_target_attach(svc,GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
            svc->stats->decal_attachment_updates++;svc->stats->decal_completeness_checks++;
            if(rgds_target_check_fbo(svc,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
                rgds_target_bind(svc,GL_FRAMEBUFFER,original);
                return svc->fail("incomplete decal color-only framebuffer");
            }
            t->decal_color=color;
        }
        bound=t->decal_fbo;
    }
    /* Upper D24 storage has no mip chain; use an existing complete
     * nearest/clamp sampler independently of the texture defaults. */
    rgds_target_bind_texture(svc,2,depth);svc->gl->BindSampler(2,sampler);svc->gl->ActiveTexture(GL_TEXTURE0);
    t->decal_original=original;t->decal_active=1;svc->stats->decal_target_entries++;
    int ok=svc->check("decal color-only target");
    if(ok&&p3pc)rgds_p3_pass_census_note_decal_enter(alias_used,
        is_preview?1:upper?2:0,original,bound,
        (unsigned)(is_preview?RGDS_W:upper?upper->width:RGDS_W),
        (unsigned)(is_preview?RGDS_H:upper?upper->height:RGDS_H));
    return ok;
}

int rgds_targets_open_preview(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    if(t->preview.fbo)return 1;
    svc->gl->GenTextures(1,&t->preview.color);rgds_target_init_texture(svc,t->preview.color,RGDS_W,RGDS_H,NULL);
    svc->gl->GenTextures(1,&t->preview.depth);rgds_target_bind_texture(svc,0,t->preview.depth);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    svc->gl->TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    svc->gl->TexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,RGDS_W,RGDS_H,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    svc->gl->GenFramebuffers(1,&t->preview.fbo);rgds_target_bind(svc,GL_FRAMEBUFFER,t->preview.fbo);
    rgds_target_attach(svc,GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t->preview.color,0);
    rgds_target_attach(svc,GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,t->preview.depth,0);
    if(rgds_target_check_fbo(svc,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return svc->fail("incomplete equipment preview target");
    if(!svc->check("equipment preview allocation"))return 0;
    if(rgds_target_p3pc_enabled())rgds_p3_pass_census_note_preview_opened(t->preview.fbo);
    return 1;
}
/* GLES3 permits separate READ and DRAW framebuffer bindings. Save
 * both across capture/readback, including the color-only DEC target.
 * The combined temporary bind matches the existing SDL read path. */
int rgds_targets_read_rgba(const struct RgdsTargetServices *svc,GLuint fbo,int x,int y,int w,int h,void *out,const char *label){
    GLint read_fb=0,draw_fb=0;
    svc->gl->GetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read_fb);
    svc->gl->GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw_fb);
    /* Use the same combined FBO bind as the proven SDL path. Restore
     * BOTH actual bindings; no draw is issued while reading. */
    rgds_target_bind(svc,GL_FRAMEBUFFER,fbo);
    rgds_target_read(svc,x,y,w,h,GL_RGBA,GL_UNSIGNED_BYTE,out);
    if(read_fb==draw_fb)rgds_target_bind(svc,GL_FRAMEBUFFER,(GLuint)read_fb);
    else{
        rgds_target_bind(svc,GL_DRAW_FRAMEBUFFER,(GLuint)draw_fb);
        rgds_target_bind(svc,GL_READ_FRAMEBUFFER,(GLuint)read_fb);
    }
    int ok=svc->check(label);
    if(ok&&rgds_target_p3pc_enabled()&&w>0&&h>0){
        uint64_t bytes=(uint64_t)w*(uint64_t)h*4u;
        if(bytes<=0xffffffffu)rgds_p3_pass_census_note_read((unsigned)bytes);
    }
    return ok;
}
int rgds_targets_capture_preview(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    static uint8_t rgba[PREVIEW_W*PREVIEW_H*4];
    if(!t->preview.dst||t->preview.complete)return svc->fail("invalid equipment preview completion");
    if(!rgds_targets_read_rgba(svc,t->preview.fbo,0,RGDS_H-PREVIEW_H,PREVIEW_W,PREVIEW_H,rgba,"equipment preview readback"))return 0;
    uint16_t *out=t->preview.dst;
    for(unsigned y=0;y<PREVIEW_H;y++)for(unsigned x=0;x<PREVIEW_W;x++){
        const uint8_t *q=rgba+4*((PREVIEW_H-1-y)*PREVIEW_W+x);
        out[(y*PREVIEW_W+x)^3u]=(uint16_t)(((q[0]>>3)<<11)|((q[1]>>3)<<6)|((q[2]>>3)<<1)|1);
    }
    t->preview.complete=1;svc->stats->preview_readbacks++;
    if(rgds_target_p3pc_enabled())
        rgds_p3_pass_census_note_preview_capture(PREVIEW_W*PREVIEW_H*4u);
    return 1;
}

void rgds_targets_close_aliases_upper(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    if(t->decal_fbo)svc->gl->DeleteFramebuffers(1,&t->decal_fbo);
    /* Delete all color aliases before deleting any borrowed storage. */
    if(svc->gl->DeleteFramebuffers)svc->gl->DeleteFramebuffers(5,t->decal_aliases);
    memset(t->decal_aliases,0,5*sizeof t->decal_aliases[0]);
    t->decal_fbo=t->decal_color=t->decal_original=0;t->decal_active=0;
    rgds_targets_close_scanout_upper(t,svc);
    for(unsigned i=0;i<sizeof t->upper_targets/sizeof t->upper_targets[0];i++)
        if(t->upper_targets[i].fbo)free_upper_target(svc,&t->upper_targets[i]);
    t->upper_selected=NULL;
    t->present_top=0;
}
void rgds_targets_close_preview(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    if(t->preview.fbo)svc->gl->DeleteFramebuffers(1,&t->preview.fbo);
    if(t->preview.color)svc->gl->DeleteTextures(1,&t->preview.color);
    if(t->preview.depth)svc->gl->DeleteTextures(1,&t->preview.depth);
    memset(&t->preview,0,sizeof t->preview);
}
void rgds_targets_close_canonical(struct RgdsRenderTargets *t,const struct RgdsTargetServices *svc){
    if(t->depth_program)svc->gl->DeleteProgram(t->depth_program);
    if(t->depth)svc->gl->DeleteTextures(1,&t->depth);
    if(t->depth_rgba)svc->gl->DeleteTextures(1,&t->depth_rgba);
    if(t->depth_fbo)svc->gl->DeleteFramebuffers(1,&t->depth_fbo);
    if(t->fbo)svc->gl->DeleteFramebuffers(1,&t->fbo);
    if(t->top)svc->gl->DeleteTextures(1,&t->top);
    t->depth_program=t->depth=t->depth_rgba=t->depth_fbo=t->fbo=t->top=0;
}
