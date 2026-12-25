#define _POSIX_C_SOURCE 200809L
#include "p3_pass_census.h"
#include "rgds_compositor.h"
#include "perf_overlay.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Deterministic mock GL for the real compositor module. It checks the
 * renderer-owned ActiveTexture/mandatory-call contract while observing
 * census counters; no pixels or GPU timings are claimed. */
static unsigned active_unit,bound_tex,draw_fb,program,vao;
static unsigned active_texture_calls,uploads,draw_calls,invalidates_color,
                invalidates_att0,clears,getiv;
static int reject_check,mask_all=1,overlay_enabled;
static unsigned last_upload_rows;
static GLuint last_images[16];
static int fail(const char *message,...){assert(message);reject_check++;return 0;}
static int check(const char *where){assert(where);return reject_check?0:1;}
static void activate(GLenum u){assert(u==GL_TEXTURE0);active_unit=1;active_texture_calls++;}
static void bind_tex(GLenum t,GLuint id){assert(t==GL_TEXTURE_2D&&id);bound_tex=id;}
static void subimage(GLenum t,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,
                     GLenum fmt,GLenum type,const void *p){
    assert(t==GL_TEXTURE_2D&&!level&&!x&&y>=0&&w==RGDS_W&&h>0&&y+h<=RGDS_H);
    assert(fmt==GL_RGBA&&type==GL_UNSIGNED_BYTE&&p);
    (void)active_unit;uploads++;last_upload_rows=(unsigned)h;
}
static void fbo(GLenum t,GLuint id){assert(t==GL_FRAMEBUFFER);draw_fb=id;}
static void disable(GLenum e){assert(e==GL_DEPTH_TEST||e==GL_SCISSOR_TEST||e==GL_BLEND||e==GL_POLYGON_OFFSET_FILL);}
static void viewport(GLint x,GLint y,GLsizei w,GLsizei h){assert(x>=0&&y>=0&&w>0&&h>0);}
static void clear_color(GLfloat r,GLfloat g,GLfloat b,GLfloat a){assert(!r&&!g&&!b&&a==1);}
static void getiv_call(GLenum e,GLint *v){assert(e==GL_COLOR_WRITEMASK);for(unsigned i=0;i<4;i++)v[i]=i==3?mask_all:1;getiv++;}
static void invalidate(GLenum t,GLsizei n,const GLenum *v){
    assert(t==GL_FRAMEBUFFER&&n==1);
    if(*v==GL_COLOR)invalidates_color++;else{assert(*v==GL_COLOR_ATTACHMENT0);invalidates_att0++;}
}
static void clear_call(GLbitfield b){assert(b==GL_COLOR_BUFFER_BIT);clears++;}
static void use_prog(GLuint id){assert(id==30||id==31);program=id;}
static void vao_call(GLuint id){assert(id==32);vao=id;}
static void bind_sampler(GLuint u,GLuint id){assert(!u&&!id);}
static void uniform_i(GLint loc,GLint v){assert(loc>=0);(void)v;}
static void uniform_f(GLint loc,GLfloat v){assert(loc>=0);(void)v;}
static void draw_arrays(GLenum mode,GLint first,GLsizei n){
    assert(mode==GL_TRIANGLES&&!first&&n==3);
    if(draw_calls<sizeof last_images/sizeof last_images[0])last_images[draw_calls]=bound_tex;
    draw_calls++;
}
int rgds_perf_overlay_compose(const struct rgds_gl_dispatch *gl,int h,int x,int y,int w,int height,GLint loc){
    (void)gl;(void)h;(void)x;(void)y;(void)w;(void)height;(void)loc;
    return overlay_enabled;
}

static void assert_u64(uint64_t got,uint64_t want,const char *what){
    if(got!=want){
        fprintf(stderr,"FAIL p3 pass census %s: got %llu want %llu\n",what,
            (unsigned long long)got,(unsigned long long)want);
        abort();
    }
}

