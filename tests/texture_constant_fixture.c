#include "rgds_texture_resources.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Host mock of the GLES texture resource owner. No GL context is created;
 * this checks decoded RGBA8 constancy detection, generation identity,
 * same-size TexSubImage2D mutation, pinned rename, opt-in gating and the
 * exact CC9-byte-only filter bypass predicate. */
static GLuint next_id=1,bound[2];
static unsigned live[64],images,subs,deleted;
static int errors;
static int fail(const char *message,...){assert(message);errors++;return 0;}
static int check(const char *where){assert(where);return 1;}
static void gen(GLsizei n,GLuint *ids){while(n--){assert(next_id<64);*ids=next_id++;live[*ids]=1;ids++;}}
static void del(GLsizei n,const GLuint *ids){while(n--){assert(*ids&&live[*ids]);live[*ids]=0;ids++;deleted++;}}
static void active_texture(GLenum x){assert(x==GL_TEXTURE0||x==GL_TEXTURE0+1);}
static void bind(GLenum type,GLuint id){assert(type==GL_TEXTURE_2D&&id&&live[id]);bound[0]=id;}
static void param(GLenum type,GLenum name,GLint val){(void)type;(void)name;(void)val;}
static void pixel(GLenum type,GLint val){assert(type==GL_UNPACK_ALIGNMENT&&val==1);}
static void image(GLenum target,GLint level,GLint internal,GLsizei w,GLsizei h,GLint border,GLenum fmt,GLenum type,const void *p){
    assert(target==GL_TEXTURE_2D&&!level&&internal==GL_RGBA8&&w>0&&h>0&&!border&&fmt==GL_RGBA&&type==GL_UNSIGNED_BYTE&&p);images++;
}
static void sub(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum fmt,GLenum type,const void *p){
    assert(target==GL_TEXTURE_2D&&!level&&!x&&!y&&w>0&&h>0&&fmt==GL_RGBA&&type==GL_UNSIGNED_BYTE&&p);subs++;
}
static void sampler_param(GLuint id,GLenum name,GLint value){assert(id&&name&&value);}
static void sampler_del(GLsizei n,const GLuint *ids){assert(n==9&&ids[0]);del(n,ids);}

