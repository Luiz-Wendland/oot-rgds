#include "rgds_render_targets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static GLuint next_id=10,draw_fb=2,read_fb=3,active=1,tex[3]={4,5,6};
static unsigned live[128],kind[128],attachments[128],depth_attachment[128],is_alias[128];
static unsigned generated,deleted,fail_next_gen,fail_status,errors,reads,discarded;
static int fail(const char *fmt,...){assert(fmt);errors++;return 0;}
static GLenum get_error(void){return GL_NO_ERROR;}
static int check(const char *where){assert(where);return 1;}
static void gen_names(GLsizei n,GLuint *out,unsigned k){
    while(n--){if(fail_next_gen){fail_next_gen=0;*out++=0;continue;}
        assert(next_id<128);*out=next_id++;live[*out]=1;kind[*out++]=k;generated++;}
}
static void gen_tex(GLsizei n,GLuint *out){gen_names(n,out,1);}
static void gen_fb(GLsizei n,GLuint *out){gen_names(n,out,2);}
static void del_names(GLsizei n,const GLuint *ids,unsigned k){
    while(n--){GLuint id=*ids++;if(!id)continue;assert(live[id]&&kind[id]==k);
        if(k==1)for(unsigned j=10;j<next_id;j++)
            if(live[j]&&kind[j]==2&&attachments[j]==id&&is_alias[j])assert(!"color storage deleted before alias");
        live[id]=0;deleted++;}
}
static void del_tex(GLsizei n,const GLuint *ids){del_names(n,ids,1);}
static void del_fb(GLsizei n,const GLuint *ids){del_names(n,ids,2);}
static void bind_fb(GLenum target,GLuint id){
    if(target==GL_FRAMEBUFFER||target==GL_DRAW_FRAMEBUFFER)draw_fb=id;
    if(target==GL_FRAMEBUFFER||target==GL_READ_FRAMEBUFFER)read_fb=id;
}
static void get(GLenum target,GLint *v){
    if(target==GL_DRAW_FRAMEBUFFER_BINDING)*v=(GLint)draw_fb;
    else if(target==GL_READ_FRAMEBUFFER_BINDING)*v=(GLint)read_fb;
    else if(target==GL_ACTIVE_TEXTURE)*v=(GLint)(GL_TEXTURE0+active);
    else{assert(target==GL_TEXTURE_BINDING_2D);*v=(GLint)tex[active];}
}
static void active_tex(GLenum unit){assert(unit>=GL_TEXTURE0&&unit<=GL_TEXTURE0+2);active=unit-GL_TEXTURE0;}
static void bind_tex(GLenum target,GLuint id){assert(target==GL_TEXTURE_2D);tex[active]=id;}
static void param(GLenum target,GLenum name,GLint v){assert(target==GL_TEXTURE_2D&&name&&v);}
static void image(GLenum target,GLint level,GLint internal,GLsizei w,GLsizei h,GLint border,GLenum fmt,GLenum type,const void *data){
    assert(target==GL_TEXTURE_2D&&!level&&!border&&w>0&&h>0&&!data);
    assert((internal==GL_RGBA8&&fmt==GL_RGBA&&type==GL_UNSIGNED_BYTE)||
           (internal==GL_DEPTH_COMPONENT24&&fmt==GL_DEPTH_COMPONENT&&type==GL_UNSIGNED_INT));
}
static void attach(GLenum target,GLenum attachment,GLenum textarget,GLuint id,GLint level){
    assert(target==GL_FRAMEBUFFER&&textarget==GL_TEXTURE_2D&&!level&&draw_fb>=10&&live[draw_fb]&&live[id]);
    if(attachment==GL_COLOR_ATTACHMENT0)attachments[draw_fb]=id;
    else{assert(attachment==GL_DEPTH_ATTACHMENT);depth_attachment[draw_fb]=id;}
}
static GLenum status(GLenum target){assert(target==GL_FRAMEBUFFER);return fail_status?0:GL_FRAMEBUFFER_COMPLETE;}
static void sampler(GLuint unit,GLuint id){assert(unit==2&&(id==99||!id));}
static void invalidate(GLenum target,GLsizei n,const GLenum *a){assert(target==GL_FRAMEBUFFER&&n==1&&*a==GL_DEPTH_ATTACHMENT);discarded++;}
static void read_pixels(GLint x,GLint y,GLsizei w,GLsizei h,GLenum fmt,GLenum type,void *out){
    assert(x>=0&&y>=0&&w>0&&h>0&&fmt==GL_RGBA&&type==GL_UNSIGNED_BYTE&&out);
    memset(out,0,(size_t)w*h*4);reads++;
}
int main(void){
    struct RgdsRenderTargets t={0};
    struct RgdsRenderStats stats={0};
    const struct rgds_gl_dispatch gl={.GenTextures=gen_tex,.DeleteTextures=del_tex,
        .GenFramebuffers=gen_fb,.DeleteFramebuffers=del_fb,.BindFramebuffer=bind_fb,
        .GetIntegerv=get,.GetError=get_error,.ActiveTexture=active_tex,.BindTexture=bind_tex,
        .TexParameteri=param,.TexImage2D=image,.FramebufferTexture2D=attach,
        .CheckFramebufferStatus=status,.BindSampler=sampler,.InvalidateFramebuffer=invalidate,.ReadPixels=read_pixels};
    const struct RgdsTargetServices svc={&gl,&stats,fail,check};
    assert(!rgds_targets_prepare_upper(&t,&svc,3,640,480));
    assert(!rgds_targets_select_upper(&t,1)&&!t.upper_selected);
    assert(rgds_targets_prepare_upper(&t,&svc,0,320,240)&&!generated);
    fail_next_gen=1;
    assert(!rgds_targets_prepare_upper(&t,&svc,1,480,360)&&!t.upper_targets[0].fbo);
    assert(draw_fb==2&&read_fb==3&&active==1&&tex[0]==4&&!generated);
    fail_status=1;
    assert(!rgds_targets_prepare_upper(&t,&svc,1,480,360)&&!t.upper_targets[0].fbo&&generated==deleted);
    assert(draw_fb==2&&read_fb==3&&active==1&&tex[0]==4);
    fail_status=0;
    assert(rgds_targets_prepare_upper(&t,&svc,1,480,360)&&!t.upper_selected);
    assert(draw_fb==2&&read_fb==3&&active==1&&tex[0]==4);
    unsigned before=generated;
    assert(rgds_targets_prepare_upper(&t,&svc,1,480,360)&&generated==before);
    assert(rgds_targets_select_upper(&t,1)&&t.upper_selected==&t.upper_targets[0]&&!t.present_top);
    struct UpperTarget *upper=t.upper_selected;
    assert(attachments[upper->fbo]==upper->color&&depth_attachment[upper->fbo]==upper->depth);
    rgds_targets_open_top(&t,&svc);assert(rgds_targets_open_canonical(&t,&svc));
    assert(rgds_targets_open_preview(&t,&svc));
    assert(rgds_targets_select_decal(&t,&svc,RGDS_SHADER_OPT_DECAL_COMPARE,upper,0,99));
    GLuint alias=t.decal_aliases[2];is_alias[alias]=1;
    assert(alias&&t.decal_active&&draw_fb==alias&&attachments[alias]==upper->color&&!depth_attachment[alias]&&tex[2]==upper->depth);
    assert(rgds_targets_select_decal(&t,&svc,RGDS_SHADER_OPT_DECAL_COMPARE,upper,0,99)&&t.decal_aliases[2]==alias);
    rgds_targets_end_decal(&t,&svc);assert(!t.decal_active&&draw_fb==upper->fbo&&!tex[2]&&!active);
    assert(rgds_targets_select_decal(&t,&svc,RGDS_SHADER_OPT_DECAL_COMPARE,NULL,1,99));
    assert(t.decal_aliases[1]&&t.decal_aliases[1]!=alias);is_alias[t.decal_aliases[1]]=1;
    assert(rgds_targets_select_decal(&t,&svc,0,NULL,1,99)&&!t.decal_active&&draw_fb==t.preview.fbo);
    rgds_targets_discard_upper_depth(&t,&svc,upper);assert(discarded==1);
    t.keep_upper_depth=1;rgds_targets_discard_upper_depth(&t,&svc,upper);
    rgds_targets_discard_upper_depth(&t,&svc,NULL);assert(discarded==1);
    draw_fb=2;read_fb=3;
    uint8_t pixel[4];
    assert(rgds_targets_read_rgba(&svc,t.fbo,0,0,1,1,pixel,"test"));
    assert(draw_fb==2&&read_fb==3&&reads==1&&stats.work.read_rgba_bytes==4);
    assert(rgds_targets_select_upper(&t,0)&&!t.upper_selected&&!t.present_top);
    rgds_targets_close_aliases_upper(&t,&svc);
    rgds_targets_close_preview(&t,&svc);
    /* Canonical targets have existing GL deletion order: depth before
     * FBO. The color alias lifetime is the invariant being tested. */
    rgds_targets_close_canonical(&t,&svc);
    assert(generated==deleted&&!t.top&&!t.depth&&!t.preview.fbo&&!t.decal_active&&!errors);
    puts("PASS: transactional upper targets, alias ownership, depth discard and split read/draw binding restoration");
    return 0;
}