static void test_off_is_noop(void){
    unsetenv("RGDS_P3_PASS_CENSUS");
    unsetenv("RGDS_P3_PASS_CENSUS_OUT");
    assert(rgds_p3_pass_census_init()==0);
    assert(!rgds_p3_pass_census_enabled());
    assert(!rgds_p3_pass_census_enabled());
    struct RgdsP3PassCensus out;
    assert(!rgds_p3_pass_census_snapshot(&out));
    /* Every hook must be inert when disabled. */
    rgds_p3_pass_census_note_pose(1,0);
    rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_POSE_1,1,0,RGDS_P3_TGT_UPPER,1024,768,0);
    rgds_p3_pass_census_note_bind(0x8D40u,0);
    rgds_p3_pass_census_note_clear(1);
    rgds_p3_pass_census_note_draw(1,2,10,1);
    rgds_p3_pass_census_note_elide(1,1);
    rgds_p3_pass_census_note_decal_request();
    rgds_p3_pass_census_note_decal_enter(1,2,20,40,1024,768);
    rgds_p3_pass_census_note_decal_exit();
    rgds_p3_pass_census_note_depth_discard(1024,768);
    rgds_p3_pass_census_note_lazy(RGDS_P3_LAZY_DEFERRED);
    rgds_p3_pass_census_note_record_sealed(3,9);
    rgds_p3_pass_census_note_compose_begin(RGDS_P3_COMPOSE_STACKED,1024,1536);
    rgds_p3_pass_census_note_compose_clear(0,1,1024,1536);
    rgds_p3_pass_census_note_compose_layer(1,1024,768);
    rgds_p3_pass_census_note_compose_overlay(1024,768);
    rgds_p3_pass_census_note_compose_end();
    rgds_p3_pass_census_note_pass_end();
    rgds_p3_pass_census_note_bottom_upload(4,0,0);
    rgds_p3_pass_census_note_read(4);
    rgds_p3_pass_census_note_preview_capture(4);
    rgds_p3_pass_census_note_frame_finished();
    assert(!rgds_p3_pass_census_snapshot(&out));
}

