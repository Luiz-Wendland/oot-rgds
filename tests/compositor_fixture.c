#include "rgds_compositor.h"
#include "perf_overlay.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned active,uploads,first_row,row_count,checks,errors,clears,discards,draws,fbos,overlays;
static int reject_check,mask_all=1,overlay_enabled;
static GLuint bound,program;
static int viewport[4],flip;
static GLuint images[8],programs[8];
static int regions[8][4],flips[8];
static int fail(const char *message,...){assert(message);errors++;return 0;}
static int check(const char *where){assert(where);checks++;return !reject_check;}
static void activate(GLenum unit){assert(unit==GL_TEXTURE0);active++;}
static void bind(GLenum target,GLuint id){assert(target==GL_TEXTURE_2D&&id);bound=id;}
static void upload(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum fmt,GLenum type,const void *p){
    assert(target==GL_TEXTURE_2D&&!level&&!x&&y>=0&&w==RGDS_W&&h>0&&y+h<=RGDS_H&&fmt==GL_RGBA&&type==GL_UNSIGNED_BYTE&&p);
    assert(bound==23);uploads++;first_row=(unsigned)y;row_count=(unsigned)h;
}
static void fbo(GLenum target,GLuint id){assert(target==GL_FRAMEBUFFER&&!id);fbos++;}
static void disable(GLenum e){assert(e==GL_DEPTH_TEST||e==GL_SCISSOR_TEST||e==GL_BLEND||e==GL_POLYGON_OFFSET_FILL);}
static void vp(GLint x,GLint y,GLsizei w,GLsizei h){viewport[0]=x;viewport[1]=y;viewport[2]=w;viewport[3]=h;}
static void clear_color(GLfloat r,GLfloat g,GLfloat b,GLfloat a){assert(!r&&!g&&!b&&a==1);}
static void get(GLenum e,GLint *v){assert(e==GL_COLOR_WRITEMASK);for(unsigned i=0;i<4;i++)v[i]=i==3?mask_all:1;}
static void discard(GLenum e,GLsizei n,const GLenum *v){assert(e==GL_FRAMEBUFFER&&n==1&&*v==GL_COLOR);discards++;}
static void clear(GLbitfield e){assert(e==GL_COLOR_BUFFER_BIT);clears++;}
static void use(GLuint id){assert(id==30||id==31);program=id;}
static void vao(GLuint id){assert(id==32);}
static void sampler(GLuint u,GLuint id){assert(!u&&!id);}
static void ui(GLint loc,GLint v){assert(loc>=0);if(loc==1)flip=v;}
static void uf(GLint loc,GLfloat v){assert(loc==4&&v>=0&&v<=1);}
static void draw(GLenum mode,GLint first,GLsizei n){
    assert(mode==GL_TRIANGLES&&!first&&n==3&&draws<8);
    images[draws]=bound;programs[draws]=program;flips[draws]=flip;
    memcpy(regions[draws],viewport,sizeof viewport);draws++;
}
int rgds_perf_overlay_compose(const struct rgds_gl_dispatch *gl,int h,int x,int y,int w,int height,GLint loc){
    assert(gl&&h>0&&x>=0&&y==0&&w>0&&height>0&&loc==1);
    overlays++;
    if(overlay_enabled)flip=1;
    return overlay_enabled;
}
int main(void){
    static struct RgdsCompositor c;
    static struct RgdsRenderStats stats;
    static uint8_t pixels[RGDS_W*RGDS_H*4];
    const struct rgds_gl_dispatch gl={.ActiveTexture=activate,.BindTexture=bind,.TexSubImage2D=upload,
        .BindFramebuffer=fbo,.Disable=disable,.Viewport=vp,.ClearColor=clear_color,.GetIntegerv=get,
        .InvalidateFramebuffer=discard,.Clear=clear,.UseProgram=use,.BindVertexArray=vao,
        .BindSampler=sampler,.Uniform1i=ui,.Uniform1f=uf,.DrawArrays=draw};
    const struct RgdsComposeServices svc={&gl,&stats,fail,check};
    c.bottom=23;c.compose=30;c.compose_plain=31;c.cvao=32;
    c.compose_flip=c.compose_plain_flip=1;c.compose_dim=2;c.compose_filter_mode=3;c.compose_filter_intensity=4;
    assert(rgds_compositor_bottom(&c,&svc,pixels)&&uploads==1&&row_count==240&&first_row==0&&c.bottom_shadow_valid);
    assert(rgds_compositor_bottom(&c,&svc,pixels)&&uploads==1&&stats.bottom_unchanged==1);
    pixels[10*RGDS_W*4]=5;pixels[12*RGDS_W*4+1]=7;
    assert(rgds_compositor_bottom(&c,&svc,pixels)&&uploads==2&&first_row==10&&row_count==3);
    assert(stats.bottom_uploads==2&&stats.bottom_partial_uploads==1&&stats.bottom_upload_bytes==(240u+3u)*RGDS_W*4);
    pixels[0]=8;reject_check=1;
    assert(!rgds_compositor_bottom(&c,&svc,pixels)&&!c.bottom_shadow_valid);
    reject_check=0;
    assert(rgds_compositor_bottom(&c,&svc,pixels)&&first_row==0&&row_count==240);
    rgds_compositor_invalidate_bottom(&c);
    assert(rgds_compositor_bottom(&c,&svc,pixels)&&uploads==5&&row_count==240);
    assert(!rgds_compositor_draw(&c,&svc,22,1,1)&&errors==1&&!fbos);
    /* RG DS original fills every pixel. Plus uses the same layout rule. */
    assert(rgds_compositor_draw(&c,&svc,22,640,960)&&draws==2&&discards==1&&!clears);
    assert(images[0]==22&&images[1]==23&&programs[0]==31&&programs[1]==31&&flips[0]==0&&flips[1]==1);
    assert(regions[0][0]==0&&regions[0][1]==480&&regions[0][2]==640&&regions[0][3]==480);
    assert(regions[1][1]==0&&regions[1][3]==480);
    rgds_compositor_set_filter(&c,2,125);rgds_compositor_set_menu(&c,1);
    assert(c.filter_mode==2&&c.filter_intensity==1.0f&&c.menu_visible);
    overlay_enabled=1;
    assert(rgds_compositor_draw(&c,&svc,22,1024,1536)&&draws==4&&discards==2);
    assert(programs[2]==30&&programs[3]==31&&flips[2]==0&&flips[3]==1);
    assert(regions[2][1]==768&&regions[2][2]==1024&&regions[3][3]==768);
    assert(stats.compose_flip_skips==1);
    rgds_compositor_set_filter(&c,9,-2);rgds_compositor_set_menu(&c,0);
    assert(!c.filter_mode&&!c.filter_intensity&&!c.menu_visible);
    overlay_enabled=0;mask_all=0;
    assert(rgds_compositor_draw(&c,&svc,22,640,960)&&clears==1&&discards==2);
    mask_all=1;
    assert(rgds_compositor_draw(&c,&svc,22,1000,960)&&clears==2&&discards==2&&draws==8);
    assert(stats.compose_full_overwrites==2&&stats.compose_clears==2&&stats.work.fbo_binds==4&&overlays==4);
    assert(stats.compose_plain_layers==7&&stats.compose_effect_layers==1&&stats.compositions==0);
    puts("PASS: compositor dirty rows, failed publication recovery, both panels, effects/overlay and clear/discard policy");
    return 0;
}
