#include "rgds_replay_record.h"
#include "rgds_alpha_proof.h"
#include <stdio.h>
#include <stdlib.h>

void rgds_record_reset(struct RgdsReplayRecord *r){
    r->nv=r->nb=0;r->recording=r->sealed=r->target=r->preview_batches=0;
    r->logo_open=r->logo_done=0;r->logo_first=r->logo_end=0;
}
void rgds_record_begin(struct RgdsReplayRecord *r,int vanishing_paths){
    r->vanishing_paths=vanishing_paths;r->recording=1;
    if(r->census_enabled)r->census_pending=(struct RgdsBatchCensus){0};
}
static int reserve_record(void **p,size_t *cap,size_t n,size_t limit,size_t stride,int (*fail)(const char *,...)){
    if(n>limit)return fail("replay record capacity");
    if(n<=*cap)return 1;
    size_t k=*cap?*cap:256;
    while(k<n)k*=2;
    if(k>limit)k=limit;
    void *q=realloc(*p,k*stride);
    if(!q)return fail("replay allocation");
    *p=q;*cap=k;return 1;
}
/* Only contiguous triangle lists with identical effective state can
 * share a draw. No material sort, no movement across target boundaries
 * or texture generations; shader has no draw/vertex ID dependency. */
static int batch_tex_equal(const struct Tex *a,const struct Tex *b){
    return a->id==b->id&&a->w==b->w&&a->h==b->h&&a->filter==b->filter&&a->cms==b->cms&&a->cmt==b->cmt;
}
static int cc_registers_equal(const struct ReplayBatch *a,const struct ReplayBatch *b,int raw_registers){
    const struct ShaderProgram *p=a->program;
    return ((RGDS_P2_EFFECTIVE_STATE&&p->prim<0)||!memcmp(a->cc.prim,b->cc.prim,4))&&
        ((RGDS_P2_EFFECTIVE_STATE&&p->env<0)||!memcmp(a->cc.env,b->cc.env,4))&&
        ((RGDS_P2_EFFECTIVE_STATE&&p->fog<0)||rgds_effective_fog_equal(p,a->cc.fog,b->cc.fog,raw_registers))&&
        ((RGDS_P2_EFFECTIVE_STATE&&p->lod<0)||a->cc.lod_frac==b->cc.lod_frac)&&
        ((RGDS_P2_EFFECTIVE_STATE&&p->plod<0)||a->cc.prim_lod_frac==b->cc.prim_lod_frac)&&
        (p->blend_weight<0||a->cc.fog[3]==b->cc.fog[3])&&
        (p->alpha_ref<0||rgds_effective_ref_equal(p,a->cc.alpha_ref,b->cc.alpha_ref,raw_registers));
}
/* No homogeneous-clip, occlusion or viewport-area guesses. Only an
 * enabled, empty scissor or one wholly beyond a target edge. All
 * supported upper targets scale canonical edges monotonically and
 * map 0/W/H exactly; equal edges stay equal. Bound inputs so the
 * existing signed scaled_edge conversion cannot overflow. Preview
 * and diagnostic records remain entirely outside this optimization. */
static int empty_record_scissor(const struct ReplayBatch *b){
    if(!b->sc_on)return 0;
    const int *r=b->sc;
    if(r[0]<-32768||r[0]>32768||r[1]<-32768||r[1]>32768||
       r[2]<0||r[2]>32768||r[3]<0||r[3]>32768)return 0;
    return !r[2]||!r[3]||r[0]>=RGDS_W||r[1]>=RGDS_H||
        (int64_t)r[0]+r[2]<=0||(int64_t)r[1]+r[3]<=0;
}
/* Existing R.5 counters retain the same eligibility and proof. Only
 * the pure decision moved; no shader variant is installed here. */