static void fill(uint8_t *p,size_t pixels,uint8_t r,uint8_t g,uint8_t b,uint8_t a){
    for(size_t i=0;i<pixels;i++){p[4*i]=r;p[4*i+1]=g;p[4*i+2]=b;p[4*i+3]=a;}
}
int main(void){
    static struct RgdsTextureResources r;
    static struct RgdsRenderStats stats;
    const struct rgds_gl_dispatch gl={
        .GenTextures=gen,.DeleteTextures=del,.GenSamplers=gen,.DeleteSamplers=sampler_del,
        .SamplerParameteri=sampler_param,.ActiveTexture=active_texture,.BindTexture=bind,
        .TexParameteri=param,.PixelStorei=pixel,.TexImage2D=image,.TexSubImage2D=sub
    };
    const struct RgdsTextureServices svc={&gl,&stats,fail,check};
    uint8_t a[4*4*4],b[4*4*4],snapbuf[4*4*4];
    fill(a,16,12,34,56,78);
    fill(b,16,12,34,56,78);
    memset(a,0,sizeof a); /* start from a known zeroed, nonconstant? zero is constant */
    rgds_textures_reset_selection(&r);
    assert(rgds_textures_open_samplers(&r,&svc));
    assert(rgds_textures_new(&r,&svc)==0);
    rgds_textures_select(&r,&svc,0,0,0);

    /* Default/reference profile: no scan, no constancy bit, counters stay 0. */
    fill(a,16,12,34,56,78);
    rgds_textures_upload(&r,&svc,a,4,4,0);
    assert(images==1&&subs==0&&r.tex[0].constant==0&&r.constant_uploads==0);

    /* Opt-in profile detects constant RGBA8 after decode/upload. */
    r.constant_bypass_enabled=1;
    rgds_textures_upload(&r,&svc,a,4,4,0); /* same size: TexSubImage2D */
    assert(images==1&&subs==1&&r.tex[0].constant==1&&r.constant_uploads==1);

    /* Every channel participates: mutating only alpha must clear the flag. */
    memcpy(b,a,sizeof a);b[sizeof b-1]^=1;
    rgds_textures_upload(&r,&svc,b,4,4,0);
    assert(subs==2&&r.tex[0].constant==0&&r.constant_uploads==1);

    /* Restoring equal pixels re-detects, including via a different channel. */
    fill(b,16,12,34,56,78);
    rgds_textures_upload(&r,&svc,b,4,4,0);
    assert(r.tex[0].constant==1&&r.constant_uploads==2);

    /* Pinned rename: old snapshot keeps old identity/content constancy;
     * the new generation recomputes from the newly decoded pixels. */
    struct Tex snap=rgds_textures_pin(&r,0);
    GLuint old_id=snap.id;
    fill(b,16,0,0,0,0);
    rgds_textures_upload(&r,&svc,b,4,4,1);
    struct Tex fresh=r.tex[0];
    assert(fresh.id!=old_id&&fresh.constant==1&&snap.constant==1);
    assert(old_id==snap.id&&live[old_id]&&r.nr==1);
    (void)rgds_textures_pin(&r,0); /* pin the newly published generation */
    memcpy(snapbuf,a,sizeof a);snapbuf[3]=99;
    rgds_textures_upload(&r,&svc,snapbuf,4,4,1);
    assert(r.tex[0].id!=fresh.id&&r.tex[0].constant==0&&fresh.constant==1);
    rgds_textures_retire_record(&r,&svc,0);

    /* 1xN constant rows are detected too; mutation to a mixed row clears. */
    uint8_t row[4*4];fill(row,4,7,8,9,10);
    rgds_textures_upload(&r,&svc,row,4,1,0);
    assert(r.tex[0].w==4&&r.tex[0].h==1&&r.tex[0].constant==1);
    row[4*3+2]=11;
    rgds_textures_upload(&r,&svc,row,4,1,0);
    assert(r.tex[0].constant==0);
    uint64_t uploads=r.constant_uploads;
    r.constant_bypass_enabled=0;
    fill(row,4,7,8,9,10);
    rgds_textures_upload(&r,&svc,row,4,1,0);
    assert(r.tex[0].constant==0&&r.constant_uploads==uploads);

    /* Filter bypass predicate: only CC9 byte textures with a live declared
     * sampler and a constant texture may force filter=0. Legacy normalized
     * shaders and filter=0 itself stay untouched. */
    struct Tex ct={.constant=1},nonct={.constant=0};
    uint32_t cc9t0=RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0;
    uint32_t cc9t1=RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX1;
    uint32_t legacy=SHADER_OPT_TEX0|SHADER_OPT_ALPHA;
    assert(rgds_texture_constant_filter_bypass(1,cc9t0,0,&ct,1));
    assert(rgds_texture_constant_filter_bypass(1,cc9t0,0,&ct,3));
    assert(!rgds_texture_constant_filter_bypass(1,cc9t0,0,&ct,0));
    assert(!rgds_texture_constant_filter_bypass(0,cc9t0,0,&ct,1));
    assert(!rgds_texture_constant_filter_bypass(1,legacy,0,&ct,1));
    assert(!rgds_texture_constant_filter_bypass(1,cc9t0,0,&nonct,1));
    assert(!rgds_texture_constant_filter_bypass(1,cc9t0,0,NULL,1));
    assert(!rgds_texture_constant_filter_bypass(1,cc9t0,1,&ct,1));
    assert(rgds_texture_constant_filter_bypass(1,cc9t1,1,&ct,1));

    rgds_textures_close_samplers(&r,&svc);
    rgds_textures_close_slots(&r,&svc);
    assert(!r.nt&&errors==0);
    (void)deleted;
    puts("PASS: constant texture detection, mutation/subimage/rename identity, opt-in gating and CC9-byte-only filter bypass");
    return 0;
}
