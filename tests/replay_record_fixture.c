#include "rgds_replay_record.h"
#include "rgds_alpha_proof.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

static unsigned errors,vao_gen,vbo_gen,vao_bind,buffer_bind,attrib_enable,attrib_ptr,uploads,vao_del,vbo_del;
static const void *uploaded;
static size_t upload_bytes;
static int fail(const char *message,...){assert(message);errors++;return 0;}
static void gen_vao(GLsizei n,GLuint *p){assert(n==1);*p=11;vao_gen++;}
static void gen_vbo(GLsizei n,GLuint *p){assert(n==1);*p=12;vbo_gen++;}
static void bind_vao(GLuint id){assert(id==11);vao_bind++;}
static void bind_vbo(GLenum type,GLuint id){assert(type==GL_ARRAY_BUFFER&&id==12);buffer_bind++;}
static void enable_attrib(GLuint i){assert(i==attrib_enable%5);attrib_enable++;}
static void attrib(GLuint i,GLint n,GLenum type,GLboolean normalized,GLsizei stride,const void *offset){
    assert(i==attrib_ptr%5&&n==4&&type==GL_FLOAT&&!normalized&&stride==80);
    assert((uintptr_t)offset==i*16u);attrib_ptr++;
}
static void buffer(GLenum target,GLsizeiptr bytes,const void *p,GLenum usage){
    assert(target==GL_ARRAY_BUFFER&&usage==GL_STREAM_DRAW&&p&&bytes>0);
    uploaded=p;upload_bytes=(size_t)bytes;uploads++;
}
static void del_vao(GLsizei n,const GLuint *p){assert(n==1&&*p==11);vao_del++;}
static void del_vbo(GLsizei n,const GLuint *p){assert(n==1&&*p==12);vbo_del++;}
static int append(struct RgdsReplayRecord *r,struct ReplayBatch b,const float *v,const float *alt,
                  int raw,struct RgdsRenderStats *stats){
    return rgds_record_prepare_vertices(r,3,fail)&&
        rgds_record_append(r,&b,v,alt,3,0,raw,stats,fail);
}
int main(void){
    struct RgdsReplayRecord r={0};
    r.census_enabled=1;
    struct RgdsRenderStats stats={0};
    struct ShaderProgram program={.flags=RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD,
        .sampler_loc={0,1},.prim=0,.env=0,.fog=0,.lod=0,.plod=0,.blend_weight=-1,.alpha_ref=0};
    struct ReplayBatch b={.program=&program,.depthtest=1,.depthmask=1,.sc_on=1,
        .vp={0,0,320,240},.sc={0,0,320,240}};
    b.tex[0]=(struct Tex){.id=51,.w=4,.h=4,.cms=1};
    b.tex[1]=b.tex[0];b.tex_slot[0]=b.tex_slot[1]=7;
    float v[39],alt[24];
    for(unsigned i=0;i<39;i++)v[i]=(float)(i+1);
    for(unsigned i=0;i<24;i++)alt[i]=(float)(100+i);
    /* Identical raw UVs; stereo field must never enter the upload. */
    for(unsigned i=0;i<3;i++){v[i*13+6]=v[i*13+4];v[i*13+7]=v[i*13+5];v[i*13+12]=999;}
    assert(!rgds_record_prepare_vertices(&r,3,fail));
    rgds_record_begin(&r,1);
    assert(!rgds_record_prepare_vertices(&r,0,fail));
    assert(!rgds_record_prepare_vertices(&r,REC_VERTEX_LIMIT+2u,fail));
    assert(append(&r,b,v,alt,0,&stats));
    assert(r.nv==3&&r.nb==1&&r.cv==256&&r.cb==256&&r.vanishing_paths);
    for(unsigned i=0;i<3;i++){
        assert(!memcmp(r.vertices[i].v,v+i*13,12*sizeof(float)));
        assert(!memcmp(r.vertices[i].alt,alt+i*8,8*sizeof(float)));
    }
    assert(append(&r,b,v,alt,0,&stats));
    assert(r.nv==6&&r.nb==1&&r.batches[0].count==6&&stats.replay_merged_batches==1);
    assert(stats.work.dual_record_batches==2&&stats.work.same_uv_batches==2);
    /* A descriptor-limit failure is deterministic and needs only the
     * bounded descriptor array. It must not count an unaccepted alpha batch. */
    struct RgdsReplayRecord rejected={0};
    struct RgdsRenderStats rejected_stats={0};
    rejected.recording=1;
    rejected.nb=rejected.cb=REC_BATCH_LIMIT;
    rejected.batches=calloc(REC_BATCH_LIMIT,sizeof *rejected.batches);
    assert(rejected.batches);
    assert(rgds_alpha_pass_proof(b.program->key,b.program->flags,&b.cc,b.depthtest,0)!=RGDS_ALPHA_PASS_EXCLUDED);
    assert(rgds_record_prepare_vertices(&rejected,3,fail));
    assert(!rgds_record_append(&rejected,&b,v,alt,3,0,0,&rejected_stats,fail));
    assert(rejected.nb==REC_BATCH_LIMIT&&rejected.nv==0);
    assert(!rejected_stats.work.alpha_pass_examined&&!rejected_stats.work.alpha_pass_candidates&&
           !rejected_stats.work.alpha_pass_candidate_triangles);
    assert(!rejected_stats.replay_input_batches);
    free(rejected.batches);free(rejected.vertices);
    /* Same slot but different generation can never merge. */
    b.tex[0].id=b.tex[1].id=52;
    assert(append(&r,b,v,alt,0,&stats)&&r.nb==2);
    rgds_record_logo_mark(&r,0);
    assert(append(&r,b,v,alt,0,&stats)&&r.nb==3&&r.logo_first==9);
    rgds_record_logo_mark(&r,1);
    assert(append(&r,b,v,alt,0,&stats)&&r.nb==4&&r.logo_end==12);
    r.target=1;
    assert(append(&r,b,v,alt,0,&stats)&&r.nb==5&&r.preview_batches==1);
    r.target=0;
    b.sc[2]=0;
    assert(append(&r,b,v,alt,0,&stats)&&r.nb==6);
    assert(r.batches[5].skip_reason==SKIP_EMPTY_SCISSOR);
    assert(r.batches[1].first==6&&r.batches[2].first==9&&r.batches[3].first==12);
    const struct rgds_gl_dispatch gl={.GenVertexArrays=gen_vao,.GenBuffers=gen_vbo,
        .BindVertexArray=bind_vao,.BindBuffer=bind_vbo,.EnableVertexAttribArray=enable_attrib,
        .VertexAttribPointer=attrib,.BufferData=buffer,.DeleteVertexArrays=del_vao,.DeleteBuffers=del_vbo};
    size_t used=r.nv*sizeof *r.vertices;
    rgds_record_upload(&r,&gl,&stats);
    assert(!r.recording&&!r.sealed&&uploaded==r.vertices&&upload_bytes==used&&attrib_ptr==5);
    rgds_record_publish_sealed(&r,&stats);
    assert(r.sealed&&stats.replay_records==1&&stats.replay_upload_bytes==used);
    const struct RgdsBatchCensus *c=&r.census_total;
    assert(c->records==1&&c->target_runs==3&&c->program_runs==3);
    assert(c->input[RGDS_BATCH_UV_EQUAL].batches[0]==7&&c->input[RGDS_BATCH_UV_EQUAL].triangles[0]==7);
    assert(c->sealed.batches[0]==5&&c->sealed.batches[1]==1&&c->sealed.triangles[1]==2);
    assert(c->descriptor_bytes==6*sizeof(struct ReplayBatch)&&c->vertex_bytes==used);
    assert(!rgds_record_prepare_vertices(&r,3,fail));
    struct ReplayVertex *vertices=r.vertices;
    struct ReplayBatch *batches=r.batches;
    rgds_record_reset(&r);
    assert(!r.sealed&&!r.nv&&!r.nb&&!r.preview_batches&&!r.logo_done&&r.vertices==vertices&&r.batches==batches);
    rgds_record_begin(&r,0);
    b.sc[2]=320;
    assert(append(&r,b,v,alt,1,&stats));
    rgds_record_upload(&r,&gl,&stats);rgds_record_publish_sealed(&r,&stats);
    assert(vao_gen==1&&vbo_gen==1&&vao_bind==1&&buffer_bind==2&&attrib_enable==5&&uploads==2);
    assert(stats.replay_layout_setups==1&&stats.replay_records==2&&stats.replay_upload_bytes==used+240);
    assert(c->records==2&&c->target_runs==4&&c->program_runs==4&&c->vertex_bytes==used+240);
    for(unsigned u=0;u<2;u++){
        assert(c->sampler_batches[u][RGDS_SAMPLER_POINT]==7&&c->sampler_triangles[u][RGDS_SAMPLER_POINT]==8);
        assert(!c->sampler_batches[u][RGDS_SAMPLER_TRIANGULAR]&&!c->sampler_batches[u][RGDS_SAMPLER_STRIP_X]&&
               !c->sampler_batches[u][RGDS_SAMPLER_STRIP_Y]);
    }
    /* Classify two distinct input paths, then abort: neither becomes
     * part of the published distribution. */
    rgds_record_reset(&r);rgds_record_begin(&r,0);
    b.tex[1].id=99;
    assert(append(&r,b,v,alt,0,&stats));
    assert(r.census_pending.input[RGDS_BATCH_INELIGIBLE].batches[0]==1);
    b.tex[1]=b.tex[0];v[6]=v[4]+1;
    assert(append(&r,b,v,alt,0,&stats));
    assert(r.census_pending.input[RGDS_BATCH_UV_MISMATCH].batches[0]==1);
    rgds_record_reset(&r);
    assert(c->records==2&&c->input[RGDS_BATCH_UV_EQUAL].batches[0]==8&&
           !c->input[RGDS_BATCH_INELIGIBLE].batches[0]&&!c->input[RGDS_BATCH_UV_MISMATCH].batches[0]);
    rgds_record_begin(&r,0);r.census_enabled=0;
    assert(append(&r,b,v,alt,0,&stats));
    assert(!r.census_pending.input[RGDS_BATCH_UV_MISMATCH].batches[0]);
    assert(c->records==2);rgds_record_reset(&r);
    const unsigned sizes[]={1,2,3,8,9,32,33,128,129,341,342,87381};
    const unsigned bins[]={0,1,2,2,3,3,4,4,5,5,6,6};
    struct RgdsBatchDistribution distribution={0};
    for(unsigned i=0;i<sizeof sizes/sizeof sizes[0];i++){
        assert(rgds_batch_bin(sizes[i])==bins[i]);rgds_batch_note(&distribution,sizes[i]);
    }
    assert(rgds_batch_total(distribution.batches)==12&&distribution.triangles[6]==87723);
    rgds_record_destroy(&r,&gl);
    assert(!r.vertices&&!r.batches&&!r.vao&&!r.vbo&&!r.cv&&!r.cb&&vao_del==1&&vbo_del==1&&errors==5);
    /* Effective sampler census uses sealed post-selection descriptors:
     * point, triangular and both strip axes per live sampler only. */
    struct RgdsReplayRecord q={0};
    struct RgdsRenderStats qstats={0};
    q.census_enabled=1;
    struct ShaderProgram live=program;
    struct ShaderProgram one=program;
    one.sampler_loc[1]=-1;
    float v6[78],alt6[48];
    for(unsigned i=0;i<78;i++)v6[i]=(float)(i+1);
    for(unsigned i=0;i<48;i++)alt6[i]=(float)(200+i);
    struct ReplayBatch x={.program=&live,.depthtest=1,.depthmask=1,
        .vp={0,0,320,240},.tex[0]={.id=61,.w=4,.h=4,.filter=0},
        .tex[1]={.id=62,.w=4,.h=4,.filter=1},.tex_slot[0]=1,.tex_slot[1]=2};
    rgds_record_begin(&q,0);
    assert(rgds_record_prepare_vertices(&q,3,fail)&&rgds_record_append(&q,&x,v,alt,3,0,0,&qstats,fail));
    x.tex[0].filter=RGDS_SAMPLER_STRIP_X;x.tex[1].filter=RGDS_SAMPLER_STRIP_Y;
    assert(rgds_record_prepare_vertices(&q,6,fail)&&rgds_record_append(&q,&x,v6,alt6,6,0,0,&qstats,fail));
    x.program=&one;x.tex[0].filter=RGDS_SAMPLER_TRIANGULAR;x.tex[1].filter=RGDS_SAMPLER_STRIP_Y;
    assert(rgds_record_prepare_vertices(&q,3,fail)&&rgds_record_append(&q,&x,v,alt,3,0,0,&qstats,fail));
    rgds_record_upload(&q,&gl,&qstats);
    assert(!q.census_total.records&&!q.census_total.sampler_batches[0][RGDS_SAMPLER_POINT]);
    rgds_record_publish_sealed(&q,&qstats);
    const struct RgdsBatchCensus *qc=&q.census_total;
    assert(qc->records==1);
    assert(qc->sampler_batches[0][RGDS_SAMPLER_POINT]==1&&qc->sampler_triangles[0][RGDS_SAMPLER_POINT]==1);
    assert(qc->sampler_batches[0][RGDS_SAMPLER_TRIANGULAR]==1&&qc->sampler_triangles[0][RGDS_SAMPLER_TRIANGULAR]==1);
    assert(qc->sampler_batches[0][RGDS_SAMPLER_STRIP_X]==1&&qc->sampler_triangles[0][RGDS_SAMPLER_STRIP_X]==2);
    assert(!qc->sampler_batches[0][RGDS_SAMPLER_STRIP_Y]);
    assert(!qc->sampler_batches[1][RGDS_SAMPLER_POINT]&&!qc->sampler_batches[1][RGDS_SAMPLER_STRIP_X]);
    assert(qc->sampler_batches[1][RGDS_SAMPLER_TRIANGULAR]==1&&qc->sampler_triangles[1][RGDS_SAMPLER_TRIANGULAR]==1);
    assert(qc->sampler_batches[1][RGDS_SAMPLER_STRIP_Y]==1&&qc->sampler_triangles[1][RGDS_SAMPLER_STRIP_Y]==2);
    rgds_record_reset(&q);rgds_record_begin(&q,0);
    x.program=&live;x.tex[0].filter=RGDS_SAMPLER_POINT;x.tex[1].filter=RGDS_SAMPLER_POINT;
    assert(rgds_record_prepare_vertices(&q,3,fail)&&rgds_record_append(&q,&x,v,alt,3,0,0,&qstats,fail));
    rgds_record_reset(&q);
    assert(qc->records==1&&qc->sampler_batches[0][RGDS_SAMPLER_POINT]==1&&
           qc->sampler_batches[0][RGDS_SAMPLER_TRIANGULAR]==1&&
           qc->sampler_batches[1][RGDS_SAMPLER_TRIANGULAR]==1);
    rgds_record_destroy(&q,&gl);
    puts("PASS: immutable replay vertices, ordered coalescing, generation/logo/preview boundaries, seal and buffer lifetime");
    return 0;
}
