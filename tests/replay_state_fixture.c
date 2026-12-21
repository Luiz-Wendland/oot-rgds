#include "rgds_replay_state.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Model the GL observations made by one ordered replay scope. Inactive
 * samplers must not destroy the actual unit bindings. */
static unsigned uses,uniforms,binds,activations,samplers,viewports,scissors,depthfuncs,depthmasks,offsets,blends;
static GLuint active,program,tex[2],samp[2];
static int rect[4],sc[4],last_pose,last_dither,last_dither_width;
static GLenum last_depth,last_src,last_dst;
static void use(GLuint id){uses++;program=id;}
static void ui(GLint loc,GLint v){uniforms++;if(loc==1)last_pose=v;if(loc==2)last_dither=v;if(loc==3)last_dither_width=v;}
static void uf(GLint loc,GLfloat v){(void)loc;(void)v;uniforms++;}
static void u4(GLint loc,GLfloat a,GLfloat b,GLfloat c,GLfloat d){(void)loc;(void)a;(void)b;(void)c;(void)d;uniforms++;}
static void act(GLenum e){assert(e==GL_TEXTURE0||e==GL_TEXTURE0+1);active=e-GL_TEXTURE0;activations++;}
static void bind(GLenum e,GLuint id){assert(e==GL_TEXTURE_2D);tex[active]=id;binds++;}
static void sampler(GLuint u,GLuint id){assert(u<2);samp[u]=id;samplers++;}
static void vp(GLint x,GLint y,GLsizei w,GLsizei h){rect[0]=x;rect[1]=y;rect[2]=w;rect[3]=h;viewports++;}
static void scissor(GLint x,GLint y,GLsizei w,GLsizei h){sc[0]=x;sc[1]=y;sc[2]=w;sc[3]=h;scissors++;}
static void enable(GLenum e){assert(e==GL_SCISSOR_TEST||e==GL_DEPTH_TEST||e==GL_POLYGON_OFFSET_FILL||e==GL_BLEND);}
static void disable(GLenum e){enable(e);}
static void df(GLenum e){last_depth=e;depthfuncs++;}
static void dm(GLboolean v){(void)v;depthmasks++;}
static void offset(GLfloat f,GLfloat u){assert(f<=0&&u==-1.0f);offsets++;}
static void blend(GLenum a,GLenum b){last_src=a;last_dst=b;blends++;}
int main(void){
    static struct RgdsTextureResources t;
    static struct RgdsRenderStats stats;
    static struct ShaderProgram programs[RGDS_SHADER_INDEX_LIMIT];
    static struct ReplayScope scope;
    const struct rgds_gl_dispatch gl={
        .UseProgram=use,.Uniform1i=ui,.Uniform1f=uf,.Uniform4f=u4,
        .ActiveTexture=act,.BindTexture=bind,.BindSampler=sampler,
        .Viewport=vp,.Scissor=scissor,.Enable=enable,.Disable=disable,
        .DepthFunc=df,.DepthMask=dm,.PolygonOffset=offset,.BlendFunc=blend
    };
    struct RgdsReplayContext ctx={&gl,&t,programs,&stats,7,0,0,0};
    for(unsigned i=0;i<9;i++)t.samplers[i]=100+i;
    struct ShaderProgram *a=&programs[0],*b=&programs[1];
    *a=(struct ShaderProgram){.id=10,.flags=RGDS_SHADER_OPT_CC9|SHADER_OPT_TEX0,
        .pose=1,.dither=2,.dither_width=3,.decal_slope=-1,.prim=-1,.env=-1,.fog=-1,
        .lod=-1,.plod=-1,.alpha_ref=-1,.blend_weight=-1,.filter0=4,.filter1=-1,.blend=-1};
    *b=*a;b->id=11;b->flags=RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_KEEP_COLOR;b->filter0=-1;
    struct ReplayBatch first={.program=a,.vp={1,2,319,238},.sc={0,0,320,240},
        .sc_on=1,.depthtest=1,.depthmask=1,.dither_mode=1};
    first.tex[0]=(struct Tex){.id=21,.w=4,.h=4,.cms=1,.cmt=2};
    struct ReplayBatch middle=first;middle.program=b;memset(middle.tex,0,sizeof middle.tex);
    struct ReplayBatch again=first,changed=first;changed.tex[0].cms=2;
    struct UpperTarget upper={.width=480,.height=360};
    rgds_replay_apply(&ctx,&first,NULL,2,&upper,&scope,a,GPU_PROBE_EXACT);
    assert(uses==1&&program==10&&uniforms==4&&last_pose==2&&last_dither==29&&last_dither_width==480);
    assert(binds==1&&samplers==1&&tex[0]==21&&samp[0]==105);
    assert(viewports==1&&rect[0]==2&&rect[1]==3&&rect[2]==478&&rect[3]==357);
    assert(scissors==1&&sc[2]==480&&sc[3]==360&&last_depth==GL_LEQUAL);
    assert(last_src==GL_SRC_ALPHA&&last_dst==GL_ONE_MINUS_SRC_ALPHA);
    unsigned first_calls=stats.replay_batch_state_calls;
    rgds_replay_apply(&ctx,&first,&first,2,&upper,&scope,a,GPU_PROBE_EXACT);
    assert(stats.replay_batch_state_calls==first_calls);
    rgds_replay_apply(&ctx,&middle,&first,2,&upper,&scope,b,GPU_PROBE_EXACT);
    assert(uses==2&&binds==1&&samplers==1&&last_src==GL_ZERO&&last_dst==GL_ONE);
    unsigned before=uniforms;
    rgds_replay_apply(&ctx,&again,&middle,2,&upper,&scope,a,GPU_PROBE_EXACT);
    assert(uses==3&&uniforms==before&&binds==1&&samplers==1);
    assert(stats.replay_uniform_revisits==1&&stats.replay_texture_bind_skips==1&&stats.replay_sampler_bind_skips==1);
    rgds_replay_apply(&ctx,&changed,&again,2,&upper,&scope,a,GPU_PROBE_EXACT);
    assert(uses==3&&binds==1&&samplers==2&&samp[0]==108);
    assert(stats.replay_texture_bind_skips==2);
    struct ReplayBatch two_units=changed;
    two_units.tex[1]=(struct Tex){.id=31,.w=4,.h=4,.cms=1,.cmt=1};
    rgds_replay_apply(&ctx,&two_units,&changed,2,&upper,&scope,a,GPU_PROBE_EXACT);
    assert(active==1&&tex[0]==21&&tex[1]==31&&activations==2);
    struct ReplayBatch return_unit=two_units;
    return_unit.tex[0].id=22;return_unit.tex[1].id=0;
    rgds_replay_apply(&ctx,&return_unit,&two_units,2,&upper,&scope,a,GPU_PROBE_EXACT);
    assert(active==0&&tex[0]==22&&tex[1]==31&&activations==3);
    /* DEC target entry/exit may force unit zero. Invalidate only that
     * observation; returning to unit one must issue ActiveTexture again. */
    rgds_replay_invalidate_active_texture(&scope);
    act(GL_TEXTURE0);
    struct ReplayBatch dec_return=return_unit;
    dec_return.tex[1].id=32;
    rgds_replay_apply(&ctx,&dec_return,&return_unit,2,&upper,&scope,a,GPU_PROBE_EXACT);
    assert(active==1&&tex[0]==22&&tex[1]==32&&activations==5&&binds==4);
    /* New target/pose: discard all per-program and texture observations. */
    unsigned binds_before_reset=binds,activations_before_reset=activations;
    memset(&scope,0,sizeof scope);ctx.dither_disabled=1;
    rgds_replay_apply(&ctx,&first,NULL,3,NULL,&scope,a,GPU_PROBE_EXACT);
    assert(uses==4&&binds==binds_before_reset+1&&samplers==4&&
           activations==activations_before_reset+1&&last_pose==0&&last_dither==31&&last_dither_width==0);
    assert(viewports==2&&rect[0]==1&&rect[1]==2&&rect[2]==319&&rect[3]==238);
    assert(scissors==2&&sc[2]==320&&sc[3]==240);
    assert(depthfuncs==2&&depthmasks==2&&offsets==2&&blends==4);
    puts("PASS: scoped uniform revisits, inactive samplers, active-unit suppression, DEC invalidation and pass reset");
    return 0;
}
