#include "rgds_texture_resources.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static GLuint next_id=1,active,bound[3];
static unsigned live[128],images,subs,deleted,generated,params,samplers_deleted;
static int fail_check,errors;
static unsigned check_calls;
static int fail(const char *message,...){assert(message);errors++;return 0;}
static int check(const char *where){assert(where);check_calls++;return !fail_check;}
static void gen(GLsizei n,GLuint *ids){
    while(n--){assert(next_id<128);*ids=next_id++;live[*ids++]=1;generated++;}
}
static void del(GLsizei n,const GLuint *ids){
    while(n--){assert(*ids&&live[*ids]);live[*ids++]=0;deleted++;}
}
static void active_texture(GLenum x){assert(x>=GL_TEXTURE0&&x<GL_TEXTURE0+3);active=x-GL_TEXTURE0;}
static void bind(GLenum type,GLuint id){assert(type==GL_TEXTURE_2D&&id&&live[id]);bound[active]=id;}
static void param(GLenum type,GLenum name,GLint val){assert(type==GL_TEXTURE_2D&&name&&val);params++;}
static void pixel(GLenum type,GLint val){assert(type==GL_UNPACK_ALIGNMENT&&val==1);}
static void image(GLenum target,GLint level,GLint internal,GLsizei w,GLsizei h,GLint border,GLenum fmt,GLenum type,const void *p){
    assert(target==GL_TEXTURE_2D&&!level&&internal==GL_RGBA8&&w>0&&h>0&&!border&&fmt==GL_RGBA&&type==GL_UNSIGNED_BYTE&&p);images++;
}
static void sub(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum fmt,GLenum type,const void *p){
    assert(target==GL_TEXTURE_2D&&!level&&!x&&!y&&w>0&&h>0&&fmt==GL_RGBA&&type==GL_UNSIGNED_BYTE&&p);subs++;
}
static void sampler_param(GLuint id,GLenum name,GLint value){assert(id&&name&&value);}
static void sampler_del(GLsizei n,const GLuint *ids){assert(n==9&&ids[0]);del(n,ids);samplers_deleted++;}
int main(void){
    static struct RgdsTextureResources r;
    static struct RgdsRenderStats stats;
    const struct rgds_gl_dispatch gl={
        .GenTextures=gen,.DeleteTextures=del,.GenSamplers=gen,.DeleteSamplers=sampler_del,
        .SamplerParameteri=sampler_param,.ActiveTexture=active_texture,.BindTexture=bind,
        .TexParameteri=param,.PixelStorei=pixel,.TexImage2D=image,.TexSubImage2D=sub
    };
    const struct RgdsTextureServices svc={&gl,&stats,fail,check};
    uint8_t rgba[64]={0};
    rgds_textures_reset_selection(&r);
    assert(r.selected[0]==UINT32_MAX&&r.selected[1]==UINT32_MAX&&!r.pool_enabled);
    assert(rgds_textures_open_samplers(&r,&svc));
    assert(rgds_textures_new(&r,&svc)==0);
    GLuint first=r.tex[0].id;
    rgds_textures_select(&r,&svc,0,0,0);
    assert(bound[0]==first);
    rgds_textures_sampler(&r,&svc,0,1,1,2);
    rgds_textures_select(&r,&svc,1,0,1);
    assert(!bound[1]&&stats.record_deferred_calls==2&&r.tile_sampler[1].filter==1);
    rgds_textures_upload(&r,&svc,rgba,4,4,0);
    rgds_textures_upload(&r,&svc,rgba,4,4,0);
    assert(images==1&&subs==1&&r.tex[0].id==first&&bound[1]==first);
    struct Tex snapshot=rgds_textures_pin(&r,0);
    rgds_textures_upload(&r,&svc,rgba,4,4,1);
    GLuint second=r.tex[0].id;
    assert(first!=second&&snapshot.id==first&&live[first]&&r.nr==1&&params==4);
    assert(stats.work.texture_renames==1&&stats.work.texture_same_size_renames==1);
    rgds_textures_upload(&r,&svc,rgba,4,4,1);
    assert(r.tex[0].id==second&&r.nr==1&&subs==2);
    rgds_textures_retire_record(&r,&svc,1);
    assert(!live[first]&&live[second]&&!r.nr&&!r.pinned[0]&&!r.pool_count);
    /* Failed generation must not publish a slot. */
    unsigned before=deleted;
    fail_check=1;
    assert(rgds_textures_new(&r,&svc)==UINT32_MAX&&r.nt==1&&deleted==before+1);
    fail_check=0;
    /* Failed pinned upload must keep the referenced generation alive.
     * Reuse a retained name to reach upload check, not generate check. */
    r.pool_enabled=1;
    (void)rgds_textures_pin(&r,0);
    rgds_textures_upload(&r,&svc,rgba,4,4,1);
    GLuint third=r.tex[0].id;
    rgds_textures_retire_record(&r,&svc,1);
    assert(r.pool_count==1&&r.pool[0].id==second&&r.pool_bytes==64&&live[second]);
    (void)rgds_textures_pin(&r,0);
    fail_check=1;
    rgds_textures_upload(&r,&svc,rgba,4,4,1);
    assert(r.tex[0].id==third&&live[third]&&!live[second]&&!r.nr&&!r.pool_count);
    fail_check=0;
    rgds_textures_upload(&r,&svc,rgba,4,4,1);
    GLuint fourth=r.tex[0].id;
    assert(fourth!=third&&r.nr==1);
    rgds_textures_retire_record(&r,&svc,1);
    assert(r.pool_count==1&&r.pool[0].id==third);
    (void)rgds_textures_pin(&r,0);
    unsigned old_generated=generated;
    rgds_textures_upload(&r,&svc,rgba,4,4,1);
    assert(generated==old_generated&&r.tex[0].id==third&&live[fourth]);
    assert(stats.work.texture_pool_reuses==1&&stats.work.texture_pool_reuse_bytes==64);
    rgds_textures_retire_record(&r,&svc,1);
    assert(r.pool_count==1&&r.pool[0].id==fourth);
    rgds_textures_drain_pool(&r,&svc);
    assert(!live[fourth]&&live[third]&&!r.pool_count&&!r.pool_bytes);
    (void)rgds_textures_pin(&r,0);
    r.nr=REC_RETIRED_LIMIT;
    old_generated=generated;
    rgds_textures_upload(&r,&svc,rgba,4,4,1);
    assert(r.tex[0].id==third&&generated==old_generated&&r.nr==REC_RETIRED_LIMIT);
    r.nr=0;
    rgds_textures_retire_record(&r,&svc,0);
    rgds_textures_close_samplers(&r,&svc);
    rgds_textures_close_slots(&r,&svc);
    assert(!r.nt&&samplers_deleted==1&&generated==deleted&&errors==2&&check_calls>0);
    puts("PASS: texture generation ownership, immutable snapshots, upload failure, retirement, opt-in reuse and teardown");
    return 0;
}