static void census_alpha_pass(const struct ReplayBatch *b,struct RgdsRenderStats *stats){
    enum RgdsAlphaPassProof proof=rgds_alpha_pass_proof(b->program->key,b->program->flags,
        &b->cc,b->depthtest,b->preview);
    if(proof==RGDS_ALPHA_PASS_EXCLUDED)return;
    struct RgdsWorkStats *w=&stats->work;
    w->alpha_pass_examined++;
    if(proof!=RGDS_ALPHA_PASS_PROVEN)return;
    w->alpha_pass_candidates++;
    w->alpha_pass_candidate_triangles+=b->count/3u;
}
static unsigned batch_skip_reason(const struct ReplayBatch *b){
    if(b->preview)return 0;
    if(RGDS_P2_ELIDE_EMPTY_SCISSOR&&empty_record_scissor(b))return SKIP_EMPTY_SCISSOR;
    if(RGDS_P2_ELIDE_CONST_ALPHA&&rgds_alpha_proven_reject(b->program->key,b->program->flags,&b->cc))return SKIP_CONST_ALPHA;
    return 0;
}
static int batch_equal(const struct ReplayBatch *a,const struct ReplayBatch *b,int raw_registers){
    return a->program==b->program&&a->preview==b->preview&&a->skip_reason==b->skip_reason&&a->dither_mode==b->dither_mode&&
        a->first+a->count==b->first&&
        cc_registers_equal(a,b,raw_registers)&&
        batch_tex_equal(&a->tex[0],&b->tex[0])&&batch_tex_equal(&a->tex[1],&b->tex[1])&&
        a->tex_slot[0]==b->tex_slot[0]&&a->tex_slot[1]==b->tex_slot[1]&&
        !memcmp(a->vp,b->vp,sizeof a->vp)&&a->sc_on==b->sc_on&&
        (!a->sc_on||!memcmp(a->sc,b->sc,sizeof a->sc))&&
        a->blend==b->blend&&a->depthtest==b->depthtest&&a->depthmask==b->depthmask&&a->decal==b->decal;
}

int rgds_record_prepare_vertices(struct RgdsReplayRecord *r,size_t n,int (*fail)(const char *,...)){
    if(!r->recording||!n||n%3||n>REC_VERTEX_LIMIT-r->nv)
        return fail("invalid donor replay batch");
    return reserve_record((void**)&r->vertices,&r->cv,r->nv+n,REC_VERTEX_LIMIT,sizeof *r->vertices,fail);
}
/* Only the real console-logo DL marks this one diagnostic record. */
void rgds_record_logo_mark(struct RgdsReplayRecord *r,int end){
    if(!r->recording)return;
    if(!end){r->logo_first=r->nv;r->logo_open=1;r->logo_done=0;}
    else if(r->logo_open){r->logo_end=r->nv;r->logo_open=0;r->logo_done=1;
        fprintf(stderr,"[native-logo] model vertices=%zu triangles=%zu\n",
            r->logo_end-r->logo_first,(r->logo_end-r->logo_first)/3);}
}

int rgds_record_append(struct RgdsReplayRecord *r,struct ReplayBatch *b,
                       const float *v,const float *alt,size_t n,int preview_pending,
                       int raw_registers,struct RgdsRenderStats *stats,int (*fail)(const char *,...)){
    /* The owner reserves vertices before resolving shader variants and
     * pinning texture generations, preserving failure/side-effect order. */
    if(!r->recording||!b||!b->program||!v||!alt||!n||n%3||r->nv>r->cv||n>r->cv-r->nv)
        return fail("invalid prepared replay batch");
    b->first=(unsigned)r->nv;b->count=(unsigned)n;b->preview=r->target;
    b->skip_reason=batch_skip_reason(b);
    int logo_boundary=(r->logo_open&&r->nv==r->logo_first)||(r->logo_done&&r->nv==r->logo_end);
    if(r->nb&&!logo_boundary&&batch_equal(&r->batches[r->nb-1],b,raw_registers)){
        struct ReplayBatch *last=&r->batches[r->nb-1];
        /* Count only merges enabled by a changed live quantized
         * register; dead-register merges already existed. */
        if(RGDS_P2_EFFECTIVE_STATE&&!raw_registers&&
           ((b->program->fog>=0&&memcmp(last->cc.fog,b->cc.fog,4))||
            (b->program->alpha_ref>=0&&last->cc.alpha_ref!=b->cc.alpha_ref)))
            stats->work.quantized_register_merges++;
        last->count+=b->count;
        stats->replay_merged_batches++;
    }else{
        if(!reserve_record((void**)&r->batches,&r->cb,r->nb+1,REC_BATCH_LIMIT,sizeof *r->batches,fail))return 0;
        r->batches[r->nb++]=*b;
    }
    /* Count only accepted input batches. In particular, a failed descriptor
     * reservation must not publish alpha work for a batch absent from record. */
    if(!b->skip_reason&&!r->logo_open&&!r->logo_done&&!preview_pending)census_alpha_pass(b,stats);
    stats->replay_input_batches++;
    if(b->preview)r->preview_batches++;
    /* Input-batch opportunity census. Equal generation alone is NOT
     * proof: two RDP tiles can have different wraps, filtering or UVs.
     * Only compare the coordinates during the existing copy loop for
     * the rare same-generation/same-sampler candidate. Raw UV bits are
     * a necessary condition, not a claim of equal GPU sampling cost. */
    int dual=b->program->sampler_loc[0]>=0&&b->program->sampler_loc[1]>=0;
    int generation=dual&&b->tex[0].id&&b->tex[0].id==b->tex[1].id;
    int sampler=generation&&b->tex[0].filter==b->tex[1].filter&&
        rgds_texture_wrap(b->tex[0].cms)==rgds_texture_wrap(b->tex[1].cms)&&rgds_texture_wrap(b->tex[0].cmt)==rgds_texture_wrap(b->tex[1].cmt);
    int same_uv=rgds_pack_vertices(r->vertices+r->nv,v,alt,n,sampler);
    if(r->census_enabled)rgds_batch_note(&r->census_pending.input[!sampler?RGDS_BATCH_INELIGIBLE:
        same_uv?RGDS_BATCH_UV_EQUAL:RGDS_BATCH_UV_MISMATCH],(unsigned)(n/3));
    if(dual){
        struct RgdsWorkStats *w=&stats->work;
        w->dual_record_batches++;w->dual_record_triangles+=n/3;
        if(generation){w->same_generation_batches++;w->same_generation_triangles+=n/3;}
        if(sampler){w->same_sampler_batches++;w->same_sampler_triangles+=n/3;}
        if(same_uv){w->same_uv_batches++;w->same_uv_triangles+=n/3;}
    }
    r->nv+=n;return 1;
}