static void test_deterministic_pass_order(const char *dir){
    char summary[1024],jsonl[1024],out[1024];
    snprintf(summary,sizeof summary,"%s/pass_census_summary.json",dir);
    snprintf(jsonl,sizeof jsonl,"%s/pass_census_passes.jsonl",dir);
    snprintf(out,sizeof out,"%s/pass_census_shutdown.json",dir);
    setenv("RGDS_P3_PASS_CENSUS","1",1);
    setenv("RGDS_P3_PASS_CENSUS_OUT",out,1);
    assert(rgds_p3_pass_census_init()==1);
    assert(rgds_p3_pass_census_enabled());

    rgds_p3_pass_census_note_canonical_opened(10,11);
    rgds_p3_pass_census_note_upper_prepared(20,1024,768);
    rgds_p3_pass_census_note_preview_opened(30);
    rgds_p3_pass_census_note_scanout_upper_opened(50,1024,768);
    rgds_p3_pass_census_note_scanout_lower_opened(60,1024,768);

    /* Pose 1: upper pass, clear, DEC alias switch and return, depth discard. */
    rgds_p3_pass_census_note_pose(1,0);
    rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_POSE_1,1,0,RGDS_P3_TGT_UPPER,1024,768,0);
    rgds_p3_pass_census_note_bind(0x8D40u,20);
    rgds_p3_pass_census_note_clear(1);
    rgds_p3_pass_census_note_decal_request();
    rgds_p3_pass_census_note_decal_enter(1,2,20,40,1024,768);
    rgds_p3_pass_census_note_bind(0x8D40u,40);
    rgds_p3_pass_census_note_draw(1,2,2,1);
    rgds_p3_pass_census_note_bind(0x8D40u,40); /* redundant */
    rgds_p3_pass_census_note_decal_exit();
    rgds_p3_pass_census_note_bind(0x8D40u,20);
    rgds_p3_pass_census_note_draw(1,0,4,1);
    rgds_p3_pass_census_note_depth_discard(1024,768);
    rgds_p3_pass_census_note_pass_end();

    /* Pose 2: same upper FBO is already bound -> redundant bind observed. */
    rgds_p3_pass_census_note_pose(2,0);
    rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_POSE_2,2,0,RGDS_P3_TGT_UPPER,1024,768,0);
    rgds_p3_pass_census_note_bind(0x8D40u,20);
    rgds_p3_pass_census_note_clear(1);
    rgds_p3_pass_census_note_elide(2,3);
    rgds_p3_pass_census_note_draw(1,1,3,1);
    rgds_p3_pass_census_note_pass_end();

    /* Pose 3 lazy upper pass; canonical remains deferred. */
    rgds_p3_pass_census_note_pose(3,0);
    rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_POSE_3_UPPER_LAZY,3,0,RGDS_P3_TGT_UPPER,1024,768,1);
    rgds_p3_pass_census_note_bind(0x8D40u,20);
    rgds_p3_pass_census_note_clear(1);
    rgds_p3_pass_census_note_draw(1,0,1,1);
    rgds_p3_pass_census_note_lazy(RGDS_P3_LAZY_DEFERRED);
    rgds_p3_pass_census_note_pass_end();

    /* Hidden 30 Hz canonical pass. */
    rgds_p3_pass_census_note_pose(3,1);
    rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_HIDDEN_CANONICAL,3,1,RGDS_P3_TGT_CANONICAL,320,240,0);
    rgds_p3_pass_census_note_bind(0x8D40u,10);
    rgds_p3_pass_census_note_clear(0);
    rgds_p3_pass_census_note_draw(0,0,2,1);
    rgds_p3_pass_census_note_pass_end();

    /* Equipment preview pass with explicit readback count. */
    rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_PREVIEW,3,0,RGDS_P3_TGT_PREVIEW,320,240,0);
    rgds_p3_pass_census_note_bind(0x8D40u,30);
    rgds_p3_pass_census_note_clear(2);
    rgds_p3_pass_census_note_draw(2,0,2,1);
    rgds_p3_pass_census_note_read(64u*112u*4u);
    rgds_p3_pass_census_note_preview_capture(64u*112u*4u);
    rgds_p3_pass_census_note_pass_end();

    /* Lazy canonical materialized once, then later discarded as unneeded. */
    rgds_p3_pass_census_note_pass_begin(RGDS_P3_PASS_LAZY_CANONICAL,3,0,RGDS_P3_TGT_CANONICAL,320,240,0);
    rgds_p3_pass_census_note_bind(0x8D40u,10);
    rgds_p3_pass_census_note_clear(0);
    rgds_p3_pass_census_note_draw(0,0,3,1);
    rgds_p3_pass_census_note_lazy(RGDS_P3_LAZY_MATERIALIZED);
    rgds_p3_pass_census_note_pass_end();
    rgds_p3_pass_census_note_lazy(RGDS_P3_LAZY_UNNEEDED);

    rgds_p3_pass_census_note_record_sealed(3,9);
    rgds_p3_pass_census_note_frame_finished();

    /* Stacked compose invalidate path (default Plus cobertura total). */
    rgds_p3_pass_census_note_compose_begin(RGDS_P3_COMPOSE_STACKED,1024,1536);
    rgds_p3_pass_census_note_bind(0x8D40u,0);
    rgds_p3_pass_census_note_compose_clear(0,1,1024,1536);
    rgds_p3_pass_census_note_compose_layer(1,1024,768);
    rgds_p3_pass_census_note_compose_layer(1,1024,768);
    rgds_p3_pass_census_note_compose_overlay(1024,768);
    rgds_p3_pass_census_note_compose_end();

    /* Stacked compose clear path (partial layout/forced clear). */
    rgds_p3_pass_census_note_compose_begin(RGDS_P3_COMPOSE_STACKED,640,960);
    rgds_p3_pass_census_note_bind(0x8D40u,0); /* redundant FBO bind */
    rgds_p3_pass_census_note_compose_clear(1,0,640,960);
    rgds_p3_pass_census_note_compose_layer(0,640,480);
    rgds_p3_pass_census_note_compose_layer(1,640,480);
    rgds_p3_pass_census_note_compose_end();

    /* KMS scanout upper/lower per-panel FBO composition. */
    rgds_p3_pass_census_note_compose_begin(RGDS_P3_COMPOSE_SCANOUT_UPPER,1024,768);
    rgds_p3_pass_census_note_bind(0x8D40u,50);
    rgds_p3_pass_census_note_compose_clear(0,1,1024,768);
    rgds_p3_pass_census_note_compose_layer(1,1024,768);
    rgds_p3_pass_census_note_compose_end();
    rgds_p3_pass_census_note_compose_begin(RGDS_P3_COMPOSE_SCANOUT_LOWER,1024,768);
    rgds_p3_pass_census_note_bind(0x8D40u,60);
    rgds_p3_pass_census_note_compose_clear(0,1,1024,768);
    rgds_p3_pass_census_note_compose_layer(1,1024,768);
    rgds_p3_pass_census_note_compose_end();

    rgds_p3_pass_census_note_bottom_upload(307200,0,0);
    rgds_p3_pass_census_note_bottom_upload(0,0,1);
    rgds_p3_pass_census_note_bottom_upload(3840,1,0);

    struct RgdsP3PassCensus c;
    assert(rgds_p3_pass_census_snapshot(&c));
    assert_u64(c.schema,RGDS_P3_PASS_CENSUS_SCHEMA,"schema");
    assert_u64(c.passes_total,10,"passes_total");
    assert_u64(c.completed_passes,10,"completed_passes");
    assert_u64(c.top_frames_finished,1,"top_frames_finished");
    assert_u64(c.pose_calls[0],1,"pose1_calls");
    assert_u64(c.pose_calls[1],1,"pose2_calls");
    assert_u64(c.pose_calls[2],1,"pose3_calls");
    assert_u64(c.hidden_pose_calls,1,"hidden_calls");
    assert_u64(c.pose[0].passes,1,"pose1_passes");
    assert_u64(c.pose[1].passes,1,"pose2_passes");
    assert_u64(c.pose[2].passes,1,"pose3_passes");
    assert_u64(c.pose[0].decal_entries,1,"pose1_decal_entries");
    assert_u64(c.pose[0].decal_exits,1,"pose1_decal_exits");
    assert_u64(c.pose[2].lazy_deferred,1,"pose3_lazy_deferred");
    assert_u64(c.pose[2].lazy_materialized,1,"pose3_lazy_materialized");
    assert_u64(c.canonical_passes,2,"canonical_passes");
    assert_u64(c.upper_passes,3,"upper_passes");
    assert_u64(c.upper_eager_passes,0,"upper_eager_passes");
    assert_u64(c.upper_lazy_passes,1,"upper_lazy_passes");
    assert_u64(c.preview_passes,1,"preview_passes");
    assert_u64(c.lazy_canonical_passes,1,"lazy_canonical_passes");
    assert_u64(c.hidden_canonical_passes,1,"hidden_canonical_passes");
    assert_u64(c.compose_passes,2,"compose_passes");
    assert_u64(c.compose_scanout_upper_passes,1,"scanout_upper_passes");
    assert_u64(c.compose_scanout_lower_passes,1,"scanout_lower_passes");
    assert_u64(c.geometry_clears,6,"geometry_clears");
    assert_u64(c.canonical_clears,2,"canonical_clears");
    assert_u64(c.upper_clears,3,"upper_clears");
    assert_u64(c.preview_clears,1,"preview_clears");
    assert_u64(c.lazy_canonical_clears,1,"lazy_canonical_clears");
    assert_u64(c.depth_discards,1,"depth_discards");
    assert_u64(c.invalidate_depth_calls,1,"invalidate_depth_calls");
    assert_u64(c.decal_requests,1,"decal_requests");
    assert_u64(c.decal_entries,1,"decal_entries");
    assert_u64(c.decal_exits,1,"decal_exits");
    assert_u64(c.decal_alias_entries,1,"decal_alias_entries");
    assert_u64(c.decal_noalias_entries,0,"decal_noalias_entries");
    assert_u64(c.lazy_deferred,1,"lazy_deferred");
    assert_u64(c.lazy_materialized,1,"lazy_materialized");
    assert_u64(c.lazy_unneeded,1,"lazy_unneeded");
    assert_u64(c.fbo_binds,13,"fbo_binds");
    assert_u64(c.fbo_redundant_binds,4,"fbo_redundant_binds");
    assert_u64(c.fbo_transitions,9,"fbo_transitions");
    assert_u64(c.fbo_read_binds,0,"fbo_read_binds");
    assert_u64(c.target_binds[RGDS_P3_TGT_UPPER],4,"upper_binds");
    assert_u64(c.target_binds[RGDS_P3_TGT_DECAL_ALIAS],2,"alias_binds");
    assert_u64(c.target_binds[RGDS_P3_TGT_CANONICAL],2,"canonical_binds");
    assert_u64(c.target_binds[RGDS_P3_TGT_PREVIEW],1,"preview_binds");
    assert_u64(c.target_binds[RGDS_P3_TGT_DEFAULT_FBO],2,"default_binds");
    assert_u64(c.target_binds[RGDS_P3_TGT_SCANOUT_UPPER],1,"scanout_upper_binds");
    assert_u64(c.target_binds[RGDS_P3_TGT_SCANOUT_LOWER],1,"scanout_lower_binds");
    assert_u64(c.transition_matrix[RGDS_P3_TGT_NONE][RGDS_P3_TGT_UPPER],1,"none_to_upper");
    assert_u64(c.transition_matrix[RGDS_P3_TGT_UPPER][RGDS_P3_TGT_DECAL_ALIAS],1,"upper_to_alias");
    assert_u64(c.transition_matrix[RGDS_P3_TGT_DECAL_ALIAS][RGDS_P3_TGT_UPPER],1,"alias_to_upper");
    assert_u64(c.transition_matrix[RGDS_P3_TGT_UPPER][RGDS_P3_TGT_CANONICAL],1,"upper_to_canonical");
    assert_u64(c.transition_matrix[RGDS_P3_TGT_CANONICAL][RGDS_P3_TGT_DEFAULT_FBO],1,"canonical_to_default");
    assert_u64(c.draws,7,"draws");
    assert_u64(c.batches,7,"batches");
    assert_u64(c.immediate_draws,0,"immediate_draws");
    assert_u64(c.triangles,17,"triangles");
    assert_u64(c.draws_by_target[0],2,"canonical_draws");
    assert_u64(c.draws_by_target[1],4,"upper_draws");
    assert_u64(c.draws_by_target[2],1,"preview_draws");
    assert_u64(c.elided_const_alpha,1,"elided_const_alpha");
    assert_u64(c.elided_const_alpha_triangles,3,"elided_const_alpha_triangles");
    assert_u64(c.record_seals,1,"record_seals");
    assert_u64(c.record_batches,3,"record_batches");
    assert_u64(c.record_vertices,9,"record_vertices");
    assert_u64(c.compose_layers,6,"compose_layers");
    assert_u64(c.compose_plain_layers,5,"compose_plain_layers");
    assert_u64(c.compose_effect_layers,1,"compose_effect_layers");
    assert_u64(c.compose_overlay_draws,1,"compose_overlay_draws");
    assert_u64(c.compose_clears,1,"compose_clears");
    assert_u64(c.compose_full_overwrites,3,"compose_full_overwrites");
    assert_u64(c.compose_stacked_invalidates,1,"compose_stacked_invalidates");
    assert_u64(c.scanout_invalidates,2,"scanout_invalidates");
    assert_u64(c.invalidate_color_calls,3,"invalidate_color_calls");
    assert_u64(c.bottom_uploads,2,"bottom_uploads");
    assert_u64(c.bottom_unchanged,1,"bottom_unchanged");
    assert_u64(c.bottom_partial_uploads,1,"bottom_partial_uploads");
    assert_u64(c.bottom_upload_bytes,311040,"bottom_upload_bytes");
    assert_u64(c.read_calls,1,"read_calls");
    assert_u64(c.read_bytes,28672,"read_bytes");
    assert_u64(c.preview_captures,1,"preview_captures");
    assert_u64(c.canonical_targets_opened,1,"canonical_targets_opened");
    assert_u64(c.upper_targets_prepared,1,"upper_targets_prepared");
    assert_u64(c.preview_targets_opened,1,"preview_targets_opened");
    assert_u64(c.scanout_upper_targets_opened,1,"scanout_upper_targets_opened");
    assert_u64(c.scanout_lower_targets_opened,1,"scanout_lower_targets_opened");
    assert_u64(c.model_pass_color_attachment_bytes_d4,10358784u,"model_color_attach");
    assert_u64(c.model_pass_depth_attachment_bytes_d4,10358784u,"model_depth_attach");
    assert_u64(c.model_geometry_clear_bytes_d4,20717568u,"model_geom_clear");
    assert_u64(c.model_depth_discard_avoided_bytes_d4,3145728u,"model_depth_discard");
    assert_u64(c.model_compose_layer_write_bytes_d4,15040512u,"model_compose_write");
    assert_u64(c.model_compose_clear_bytes_d4,2457600u,"model_compose_clear");
    assert_u64(c.model_upper_target_prepare_bytes_d4,6291456u,"model_upper_prepare");
    assert_u64(c.ring_count,10,"ring_count");
    static const unsigned expected_kinds[10]={
        RGDS_P3_PASS_POSE_1,RGDS_P3_PASS_POSE_2,RGDS_P3_PASS_POSE_3_UPPER_LAZY,
        RGDS_P3_PASS_HIDDEN_CANONICAL,RGDS_P3_PASS_PREVIEW,RGDS_P3_PASS_LAZY_CANONICAL,
        RGDS_P3_PASS_COMPOSE_STACKED,RGDS_P3_PASS_COMPOSE_STACKED,
        RGDS_P3_PASS_COMPOSE_SCANOUT_UPPER,RGDS_P3_PASS_COMPOSE_SCANOUT_LOWER
    };
    for(unsigned i=0;i<10;i++){
        assert_u64(c.ring[i].seq,i+1,"ring_seq");
        assert_u64(c.ring[i].kind,expected_kinds[i],"ring_kind_order");
    }
    assert_u64(c.ring[0].draws,2,"ring_pose1_draws");
    assert_u64(c.ring[0].depth_discards,1,"ring_pose1_depth_discard");
    assert_u64(c.ring[1].elided_batches,1,"ring_pose2_elided");
    assert_u64(c.ring[6].plain_layers,2,"ring_compose_plain_layers");
    assert_u64(c.ring[6].overlay_draws,1,"ring_compose_overlay");
    assert_u64(c.ring[7].clears,1,"ring_compose_clear");

    assert(rgds_p3_pass_census_write_json_file(summary)==1);
    assert(rgds_p3_pass_census_write_jsonl_file(jsonl)==1);
    rgds_p3_pass_census_shutdown(); /* export via RGDS_P3_PASS_CENSUS_OUT */

    /* Reset clears counters/ring but keeps the configured enabled module. */
    rgds_p3_pass_census_reset();
    struct RgdsP3PassCensus z;
    assert(rgds_p3_pass_census_snapshot(&z));
    assert_u64(z.passes_total,0,"reset_passes_total");
    assert_u64(z.fbo_binds,0,"reset_fbo_binds");
    assert_u64(z.ring_count,0,"reset_ring_count");
    assert(rgds_p3_pass_census_enabled());
}

