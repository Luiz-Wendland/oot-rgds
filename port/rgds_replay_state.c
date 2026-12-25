#include "rgds_replay_state.h"

static inline void bind(const struct RgdsReplayContext *ctx,unsigned unit,GLuint t){
    ctx->gl->ActiveTexture(GL_TEXTURE0+unit);ctx->gl->BindTexture(GL_TEXTURE_2D,t);
}
static inline void bind_sampler(const struct RgdsReplayContext *ctx,unsigned unit,unsigned cms,unsigned cmt){
    rgds_texture_bind_sampler(ctx->textures,ctx->gl,unit,cms,cmt);
}
static inline void enable(const struct RgdsReplayContext *ctx,GLenum e,int v){
    if(v)ctx->gl->Enable(e);else ctx->gl->Disable(e);
}
static void replay_tex(const struct RgdsReplayContext *ctx,unsigned unit,const struct Tex *t){
    bind(ctx,unit,t->id);
    bind_sampler(ctx,unit,t->cms,t->cmt);
}
/* Replay is ordered, never sort draws by state. The first batch of
 * every pose/target transition installs full state; subsequent batches
 * only issue changes. No assumptions about external GL state survive
 * a pose, a preview clear, composition, or readback. */
static int replay_same_wrap(const struct Tex *a,const struct Tex *b){
    return a->id==b->id&&rgds_texture_wrap(a->cms)==rgds_texture_wrap(b->cms)&&rgds_texture_wrap(a->cmt)==rgds_texture_wrap(b->cmt);
}
#define REPLAY_GL(expr) do{expr;ctx->stats->replay_batch_state_calls++;}while(0)
static inline void bind_scoped(const struct RgdsReplayContext *ctx,struct ReplayScope *scope,unsigned unit,GLuint t){
    if(!scope->active_texture_known||scope->active_texture!=unit){
        REPLAY_GL(ctx->gl->ActiveTexture(GL_TEXTURE0+unit));
        scope->active_texture=unit;scope->active_texture_known=1;
    }
    REPLAY_GL(ctx->gl->BindTexture(GL_TEXTURE_2D,t));
}
static void replay_rect(const struct RgdsReplayContext *ctx,const int r[4],const struct UpperTarget *upper,int scissor_test){
    int x=r[0],y=r[1],w=r[2],h=r[3];
    if(upper){
        /* Scale edges together so adjacent rectangles share a boundary. */
        w=rgds_scaled_edge((int64_t)x+w,RGDS_W,upper->width);
        h=rgds_scaled_edge((int64_t)y+h,RGDS_H,upper->height);
        x=rgds_scaled_edge(x,RGDS_W,upper->width);
        y=rgds_scaled_edge(y,RGDS_H,upper->height);
        w-=x;h-=y;
    }
    if(scissor_test)ctx->gl->Scissor(x,y,w,h);else ctx->gl->Viewport(x,y,w,h);
}
static int replay_depth_test(const struct ReplayBatch *b,enum GpuProbe mode){
    /* The alias has no depth attachment. The no-alias control must also
     * accept every DEC fragment before the unchanged material alpha
     * tests. DEC is only derived for test && !write; no depth is changed. */
    return b->depthtest&&!(mode==GPU_PROBE_DEC_MAIN&&
                          (b->program->flags&RGDS_SHADER_OPT_DECAL_COMPARE));
}
void rgds_replay_apply(const struct RgdsReplayContext *ctx,const struct ReplayBatch *b,const struct ReplayBatch *prev,unsigned pose,
                         const struct UpperTarget *upper,struct ReplayScope *scope,
                         const struct ShaderProgram *p,enum GpuProbe mode){
    /* The mapping from recorded program to probe program is one-to-one
     * for the entire pass. Scoped caches index the actual linked program. */
    int program_changed=!prev||prev->program!=b->program;
    const struct ReplayBatch *uniform_prev=program_changed?NULL:prev;
    if(RGDS_P2_SCOPED_REPLAY){
        unsigned slot=(unsigned)(p-ctx->programs);
        uniform_prev=scope->by_program[slot];
        if(program_changed&&uniform_prev)ctx->stats->replay_uniform_revisits++;
        scope->by_program[slot]=b;
    }
    if(program_changed)REPLAY_GL(ctx->gl->UseProgram(p->id));
    if(!uniform_prev){
        REPLAY_GL(ctx->gl->Uniform1i(p->pose,pose==3?0:(int)pose));
        if(p->dither_width>=0)REPLAY_GL(ctx->gl->Uniform1i(p->dither_width,upper?upper->width:0));
    }
    if(p->decal_slope>=0){
        float slope=-rgds_decal_factor(ctx->vanishing_paths,b->depthtest,b->depthmask,b->decal,b->preview,upper);
        if(!uniform_prev||(RGDS_P2_SCOPED_REPLAY&&
            slope!=-rgds_decal_factor(ctx->vanishing_paths,uniform_prev->depthtest,uniform_prev->depthmask,
                                 uniform_prev->decal,uniform_prev->preview,upper)))
            REPLAY_GL(ctx->gl->Uniform1f(p->decal_slope,slope));
    }
    if((!RGDS_P2_EFFECTIVE_STATE||p->prim>=0)&&(!uniform_prev||memcmp(b->cc.prim,uniform_prev->cc.prim,4)))REPLAY_GL(rgds_uniform_cc_color(ctx->gl,p,p->prim,b->cc.prim));
    if((!RGDS_P2_EFFECTIVE_STATE||p->env>=0)&&(!uniform_prev||memcmp(b->cc.env,uniform_prev->cc.env,4)))REPLAY_GL(rgds_uniform_cc_color(ctx->gl,p,p->env,b->cc.env));
    if(!RGDS_P2_EFFECTIVE_STATE||p->fog>=0){
        if(!uniform_prev||!rgds_effective_fog_equal(p,b->cc.fog,uniform_prev->cc.fog,ctx->raw_registers))
            REPLAY_GL(rgds_uniform_fog_color(ctx->gl,p,b->cc.fog));
        else if(p->fog>=0&&memcmp(b->cc.fog,uniform_prev->cc.fog,4))
            ctx->stats->work.quantized_fog_uniform_skips++;
    }
    if((!RGDS_P2_EFFECTIVE_STATE||p->lod>=0)&&(!uniform_prev||b->cc.lod_frac!=uniform_prev->cc.lod_frac))REPLAY_GL(rgds_uniform_cc_scalar(ctx->gl,p,p->lod,b->cc.lod_frac));
    if((!RGDS_P2_EFFECTIVE_STATE||p->plod>=0)&&(!uniform_prev||b->cc.prim_lod_frac!=uniform_prev->cc.prim_lod_frac))REPLAY_GL(rgds_uniform_cc_scalar(ctx->gl,p,p->plod,b->cc.prim_lod_frac));
    if(p->alpha_ref>=0){
        if(!uniform_prev||!rgds_effective_ref_equal(p,b->cc.alpha_ref,uniform_prev->cc.alpha_ref,ctx->raw_registers))
            REPLAY_GL(ctx->gl->Uniform1f(p->alpha_ref,rgds_alpha_cutoff(p->flags,b->cc.alpha_ref)));
        else if(b->cc.alpha_ref!=uniform_prev->cc.alpha_ref)
            ctx->stats->work.quantized_alpha_uniform_skips++;
    }
    if(p->blend_weight>=0&&(!uniform_prev||b->cc.fog[3]!=uniform_prev->cc.fog[3]))
        REPLAY_GL(ctx->gl->Uniform1f(p->blend_weight,rgds_blend_weight(p->flags,b->cc.fog[3])));
    if((!RGDS_P2_EFFECTIVE_STATE||p->filter0>=0)&&(!uniform_prev||b->tex[0].filter!=uniform_prev->tex[0].filter))REPLAY_GL(ctx->gl->Uniform1i(p->filter0,b->tex[0].filter));
    if((!RGDS_P2_EFFECTIVE_STATE||p->filter1>=0)&&(!uniform_prev||b->tex[1].filter!=uniform_prev->tex[1].filter))REPLAY_GL(ctx->gl->Uniform1i(p->filter1,b->tex[1].filter));
    if((!RGDS_P2_EFFECTIVE_STATE||p->blend>=0)&&(!uniform_prev||b->blend!=uniform_prev->blend))REPLAY_GL(ctx->gl->Uniform1i(p->blend,b->blend));
    if(p->dither>=0&&(!uniform_prev||b->dither_mode!=uniform_prev->dither_mode))
        REPLAY_GL(ctx->gl->Uniform1i(p->dither,rgds_dither_uniform(b->dither_mode,ctx->dither_epoch,ctx->dither_disabled)));
    /* Compare actual per-unit bindings instead of the last shader's
     * logical descriptors. A sampler that is inactive for one batch
     * leaves the binding intact. Texture names and sampler objects can
     * change independently. Keep first use of each unit fully explicit. */
    for(unsigned u=0;u<2;u++)if(b->tex[u].id){
        const struct Tex *now=&b->tex[u];
        int old_need=!prev||!replay_same_wrap(now,&prev->tex[u]);
        if(!RGDS_P2_SCOPED_REPLAY){
            if(old_need){replay_tex(ctx,u,now);ctx->stats->replay_batch_state_calls+=3;}
        }else{
            const struct Tex *last=scope->tex[u];
            if(!last||now->id!=last->id){
                bind_scoped(ctx,scope,u,now->id);
            }else if(old_need)ctx->stats->replay_texture_bind_skips++;
            if(!last||rgds_texture_wrap(now->cms)!=rgds_texture_wrap(last->cms)||rgds_texture_wrap(now->cmt)!=rgds_texture_wrap(last->cmt)){
                REPLAY_GL(bind_sampler(ctx,u,now->cms,now->cmt));
            }else if(old_need)ctx->stats->replay_sampler_bind_skips++;
            scope->tex[u]=now;
        }
    }
    if(!prev||memcmp(b->vp,prev->vp,sizeof b->vp))REPLAY_GL(replay_rect(ctx,b->vp,upper,0));
    if(!prev||b->sc_on!=prev->sc_on)REPLAY_GL(enable(ctx,GL_SCISSOR_TEST,b->sc_on));
    if(b->sc_on&&(!prev||!prev->sc_on||memcmp(b->sc,prev->sc,sizeof b->sc)))REPLAY_GL(replay_rect(ctx,b->sc,upper,1));
    int test=replay_depth_test(b,mode),prev_test=prev?replay_depth_test(prev,mode):0;
    if(!prev||(test||b->depthmask)!=(prev_test||prev->depthmask))REPLAY_GL(enable(ctx,GL_DEPTH_TEST,test||b->depthmask));
    if(!prev||test!=prev_test)REPLAY_GL(ctx->gl->DepthFunc(test?GL_LEQUAL:GL_ALWAYS));
    if(!prev||b->depthmask!=prev->depthmask)REPLAY_GL(ctx->gl->DepthMask(b->depthmask));
    int offset=!RGDS_P195_DECAL_COMPARE_ENABLED&&rgds_decal_offset_active(b->depthtest,b->depthmask,b->decal);
    if(!prev||offset!=(!RGDS_P195_DECAL_COMPARE_ENABLED&&rgds_decal_offset_active(prev->depthtest,prev->depthmask,prev->decal)))
        REPLAY_GL(enable(ctx,GL_POLYGON_OFFSET_FILL,offset));
    /* The selected option is immutable across the three poses. Restore
     * the old factor on a non-decal/depth-writing draw or preview target.
     * Disabled replay has exactly the original state-call count. */
    if(!prev||ctx->vanishing_paths){
        float factor=rgds_decal_factor(ctx->vanishing_paths,b->depthtest,b->depthmask,b->decal,b->preview,upper);
        if(!prev||factor!=rgds_decal_factor(ctx->vanishing_paths,prev->depthtest,prev->depthmask,
                                      prev->decal,prev->preview,upper))
            REPLAY_GL(ctx->gl->PolygonOffset(factor,-1.0f));
    }
    if(!prev||b->blend!=prev->blend)REPLAY_GL(enable(ctx,GL_BLEND,b->blend));
    if(!prev||((p->flags^prev->program->flags)&RGDS_SHADER_OPT_KEEP_COLOR))REPLAY_GL(rgds_blend_factors(ctx->gl,p->flags));
}
#undef REPLAY_GL