void rgds_record_upload(struct RgdsReplayRecord *r,const struct rgds_gl_dispatch *gl,
                        struct RgdsRenderStats *stats){
    /* Vertex attrib pointers are VAO state and reference the buffer
     * object, not its current data store. BufferData may replace storage
     * without changing the layout. Set it up only on first use. */
    if(!r->vao){
        gl->GenVertexArrays(1,&r->vao);gl->GenBuffers(1,&r->vbo);
        gl->BindVertexArray(r->vao);gl->BindBuffer(GL_ARRAY_BUFFER,r->vbo);
        for(unsigned i=0;i<5;i++){
            size_t off=i<3?i*4*sizeof(float):offsetof(struct ReplayVertex,alt)+(i-3)*4*sizeof(float);
            gl->EnableVertexAttribArray(i);
            gl->VertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,sizeof(struct ReplayVertex),(void*)(uintptr_t)off);
        }
        stats->replay_layout_setups++;
    }else gl->BindBuffer(GL_ARRAY_BUFFER,r->vbo);
    gl->BufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(r->nv*sizeof *r->vertices),r->vertices,GL_STREAM_DRAW);
    r->recording=0;
}
/* Walk only the immutable sealed descriptors, never the per-pose draw
 * loop. A run is a contiguous program or target sequence, not a GL
 * call, cache miss or measure of shader execution. Aborted records
 * never contribute to the cumulative census. */
static void census_sealed(struct RgdsReplayRecord *r){
    struct RgdsBatchCensus *c=&r->census_pending;
    c->records=1;c->descriptor_bytes=r->nb*sizeof *r->batches;
    c->vertex_bytes=r->nv*sizeof *r->vertices;
    const struct ReplayBatch *prev=NULL;
    for(size_t i=0;i<r->nb;i++){
        const struct ReplayBatch *b=&r->batches[i];
        unsigned triangles=b->count/3;
        rgds_batch_note(&c->sealed,triangles);
        /* The sealed batch descriptor already carries the effective filter
         * chosen after texture selection and sampling-mode specialization.
         * Count each live sampler unit separately. This inventories sealed
         * descriptors, not draws: a record is replayed across poses, some
         * descriptors are elided, and probe programs may differ. Depth-only
         * descriptors already hold their resolved linked variant. */
        for(unsigned unit=0;unit<2;unit++){
            if(b->program->sampler_loc[unit]<0)continue;
            unsigned mode=(unsigned)b->tex[unit].filter;
            if(mode<RGDS_SAMPLER_CLASSES){
                c->sampler_batches[unit][mode]++;
                c->sampler_triangles[unit][mode]+=triangles;
            }
        }
        int target_changed=!prev||prev->preview!=b->preview;
        if(target_changed)c->target_runs++;
        if(target_changed||prev->program!=b->program)c->program_runs++;
        prev=b;
    }
    rgds_batch_census_add(&r->census_total,c);
}
void rgds_record_publish_sealed(struct RgdsReplayRecord *r,struct RgdsRenderStats *stats){
    r->sealed=1;stats->replay_records++;stats->replay_upload_bytes+=r->nv*sizeof *r->vertices;
    if(r->census_enabled)census_sealed(r);
}
void rgds_record_destroy(struct RgdsReplayRecord *r,const struct rgds_gl_dispatch *gl){
    if(r->vao)gl->DeleteVertexArrays(1,&r->vao);
    if(r->vbo)gl->DeleteBuffers(1,&r->vbo);
    free(r->vertices);
    free(r->batches);
    memset(r,0,sizeof *r);
}