static void test_compositor_mock(const char *dir){
    char summary[1024];
    snprintf(summary,sizeof summary,"%s/pass_census_mock.json",dir);
    setenv("RGDS_P3_PASS_CENSUS_OUT",summary,1);
    assert(rgds_p3_pass_census_init()==1);
    static struct RgdsCompositor c;
    static struct RgdsRenderStats stats;
    static uint8_t pixels[RGDS_W*RGDS_H*4];
    memset(&c,0,sizeof c);memset(&stats,0,sizeof stats);memset(pixels,0,sizeof pixels);
    c.bottom=23;c.compose=30;c.compose_plain=31;c.cvao=32;
    c.compose_flip=c.compose_plain_flip=1;c.compose_dim=2;
    c.compose_filter_mode=3;c.compose_filter_intensity=4;
    const struct rgds_gl_dispatch gl={
        .ActiveTexture=activate,.BindTexture=bind_tex,.TexSubImage2D=subimage,
        .BindFramebuffer=fbo,.Disable=disable,.Viewport=viewport,
        .ClearColor=clear_color,.GetIntegerv=getiv_call,
        .InvalidateFramebuffer=invalidate,.Clear=clear_call,.UseProgram=use_prog,
        .BindVertexArray=vao_call,.BindSampler=bind_sampler,
        .Uniform1i=uniform_i,.Uniform1f=uniform_f,.DrawArrays=draw_arrays
    };
    const struct RgdsComposeServices svc={&gl,&stats,fail,check};
    assert(rgds_compositor_bottom(&c,&svc,pixels));
    assert(rgds_compositor_bottom(&c,&svc,pixels));
    pixels[10*RGDS_W*4]=7;
    assert(rgds_compositor_bottom(&c,&svc,pixels));
    assert_u64(last_upload_rows,1,"mock_partial_rows");
    overlay_enabled=0;
    active_texture_calls=draw_calls=uploads=invalidates_color=invalidates_att0=clears=getiv=0;
    assert(rgds_compositor_draw(&c,&svc,22,1024,1536));
    /* Two stacked layers now share one ActiveTexture(GL_TEXTURE0) call per
     * renderer-owned compose scope (hygiene reduction, same GL state). */
    assert_u64(active_texture_calls,1,"stacked_active_texture_once");
    assert_u64(draw_calls,2,"stacked_draw_layers");
    assert_u64(invalidates_color,1,"stacked_invalidate_color");
    assert_u64(last_images[0],22,"upper_image");
    assert_u64(last_images[1],23,"lower_image");
    assert(rgds_compositor_draw(&c,&svc,22,1000,960));
    assert_u64(active_texture_calls,2,"partial_active_texture_once");
    assert_u64(clears,1,"partial_clear");
    assert(rgds_compositor_upper_to_fbo(&c,&svc,22,0x301,1024,768,0));
    assert_u64(active_texture_calls,3,"scanout_upper_active_texture_once");
    assert(rgds_compositor_lower_to_fbo(&c,&svc,0x302,1024,768));
    assert_u64(active_texture_calls,4,"scanout_lower_active_texture_once");
    struct RgdsP3PassCensus k;
    assert(rgds_p3_pass_census_snapshot(&k));
    assert_u64(k.compose_passes,2,"mock_compose_passes");
    assert_u64(k.compose_scanout_upper_passes,1,"mock_scanout_upper");
    assert_u64(k.compose_scanout_lower_passes,1,"mock_scanout_lower");
    assert_u64(k.compose_layers,6,"mock_compose_layers");
    assert_u64(k.compose_plain_layers,6,"mock_plain_layers");
    assert_u64(k.compose_effect_layers,0,"mock_effect_layers");
    assert_u64(k.compose_full_overwrites,3,"mock_full_overwrites");
    assert_u64(k.compose_clears,1,"mock_compose_clears");
    assert_u64(k.bottom_uploads,2,"mock_bottom_uploads");
    assert_u64(k.bottom_unchanged,1,"mock_bottom_unchanged");
    assert_u64(k.bottom_partial_uploads,1,"mock_bottom_partial");
    assert_u64(k.bottom_upload_bytes,307200u+320u*4u,"mock_bottom_bytes");
    assert_u64(k.fbo_binds,4,"mock_fbo_binds");
    assert(rgds_p3_pass_census_write_json_file(summary)==1);
}

int main(int argc,char **argv){
    assert(argc==2&&argv[1]&&argv[1][0]);
    test_off_is_noop();
    test_deterministic_pass_order(argv[1]);
    test_compositor_mock(argv[1]);
    /* Explicit shutdown writes the final summary configured in OUT. */
    rgds_p3_pass_census_shutdown();
    /* The compositor's final JSON must still parse even with weak hooks. */
    puts("PASS: p3 pass census counters/order/reset/off-noop, D4 model bytes, JSON/JSONL and compositor ActiveTexture hygiene");
    return 0;
}
