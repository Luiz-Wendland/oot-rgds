#define _POSIX_C_SOURCE 200809L
/* Executed by run_gles.py inside a real Mesa EGL/GLES context, no game data. */
#include "gfx_rgds_gles.h"
#include "perf_overlay.h"
#include "gl_dispatch.h"
#include "rgds_shader_index.h"
#include "rgds_alpha_pass_lab.h"
#include "record_trace_timing.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct GfxRenderingAPI *api=&gfx_rgds_gles_api;
static uint64_t source(unsigned cycle,unsigned ch,unsigned slot,unsigned src){return (uint64_t)src<<(32*cycle+16*ch+4*slot);}
static uint64_t direct(unsigned rgb,unsigned alpha){return source(0,0,3,rgb)|source(0,1,3,alpha)|source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);}
static void use(uint64_t key,uint32_t flags){assert(api->create_and_load_new_shader(key,flags));}
static void vertices(float out[39],float size,float dx,float z,float u,float v,float r,float g,float b,float a){
    float xy[3][2]={{-size,-size},{size,-size},{0,size}};
    for(int i=0;i<3;i++){float row[13]={xy[i][0]+dx,xy[i][1],z,1,u,v,u,v,r,g,b,a,0};memcpy(out+13*i,row,sizeof row);}
}
static void expect_px(int x,int y,int r,int g,int b){uint8_t p[4];assert(rgds_gles_read_top(x,y,p));if(abs(p[0]-r)>2||abs(p[1]-g)>2||abs(p[2]-b)>2){fprintf(stderr,"pixel %d,%d = %u,%u,%u expected %d,%d,%d\n",x,y,p[0],p[1],p[2],r,g,b);abort();}}
static void expect_default(RgdsGetProc get,int x,int y,int r,int g,int b){void *p=get("glReadPixels");void(*read_px)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);memcpy(&read_px,&p,sizeof p);uint8_t c[4];read_px(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,c);if(abs(c[0]-r)>2||abs(c[1]-g)>2||abs(c[2]-b)>2){fprintf(stderr,"composed %d,%d = %u,%u,%u expected %d,%d,%d\n",x,y,c[0],c[1],c[2],r,g,b);abort();}}

static void test_record_trace_timing(void){
    const uint64_t start=100;
    struct RgdsRecordTraceTiming t;
    assert(rgds_record_trace_timing(start,start+4000000u,start+28000000u,
                                    start+32000000u,&t));
    assert(t.begin_ns==4000000u&&t.mixed_ns==24000000u&&
           t.seal_ns==4000000u&&t.total_ns==32000000u);
    assert(t.begin_ns+t.mixed_ns+t.seal_ns==t.total_ns);
    assert(!rgds_record_trace_timing(start,start+4000000u,start+28000000u,
                                     start+31999999u,&t));
    assert(!rgds_record_trace_timing(start,start+4000000u,start+3000000u,
                                     start+32000000u,&t));
    assert(!rgds_record_trace_timing(0,start+4000000u,start+28000000u,
                                     start+32000000u,&t));
    assert(!rgds_record_trace_timing(start,0,start+28000000u,
                                     start+32000000u,&t));
    assert(!rgds_record_trace_timing(start,start+4000000u,0,
                                     start+32000000u,&t));
    assert(!rgds_record_trace_timing(start,start+4000000u,start+28000000u,
                                     0,&t));
    puts("PASS: pure record trace timing threshold, ordering, zero timestamps and phase conservation");
}

/* Two repeated same-state batches, then a changed uniform. Primitive
 * order/count and actual pixels must survive differential state and merging.
 * Count only calls within the batch loop, not frame start/compose/restore. */
static void test_replay_state(void){
    float v[39],alt[24];
    struct GfxCombineConsts cc={.prim={255,0,0,255}};
    assert(rgds_gles_record_begin());
    api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
    api->set_zmode_decal(false);api->set_use_alpha(false);
    api->set_combine_consts(&cc);use(direct(CCS_PRIM,CCS_1),0);
    for(int i=0;i<3;i++){
        if(i==2){cc.prim[0]=0;cc.prim[1]=255;api->set_combine_consts(&cc);}
        vertices(v,.22f,-.6f+.6f*i,0,0,0,1,1,1,1);
        for(int k=0;k<3;k++){memcpy(alt+k*8,v+k*13,4*sizeof(float));memcpy(alt+k*8+4,v+k*13,4*sizeof(float));}
        assert(rgds_gles_record_batch(v,alt,3));
    }
    assert(rgds_gles_record_seal());
    struct RgdsRenderStats before=rgds_gles_stats();
    assert(before.replay_input_batches==3&&before.replay_merged_batches==1);
    assert(before.replay_upload_bytes==9*80&&before.replay_layout_setups==1);
    for(unsigned k=1;k<=3;k++){
        assert(rgds_gles_draw_recorded(k)&&rgds_gles_finish_top());
        expect_px(64,120,255,0,0);expect_px(160,120,255,0,0);expect_px(256,120,0,255,0);
        assert(rgds_gles_compose(320,480));
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.draws-before.draws==6&&after.triangles-before.triangles==9);
    /* Skip linked-out environment, fog, LOD, two filters and blending
     * uniform. Fixed-function blend/depth state is still installed. */
    uint64_t calls=after.replay_batch_state_calls-before.replay_batch_state_calls;
    assert(calls==(RGDS_P2_EFFECTIVE_STATE?39u:60u));
    printf("PASS: differential replay state, %llu calls vs 180 original, 6 vs 9 draws, identical triangles/pixels\n",(unsigned long long)calls);
}


static void record_triangle(float v[39],float dx,float u){
    float alt[24];
    vertices(v,.22f,dx,0,u,.5f,1,1,1,1);
    for(int k=0;k<3;k++){memcpy(alt+k*8,v+k*13,4*sizeof(float));memcpy(alt+k*8+4,v+k*13,4*sizeof(float));}
    assert(rgds_gles_record_batch(v,alt,3));
}
/* Adjacent primitives with identical effective state may merge even
 * if the donor changes an unused register. A live prim change must
 * still split, and translucent order/texture pins stay strict. */
static void test_p2_effective_batches(void){
    float v[39];struct GfxCombineConsts cc={.prim={255,0,0,255}};
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    struct RgdsRenderStats before=rgds_gles_stats();
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(false);api->set_depth_mask(false);api->set_zmode_decal(false);
    api->set_use_alpha(false);use(direct(CCS_PRIM,CCS_1),RGDS_SHADER_OPT_CC9);
    for(unsigned i=0;i<4;i++){
        cc.env[0]=(uint8_t)(i*37);cc.fog[3]=(uint8_t)(i*29);
        cc.lod_frac=(uint8_t)(i*19);cc.prim_lod_frac=(uint8_t)(i*31);
        if(i==2){cc.prim[0]=0;cc.prim[1]=255;}
        api->set_combine_consts(&cc);record_triangle(v,-.75f+.5f*i,0);
    }
    assert(rgds_gles_record_seal());
    struct RgdsRenderStats sealed=rgds_gles_stats();
    assert(sealed.replay_input_batches-before.replay_input_batches==4);
    assert(sealed.replay_merged_batches-before.replay_merged_batches==(RGDS_P2_EFFECTIVE_STATE?2u:0u));
    for(unsigned pose=1;pose<=3;pose++){
        assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
        expect_px(40,120,255,0,0);expect_px(120,120,255,0,0);
        expect_px(200,120,0,255,0);expect_px(280,120,0,255,0);
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.draws-sealed.draws==(RGDS_P2_EFFECTIVE_STATE?6u:12u));
    assert(after.triangles-sealed.triangles==12);
    rgds_gles_record_abort();
    puts("PASS: P2 merge only adjacent effective-state batches, live prim changes split, dead registers do not alter pixels");
}

static void test_upper_options(RgdsGetProc get){
    static const int sizes[][2]={{320,240},{480,360},{640,480},{1024,768}};
    static uint8_t lower[320*240*4],baseline[320*240*4],capture[320*240*4];
    for(size_t i=0;i<sizeof lower;i+=4){
        lower[i]=29;lower[i+1]=53;lower[i+2]=79;lower[i+3]=255;
    }
    assert(rgds_gles_bottom(lower));
    assert(rgds_gles_record_begin());
    api->start_frame();
    api->set_depth_test(true);api->set_depth_mask(true);api->set_use_alpha(false);
    struct GfxCombineConsts cc={.prim={100,100,100,255}};
    api->set_combine_consts(&cc);
    use(direct(CCS_PRIM,CCS_1),RGDS_SHADER_OPT_RGB555);
    rgds_gles_set_rdp_dither(0);
    float v[39];
    api->set_scissor(161,0,159,240);
    record_triangle(v,0,0);
    assert(rgds_gles_record_seal());
    for(int preset=0;preset<4;preset++){
        assert(rgds_gles_prepare_resolution(preset,sizes[preset][0],sizes[preset][1]));
        rgds_gles_select_resolution(preset);
        uint64_t discards=rgds_gles_stats().upper_depth_discards;
        for(unsigned pose=1;pose<=3;pose++){
            assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
            assert(rgds_gles_stats().upper_depth_discards==discards+(RGDS_P2_DISCARD_UPPER_DEPTH&&preset?pose:0));
            assert(rgds_gles_compose(320,480));
            expect_default(get,160,360,0,0,0);
            expect_default(get,161,360,107,107,107);
            expect_default(get,161,120,29,53,79);
            if(pose!=3){
                /* Recover RGDS64's interpolation-isolation invariant at
                 * the native capture boundaries, including higher presets. */
                assert(!rgds_gles_debug_capture_top(capture,sizeof capture));
                Port3ds_RequestDepth();
                assert(!Port3ds_GetDepth(NULL,NULL));
            }
        }
        assert(rgds_gles_debug_capture_top(capture,sizeof capture));
        if(!preset)memcpy(baseline,capture,sizeof baseline);
        else assert(!memcmp(baseline,capture,sizeof capture));
        Port3ds_RequestDepth();
        int w,h;
        const uint32_t *depth=Port3ds_GetDepth(&w,&h);
        assert(depth&&w==320&&h==240&&depth[120*w+161]<0xffffff);
    }
    rgds_gles_set_dither_enabled(0);
    assert(rgds_gles_draw_recorded(3)&&rgds_gles_finish_top()&&rgds_gles_compose(320,480));
    expect_default(get,161,360,99,99,99);
    expect_default(get,161,120,29,53,79);
    rgds_gles_set_menu_visible(1);
    assert(rgds_gles_compose(320,480));
    expect_default(get,161,360,54,54,54);
    expect_default(get,161,120,29,53,79);
    expect_px(161,120,99,99,99);
    rgds_gles_set_menu_visible(0);
    rgds_gles_set_dither_enabled(1);
    rgds_gles_select_resolution(0);
    puts("PASS: four upper resolutions, fixed canonical color/depth, unchanged lower pixels and reversible dithering");
}
static void test_replay_texture_restore(void){
    uint8_t tex[]={255,0,0,255,0,255,0,255};
    uint8_t newer[]={0,0,255,255,255,255,0,255};
    float v[39];
    unsigned stable=api->new_texture(),changed=api->new_texture(),versioned=api->new_texture();
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0);
    api->select_texture(0,stable);api->set_sampler_parameters(0,false,2,2);
    api->upload_texture(tex,2,1);record_triangle(v,-.75f,1.25f);
    api->select_texture(0,changed);api->set_sampler_parameters(0,false,0,2);
    api->upload_texture(tex,2,1);record_triangle(v,-.25f,1.25f);
    api->set_sampler_parameters(0,false,2,2); /* final logical clamp, no batch */
    api->select_texture(0,versioned);api->set_sampler_parameters(0,false,0,2);
    api->upload_texture(tex,2,1);record_triangle(v,.25f,1.25f);
    api->upload_texture(newer,2,1); /* old generation remains in prior batch */
    api->set_sampler_parameters(0,false,2,2);
    record_triangle(v,.75f,1.25f);
    assert(rgds_gles_record_seal());
    struct RgdsRenderStats before=rgds_gles_stats();
    for(unsigned k=1;k<=3;k++){
        assert(rgds_gles_draw_recorded(k)&&rgds_gles_finish_top());
        expect_px(40,120,0,255,0);expect_px(120,120,255,0,0);
        expect_px(200,120,255,0,0);expect_px(280,120,255,255,0);
        assert(rgds_gles_compose(320,480));
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.replay_texture_restores==before.replay_texture_restores);
    /* Direct draw bypasses replay's state setters. It must see final
     * logical clamp, not the repeated wrap from its recorded batch. */
    api->select_texture(0,changed);api->start_frame();
    vertices(v,.5f,0,0,1.25f,.5f,1,1,1,1);
    api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());
    expect_px(160,120,0,255,0);
    puts("PASS: no texture-object wrap restoration required; immutable generations and direct draw after replay");
}


static void test_ordered_blend_merge(void){
    float v[39],alt[24];
    uint8_t reference[4],merged[4];
    /* Same state, overlapping translucent primitives. A sort or reversed
     * primitive order would produce a different pixel. */
    api->set_depth_test(false);api->set_depth_mask(false);api->set_zmode_decal(false);
    api->set_use_alpha(true);use(direct(CCS_SHADE,CCS_SHADEA),SHADER_OPT_ALPHA);
    api->start_frame();
    vertices(v,.8f,0,0,0,0,1,0,0,.5f);api->draw_triangles(v,39,1);
    vertices(v,.8f,0,0,0,0,0,1,0,.5f);api->draw_triangles(v,39,1);
    assert(rgds_gles_finish_top());expect_px(160,120,64,128,0);
    assert(rgds_gles_read_top(160,120,reference));
    struct RgdsRenderStats before=rgds_gles_stats();
    assert(rgds_gles_record_begin());api->start_frame();
    assert(rgds_gles_stats().top_clears==before.top_clears);
    for(int i=0;i<2;i++){
        vertices(v,.8f,0,0,0,0,i==0,i==1,0,.5f);
        for(int k=0;k<3;k++){memcpy(alt+k*8,v+k*13,4*sizeof(float));memcpy(alt+k*8+4,v+k*13,4*sizeof(float));}
        assert(rgds_gles_record_batch(v,alt,3));
    }
    assert(rgds_gles_record_seal());
    assert(rgds_gles_stats().top_clears==before.top_clears);
    assert(rgds_gles_read_top(160,120,merged)&&!memcmp(reference,merged,4));
    for(unsigned k=1;k<=3;k++){
        assert(rgds_gles_draw_recorded(k)&&rgds_gles_finish_top());
        assert(rgds_gles_read_top(160,120,merged)&&!memcmp(reference,merged,4));
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.replay_merged_batches-before.replay_merged_batches==1);
    assert(after.draws-before.draws==3&&after.triangles-before.triangles==6);
    assert(after.replay_upload_bytes-before.replay_upload_bytes==6*80);
    assert(after.top_clears-before.top_clears==3);
    puts("PASS: no framebuffer clear while recording; exactly one clear per real replay pose");
    assert(after.replay_layout_setups==1&&after.replay_layout_setups==before.replay_layout_setups);
    puts("PASS: replay vertex 80 vs 84 bytes; one VAO layout across repeated records");
    api->set_use_alpha(false);
    puts("PASS: adjacent same-state triangles merged without changing translucent primitive order or RGBA");
}


static void test_record_state_deferral(void){
    uint8_t red[]={255,0,0,255},green[]={0,255,0,255};
    uint8_t expected[2][4],got[4];
    float v[39],alt[24];
    unsigned tr=api->new_texture(),tg=api->new_texture();
    api->select_texture(0,tr);api->set_sampler_parameters(0,false,2,2);api->upload_texture(red,1,1);
    api->select_texture(0,tg);api->set_sampler_parameters(0,false,2,2);api->upload_texture(green,1,1);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0);
    vertices(v,.9f,0,0,.5f,.5f,1,1,1,1);
    for(int k=0;k<3;k++){memcpy(alt+k*8,v+k*13,4*sizeof(float));memcpy(alt+k*8+4,v+k*13,4*sizeof(float));}
    api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
    api->set_zmode_decal(false);api->set_use_alpha(false);
    api->select_texture(0,tr);api->set_scissor(0,0,160,240);api->draw_triangles(v,39,1);
    api->select_texture(0,tg);api->set_scissor(160,0,160,240);api->draw_triangles(v,39,1);
    assert(rgds_gles_finish_top());
    expect_px(140,120,255,0,0);expect_px(180,120,0,255,0);
    assert(rgds_gles_read_top(140,120,expected[0])&&rgds_gles_read_top(180,120,expected[1]));
    struct RgdsRenderStats before=rgds_gles_stats();
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(false);api->set_depth_mask(false);api->set_zmode_decal(false);api->set_use_alpha(false);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0);
    api->set_viewport(0,0,320,240);
    api->select_texture(0,tr);api->set_scissor(0,0,160,240);assert(rgds_gles_record_batch(v,alt,3));
    api->select_texture(0,tg);api->set_scissor(160,0,160,240);assert(rgds_gles_record_batch(v,alt,3));
    assert(rgds_gles_record_seal());
    struct RgdsRenderStats sealed=rgds_gles_stats();
    assert(sealed.record_deferred_calls-before.record_deferred_calls==43);
    assert(sealed.draws==before.draws);
    for(unsigned k=1;k<=3;k++){
        assert(rgds_gles_draw_recorded(k)&&rgds_gles_finish_top());
        assert(rgds_gles_read_top(140,120,got)&&!memcmp(got,expected[0],4));
        assert(rgds_gles_read_top(180,120,got)&&!memcmp(got,expected[1],4));
        assert(rgds_gles_compose(320,480));
    }
    assert(rgds_gles_stats().record_deferred_calls==sealed.record_deferred_calls);
    puts("PASS: record-only state deferral, 43 redundant GLES calls avoided, exact scissor and texture RGBA across all poses");
}



/* Independent CPU oracle in the pinned Miyoo gx_tex_sample's integer
 * domain. Coordinates are in units of 1/128 texel, so quarter-step
 * test positions exercise truncation, not merely the exact 1/32 grid. */
static int sample_wrap2(int x,int mode){
    if(mode==2)return x<0?0:x>1?1:x;
    if(mode==1&&(x&2))x=~x;
    return x&1;
}
static int sample_ref_channel(const uint8_t *tex,int s,int t,int cms,int cmt,int ch){
    int si=(int)floorf(s/4.f),ti=(int)floorf(t/4.f);
    int x=(int)floorf(si/32.f),y=(int)floorf(ti/32.f);
    int fs=si&31,ft=ti&31;
    int p00=tex[4*(2*sample_wrap2(y,cmt)+sample_wrap2(x,cms))+ch];
    int p10=tex[4*(2*sample_wrap2(y,cmt)+sample_wrap2(x+1,cms))+ch];
    int p01=tex[4*(2*sample_wrap2(y+1,cmt)+sample_wrap2(x,cms))+ch];
    int p11=tex[4*(2*sample_wrap2(y+1,cmt)+sample_wrap2(x+1,cms))+ch];
    int num=fs+ft>=32?(32-fs)*(p01-p11)+(32-ft)*(p10-p11):fs*(p10-p00)+ft*(p01-p00);
    int v=(fs+ft>=32?p11:p00)+(int)floorf((num+16)/32.f);
    return v<0?0:v>255?255:v;
}
static void check_sample_ref(const uint8_t *tex,int s,int t,int cms,int cmt){
    uint8_t p[4];assert(rgds_gles_read_top(160,120,p));
    for(int ch=0;ch<3;ch++){
        int e=sample_ref_channel(tex,s,t,cms,cmt,ch);
        if(p[ch]!=e){
            fprintf(stderr,"3-point reference s=%d t=%d wrap=%d,%d ch=%d got=%u expected=%d\n",s,t,cms,cmt,ch,p[ch],e);
            abort();
        }
    }
}
static void test_filter_fixed5(void){
    uint8_t tex[]={3,247,61,255,251,9,187,255,29,113,5,255,153,201,239,255};
    /* Both triangles, signed/negative deltas, diagonal and its two sides,
     * repeat and mirror boundaries, negative coordinates, clamped edges. */
    const int cases[][4]={{5,9,2,2},{33,37,2,2},{65,65,2,2},{65,61,2,2},
        {67,69,2,2},{101,93,2,2},{-13,39,0,2},{139,117,0,0},
        {251,-13,1,1},{-65,155,1,0},{-25,233,2,2}};
    unsigned id=api->new_texture();float v[39],alt[24];
    api->select_texture(0,id);api->upload_texture(tex,2,2);
    api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0);
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
        int s=cases[i][0],t=cases[i][1],cms=cases[i][2],cmt=cases[i][3];
        api->set_sampler_parameters(0,true,cms,cmt);
        api->start_frame();
        vertices(v,.75f,0,0,(.5f+s/128.f)/2.f,(.5f+t/128.f)/2.f,1,1,1,1);
        api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());
        check_sample_ref(tex,s,t,cms,cmt);
    }
    /* Capture a fractional upper-triangle result and ensure all three
     * replay poses use the same filter precision and immutable sampler. */
    assert(rgds_gles_record_begin());api->start_frame();
    api->select_texture(0,id);api->set_sampler_parameters(0,true,0,1);
    vertices(v,.75f,0,0,(.5f+101/128.f)/2.f,(.5f+93/128.f)/2.f,1,1,1,1);
    for(int k=0;k<3;k++){memcpy(alt+k*8,v+k*13,4*sizeof(float));memcpy(alt+k*8+4,v+k*13,4*sizeof(float));}
    assert(rgds_gles_record_batch(v,alt,3));
    api->set_sampler_parameters(0,false,2,2);
    assert(rgds_gles_record_seal());
    for(unsigned pose=1;pose<=3;pose++){
        assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
        check_sample_ref(tex,101,93,0,1);
        assert(rgds_gles_compose(320,480));
    }
    puts("PASS: 5-bit three-point weights and signed byte rounding, both halves, wrap/mirror/clamp, immutable three-pose replay");
}


static void path_emit(float v[39],int recording);
static void test_p195_mid_texel(void){
    /* RDP 4-tap center: (0+0+0+240+2)/4=60; ordinary diagonal=0.
     * Non-center positions must keep the same three-point arithmetic. */
    uint8_t tex[]={0,80,240,255,0,160,0,255,0,0,0,255,240,0,0,255};
    unsigned id=api->new_texture();api->select_texture(0,id);api->upload_texture(tex,2,2);
    float v[39];
    const int xy[][2]={{64,64},{60,64},{64,68},{64,64}};
    for(unsigned tile=0;tile<2;tile++)for(int recorded=0;recorded<2;recorded++)for(unsigned i=0;i<4;i++){
        int mid=i!=3;
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        api->select_texture(tile,id);api->set_sampler_parameters(tile,true,2,2);
        use(direct(tile?CCS_TEX1:CCS_TEX0,CCS_1),
            (tile?SHADER_OPT_TEX1:SHADER_OPT_TEX0)|(mid?RGDS_SHADER_OPT_MID_TEXEL:0));
        vertices(v,.75f,0,0,(.5f+xy[i][0]/128.f)/2.f,(.5f+xy[i][1]/128.f)/2.f,1,1,1,1);
        path_emit(v,recorded);
        if(recorded)assert(rgds_gles_record_seal());
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            if(i==0)expect_px(160,120,60,60,60);
            else check_sample_ref(tex,xy[i][0],xy[i][1],2,2);
        }
        rgds_gles_record_abort();
    }
    puts("PASS: P1.9.5.6 exact mid-texel average only at (16,16), both texture units, ordinary three-point otherwise, all poses");
}

/* CC9 texture-byte path: independent RGBA oracle, both samplers,
 * point and quantized 3/4-tap filter, signed deltas, wrap and replay. */
static void test_p2_byte_textures(void){
    static uint8_t tex[]={3,247,61,17,251,9,187,127,29,113,5,128,153,201,239,250};
    const int cases[][4]={{5,9,2,2},{33,37,2,2},{64,64,2,2},{65,61,2,2},
        {67,69,2,2},{101,93,2,2},{-13,39,0,2},{139,117,0,0},
        {251,-13,1,1},{-65,155,1,0},{-25,233,2,2}};
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned id=api->new_texture();api->select_texture(0,id);api->upload_texture(tex,2,2);
    float v[39];
    for(unsigned tile=0;tile<2;tile++)for(int mode=0;mode<3;mode++)
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
        int s=cases[i][0],t=cases[i][1],cms=cases[i][2],cmt=cases[i][3];
        uint8_t want[4];
        for(int ch=0;ch<4;ch++){
            if(!mode){
                int x=(int)floorf(.5f+s/128.f),y=(int)floorf(.5f+t/128.f);
                want[ch]=tex[4*(2*sample_wrap2(y,cmt)+sample_wrap2(x,cms))+ch];
            }else if(mode==2&&s==64&&t==64)
                want[ch]=(uint8_t)((tex[ch]+tex[4+ch]+tex[8+ch]+tex[12+ch]+2)/4);
            else want[ch]=(uint8_t)sample_ref_channel(tex,s,t,cms,cmt,ch);
        }
        for(int recording=0;recording<2;recording++){
            if(recording)assert(rgds_gles_record_begin());
            api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            api->select_texture(tile,id);api->set_sampler_parameters(tile,mode!=0,cms,cmt);
            unsigned src=tile?CCS_TEX1:CCS_TEX0;
            use(direct(src,src),RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|
                (tile?SHADER_OPT_TEX1:SHADER_OPT_TEX0)|(mode==2?RGDS_SHADER_OPT_MID_TEXEL:0));
            vertices(v,.75f,0,0,(.5f+s/128.f)/2.f,(.5f+t/128.f)/2.f,1,1,1,1);
            path_emit(v,recording);
            if(recording)assert(rgds_gles_record_seal());
            for(unsigned pose=1;pose<=(recording?3u:1u);pose++){
                if(recording)assert(rgds_gles_draw_recorded(pose));
                assert(rgds_gles_finish_top());
                uint8_t got[4];assert(rgds_gles_read_top(160,120,got));
                if(memcmp(got,want,4)){
                    fprintf(stderr,"P2 texture byte tile=%u mode=%d case=%u pose=%u actual=%u,%u,%u,%u want=%u,%u,%u,%u\n",
                        tile,mode,i,pose,got[0],got[1],got[2],got[3],want[0],want[1],want[2],want[3]);abort();
                }
            }
            rgds_gles_record_abort();
        }
    }
    puts("PASS: P2 byte textures, exact 66 RGBA cases in direct and three replay poses");
}

/* Enumerate the complete 5-bit weight grid for both triangle halves
 * and the center case. A grid of distinct primitives exercises the
 * real shader on RGBA extremes, both units and all three wraps.
 * The independent integer oracle is the existing Miyoo sample_ref. */
static void test_p2_filter_bounds(void){
    enum{N=32*32};
    static float v[39*N],alt[24*N];
    static uint8_t pixels[320*240*4];
    static uint8_t tex[]={0,255,0,255,255,0,255,0,0,0,255,255,255,255,0,0};
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned id=api->new_texture();api->select_texture(0,id);api->upload_texture(tex,2,2);
    for(unsigned tile=0;tile<2;tile++)for(int wrap_mode=0;wrap_mode<3;wrap_mode++)for(int mid=0;mid<2;mid++){
        int base=wrap_mode==0?-128:wrap_mode==1?128:0;
        for(int i=0;i<N;i++){
            int sx=i%32,sy=i/32,x=5+10*sx,y=5+7*sy;
            vertices(v+39*i,.018f,2.f*x/320.f-1.f,0,
                (.5f+(base+4*sx)/128.f)/2.f,(.5f+(base+4*sy)/128.f)/2.f,1,1,1,1);
            for(int j=0;j<3;j++){
                float *q=v+39*i+13*j;q[1]+=2.f*y/240.f-1.f;
                memcpy(alt+24*i+8*j,q,4*sizeof(float));memcpy(alt+24*i+8*j+4,q,4*sizeof(float));
            }
        }
        for(int recorded=0;recorded<2;recorded++){
            if(recorded)assert(rgds_gles_record_begin());
            api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            api->select_texture(tile,id);api->set_sampler_parameters(tile,true,wrap_mode,wrap_mode);
            unsigned src=tile?CCS_TEX1:CCS_TEX0;
            use(direct(src,src),RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|
                (tile?SHADER_OPT_TEX1:SHADER_OPT_TEX0)|(mid?RGDS_SHADER_OPT_MID_TEXEL:0));
            if(recorded){assert(rgds_gles_record_batch(v,alt,N*3));assert(rgds_gles_record_seal());}
            else api->draw_triangles(v,39*N,N);
            for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
                if(recorded)assert(rgds_gles_draw_recorded(pose));
                assert(rgds_gles_finish_top());
                int full=!recorded||pose==3;
                if(full)assert(rgds_gles_debug_capture_top(pixels,sizeof pixels));
                for(int i=0;i<N;i+=full?1:31){
                    int sx=i%32,sy=i/32,x=5+10*sx,y=5+7*sy;
                    int s0=base+4*sx,t0=base+4*sy;
                    uint8_t want[4],got[4];
                    for(int ch=0;ch<4;ch++){
                        if(mid&&sx==16&&sy==16){
                            int x0=base/128,y0=base/128,sum=0;
                            for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++)
                                sum+=tex[4*(2*sample_wrap2(y0+dy,wrap_mode)+sample_wrap2(x0+dx,wrap_mode))+ch];
                            want[ch]=(uint8_t)((sum+2)/4);
                        }else want[ch]=(uint8_t)sample_ref_channel(tex,s0,t0,wrap_mode,wrap_mode,ch);
                    }
                    if(full)memcpy(got,pixels+4*(320*y+x),4);else assert(rgds_gles_read_top(x,y,got));
                    if(memcmp(want,got,4)){
                        fprintf(stderr,"P2 filter grid tile=%u wrap=%d mid=%d f=%d,%d pose=%u got=%u,%u,%u,%u expected=%u,%u,%u,%u\n",
                            tile,wrap_mode,mid,sx,sy,pose,got[0],got[1],got[2],got[3],want[0],want[1],want[2],want[3]);abort();
                    }
                }
            }
            rgds_gles_record_abort();
        }
    }
    puts("PASS: P2 exact 1024 five-bit weights x 2 tiles x 3 wraps x 2 center modes, full RGBA");
}
static void test_p2_single_texel(void){
    uint8_t tex[]={13,127,249,129};float v[39];
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned id=api->new_texture();api->select_texture(0,id);api->upload_texture(tex,1,1);
    for(unsigned tile=0;tile<2;tile++)for(int wrap_mode=0;wrap_mode<3;wrap_mode++)
      for(int mid=0;mid<2;mid++)for(int recorded=0;recorded<2;recorded++){
        struct RgdsRenderStats before=rgds_gles_stats();
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        api->select_texture(tile,id);
        unsigned src=tile?CCS_TEX1:CCS_TEX0;
        use(direct(src,src),RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|
            (tile?SHADER_OPT_TEX1:SHADER_OPT_TEX0)|(mid?RGDS_SHADER_OPT_MID_TEXEL:0));
        for(int filter=0;filter<2;filter++){
            api->set_sampler_parameters(tile,filter!=0,wrap_mode,wrap_mode);
            vertices(v,.20f,filter?.5f:-.5f,0,filter?41.875f:-3.125f,filter?-7.625f:.375f,1,1,1,1);
            path_emit(v,recorded);
        }
        if(recorded)assert(rgds_gles_record_seal());
        struct RgdsRenderStats sealed=rgds_gles_stats();
        int enabled=RGDS_P2_SINGLE_TEXEL&&RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_TEXTURES;
        assert(sealed.single_texel_filter_bypasses-before.single_texel_filter_bypasses==(enabled?1u:0u));
        if(recorded)assert(sealed.replay_merged_batches-before.replay_merged_batches==(enabled?1u:0u));
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());uint8_t got[4];
            assert(rgds_gles_read_top(80,120,got)&&!memcmp(got,tex,4));
            assert(rgds_gles_read_top(240,120,got)&&!memcmp(got,tex,4));
        }
        rgds_gles_record_abort();
    }
    puts("PASS: P2 1x1 exact point/three-point/mid-texel equivalence, 3/4 taps to 1, both units, all wraps, all poses");
}

/* Independent exact 1D oracle: all 32 fractions, negative and
 * positive tile coordinates, repeat/mirror/clamp, both orientations,
 * both units and the original four-tap center flag. */
static int wrap4(int x,int mode){
    if(mode==2)return x<0?0:x>3?3:x;
    if(mode==1&&(x&4))x=~x;
    return x&3;
}
static void test_p2_strip_filter(void){
    enum{N=128};
    static uint8_t tex[]={0,255,17,3, 255,9,0,255, 111,0,239,127, 15,191,128,129};
    float v[39*N],alt[24*N];
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned id=api->new_texture();
    for(int axis=0;axis<2;axis++){
        api->select_texture(0,id);api->upload_texture(tex,axis?1:4,axis?4:1);
        for(unsigned tile=0;tile<2;tile++)for(int wrap_mode=0;wrap_mode<3;wrap_mode++)for(int mid=0;mid<2;mid++){
            for(int i=0;i<N;i++){
                int pos=i/32-1,frac=i&31,other=(i*7)&31;
                int x=10+19*(i%16),y=12+28*(i/16);
                float a=(pos+.5f+frac/32.f)/4.f,b=-1.5f+other/32.f;
                vertices(v+39*i,.034f,2.f*x/320.f-1.f,0,axis?b:a,axis?a:b,1,1,1,1);
                for(int j=0;j<3;j++){
                    float *q=v+39*i+13*j;q[1]+=2.f*y/240.f-1.f;
                    memcpy(alt+24*i+8*j,q,4*sizeof(float));memcpy(alt+24*i+8*j+4,q,4*sizeof(float));
                }
            }
            for(int recorded=0;recorded<2;recorded++){
                struct RgdsRenderStats before=rgds_gles_stats();
                if(recorded)assert(rgds_gles_record_begin());
                api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
                api->set_zmode_decal(false);api->set_use_alpha(false);
                api->select_texture(tile,id);api->set_sampler_parameters(tile,true,wrap_mode,wrap_mode);
                unsigned src=tile?CCS_TEX1:CCS_TEX0;
                use(direct(src,src),RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|
                    (tile?SHADER_OPT_TEX1:SHADER_OPT_TEX0)|(mid?RGDS_SHADER_OPT_MID_TEXEL:0));
                if(recorded){assert(rgds_gles_record_batch(v,alt,N*3));assert(rgds_gles_record_seal());}
                else api->draw_triangles(v,N*39,N);
                struct RgdsRenderStats after=rgds_gles_stats();
                assert(after.strip_filter_batches-before.strip_filter_batches==
                    ((RGDS_P2_STRIP_FILTER&&RGDS_P2_CC9_SPECIALIZE&&RGDS_P2_BYTE_TEXTURES)?1u:0u));
                for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
                    if(recorded)assert(rgds_gles_draw_recorded(pose));
                    assert(rgds_gles_finish_top());
                    for(int i=0;i<N;i++){
                        int pos=i/32-1,frac=i&31,x=10+19*(i%16),y=12+28*(i/16);
                        uint8_t want[4],got[4];
                        for(int ch=0;ch<4;ch++){
                            int a=tex[4*wrap4(pos,wrap_mode)+ch],b=tex[4*wrap4(pos+1,wrap_mode)+ch];
                            want[ch]=(uint8_t)(((32-frac)*a+frac*b+16)>>5);
                        }
                        assert(rgds_gles_read_top(x,y,got));
                        if(memcmp(got,want,4)){fprintf(stderr,"P2 strip axis=%d tile=%u wrap=%d mid=%d frac=%d pose=%u\n",
                            axis,tile,wrap_mode,mid,frac,pose);abort();}
                    }
                }
                rgds_gles_record_abort();
            }
        }
    }
    puts("PASS: P2 exact two-tap strip filtering, 128 coordinates x 2 orientations x 2 units x 3 wraps x 2 mid modes, RGBA");
}

/* Identical storage, two simultaneous RDP tile samplers. The former
 * GL texture-owned wrap forced both units to use the last wrap set. */
static void test_two_tile_samplers(void){
    const uint8_t tex[]={255,0,0,255,0,255,0,255};
    unsigned id=api->new_texture();
    uint64_t k=source(0,0,0,CCS_TEX0)|source(0,0,2,CCS_1)|source(0,0,3,CCS_TEX1)|
        source(0,1,3,CCS_1)|source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);
    float v[39],alt[24];
    api->select_texture(0,id);api->set_sampler_parameters(0,false,0,2);
    api->upload_texture((uint8_t*)tex,2,1);
    api->select_texture(1,id);api->set_sampler_parameters(1,false,2,2);
    api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    use(k,SHADER_OPT_TEX0|SHADER_OPT_TEX1);
    api->start_frame();
    vertices(v,.75f,0,0,1.25f,.5f,1,1,1,1);
    api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());expect_px(160,120,255,255,0);
    /* Only tile 1 changes filter. Keep tile 0 repeat and point. */
    api->set_sampler_parameters(1,true,2,2);
    for(int i=0;i<3;i++)v[13*i+6]=.5f;
    api->start_frame();api->draw_triangles(v,39,1);
    assert(rgds_gles_finish_top());expect_px(160,120,255,128,0);
    assert(rgds_gles_record_begin());api->start_frame();
    for(int i=0;i<3;i++){memcpy(alt+i*8,v+i*13,4*sizeof(float));memcpy(alt+i*8+4,v+i*13,4*sizeof(float));}
    assert(rgds_gles_record_batch(v,alt,3));
    /* A later logical sampler change cannot mutate the sealed draw. */
    api->set_sampler_parameters(0,false,2,2);
    api->set_sampler_parameters(1,false,2,2);
    assert(rgds_gles_record_seal());
    for(unsigned pose=1;pose<=3;pose++){
        assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
        expect_px(160,120,255,128,0);
        assert(rgds_gles_compose(320,480));
    }
    api->start_frame();
    for(int i=0;i<3;i++)v[13*i+6]=1.25f;
    api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());expect_px(160,120,0,255,0);
    puts("PASS: same texture, simultaneous independent repeat/clamp and point/3-point samplers, immutable replay");
    /* Four input batches: different generation, different sampler,
     * different UV bits, exact matching raw coordinates. These are
     * nested opportunities, not executed texture sample counts. */
    unsigned other=api->new_texture();api->select_texture(1,other);api->upload_texture((uint8_t*)tex,2,1);
    rgds_gles_record_abort();assert(rgds_gles_record_begin());api->start_frame();
    api->select_texture(0,id);api->set_sampler_parameters(0,false,2,2);
    api->select_texture(1,other);api->set_sampler_parameters(1,false,2,2);
    struct RgdsRenderStats before=rgds_gles_stats();
    for(unsigned stage=0;stage<4;stage++){
        if(stage){api->select_texture(1,id);api->set_sampler_parameters(1,false,stage==1?0:2,2);}
        vertices(v,.14f,-.75f+.5f*stage,0,.25f,.5f,1,1,1,1);
        if(stage==2)for(int i=0;i<3;i++)v[i*13+6]=.75f;
        for(int i=0;i<3;i++){memcpy(alt+i*8,v+i*13,16);memcpy(alt+i*8+4,v+i*13,16);}
        assert(rgds_gles_record_batch(v,alt,3));
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.work.dual_record_batches-before.work.dual_record_batches==4);
    assert(after.work.same_generation_batches-before.work.same_generation_batches==3);
    assert(after.work.same_sampler_batches-before.work.same_sampler_batches==2);
    assert(after.work.same_uv_batches-before.work.same_uv_batches==1);
    assert(after.work.same_uv_triangles-before.work.same_uv_triangles==1);
    assert(rgds_gles_record_seal());
    for(unsigned pose=1;pose<=3;pose++)assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
    assert(rgds_gles_stats().work.dual_record_batches==after.work.dual_record_batches);
    rgds_gles_record_abort();
    puts("PASS: P2.6.6 same-generation/sampler/UV opportunity census, no sampling or state change");
}


static RgdsGetProc real_get;
static void (*real_gen)(GLsizei,GLuint*);
static void (*real_delete)(GLsizei,const GLuint*);
static void (*real_image)(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
static GLenum (*real_error)(void);
static void (*real_subimage)(GLenum,GLint,GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,const void*);
static unsigned inject_subimage;
static void counted_subimage(GLenum t,GLint l,GLint x,GLint y,GLsizei w,GLsizei h,GLenum fmt,GLenum type,const void *data);
static unsigned texture_names,generated,deleted,inject_gen,inject_image;
static unsigned framebuffer_names,inject_fbo,inject_incomplete;
static GLenum injected_error;
static GLenum (*real_check_fbo)(GLenum);
static GLenum counted_check_fbo(GLenum target){
    if(inject_incomplete){inject_incomplete=0;return GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT;}
    return real_check_fbo(target);
}
static void (*real_gen_fbo)(GLsizei,GLuint*);
static void (*real_delete_fbo)(GLsizei,const GLuint*);
static void counted_gen_fbo(GLsizei n,GLuint *ids){
    if(inject_fbo){inject_fbo=0;memset(ids,0,(size_t)n*sizeof(*ids));injected_error=0x0505;return;}
    real_gen_fbo(n,ids);
    for(GLsizei i=0;i<n;i++)if(ids[i])framebuffer_names++;
}
static void counted_delete_fbo(GLsizei n,const GLuint *ids){
    for(GLsizei i=0;i<n;i++)if(ids[i]){assert(framebuffer_names);framebuffer_names--;}
    real_delete_fbo(n,ids);
}
static void counted_gen(GLsizei n,GLuint *ids){
    if(inject_gen&&!--inject_gen){memset(ids,0,(size_t)n*sizeof(*ids));injected_error=0x0505;return;}
    real_gen(n,ids);for(GLsizei i=0;i<n;i++)if(ids[i]){texture_names++;generated++;}
}
static void counted_delete(GLsizei n,const GLuint *ids){
    for(GLsizei i=0;i<n;i++)if(ids[i]){assert(texture_names);texture_names--;deleted++;}
    real_delete(n,ids);
}
static void counted_image(GLenum t,GLint l,GLint internal,GLsizei w,GLsizei h,GLint border,GLenum fmt,GLenum type,const void *data){
    if(inject_image&&!--inject_image){injected_error=0x0505;return;}
    real_image(t,l,internal,w,h,border,fmt,type,data);
}
static void counted_subimage(GLenum t,GLint l,GLint x,GLint y,GLsizei w,GLsizei h,GLenum fmt,GLenum type,const void *data){
    if(inject_subimage){inject_subimage=0;injected_error=0x0505;return;}
    real_subimage(t,l,x,y,w,h,fmt,type,data);
}
static unsigned persistent_errors;
static GLenum counted_error(void){
    if(persistent_errors){--persistent_errors;return 0x0502;}
    if(injected_error){GLenum e=injected_error;injected_error=0;return e;}
    return real_error();
}
static void *counted_get(const char *name){
    void *p=real_get(name);
#define WRAP(n,real,wrapper) if(!strcmp(name,n)){memcpy(&real,&p,sizeof p);__typeof__(&wrapper) fn=&wrapper;memcpy(&p,&fn,sizeof p);return p;}
    WRAP("glGenTextures",real_gen,counted_gen)
    WRAP("glDeleteTextures",real_delete,counted_delete)
    WRAP("glTexImage2D",real_image,counted_image)
    WRAP("glTexSubImage2D",real_subimage,counted_subimage)
    WRAP("glGetError",real_error,counted_error)
    WRAP("glGenFramebuffers",real_gen_fbo,counted_gen_fbo)
    WRAP("glCheckFramebufferStatus",real_check_fbo,counted_check_fbo)
    WRAP("glDeleteFramebuffers",real_delete_fbo,counted_delete_fbo)
#undef WRAP
    return p;
}
/* The donor may conservatively flag a texture that the linked
 * combiner does not sample. It is still validated, but must not force
 * an allocation of an immutable generation. Later live references
 * in the same record must retain their exact generations as before. */
static void test_p2_live_samplers(void){
    float v[39];uint8_t red[]={255,0,0,255},green[]={0,255,0,255},blue[]={0,0,255,255};
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned id=api->new_texture();
    api->select_texture(0,id);api->upload_texture(red,1,1);
    unsigned base=texture_names;
    struct RgdsRenderStats before=rgds_gles_stats();
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(false);api->set_depth_mask(false);api->set_zmode_decal(false);
    api->set_use_alpha(false);api->set_sampler_parameters(0,false,2,2);
    use(direct(CCS_SHADE,CCS_1),SHADER_OPT_TEX0|RGDS_SHADER_OPT_CC9);
    record_triangle(v,-.75f,.5f);
    api->upload_texture(green,1,1);
    assert(texture_names==base+(RGDS_P2_LIVE_SAMPLERS?0u:1u));
    record_triangle(v,-.25f,.5f);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0|RGDS_SHADER_OPT_CC9);
    record_triangle(v,.25f,.5f);
    api->upload_texture(blue,1,1);
    assert(texture_names==base+(RGDS_P2_LIVE_SAMPLERS?1u:2u));
    record_triangle(v,.75f,.5f);
    assert(rgds_gles_record_seal());
    api->upload_texture(red,1,1);
    assert(texture_names==base+(RGDS_P2_LIVE_SAMPLERS?2u:3u));
    struct RgdsRenderStats sealed=rgds_gles_stats();
    assert(sealed.work.texture_uploads-before.work.texture_uploads==3);
    assert(sealed.work.texture_bytes-before.work.texture_bytes==12);
    assert(sealed.work.texture_renames-before.work.texture_renames==(RGDS_P2_LIVE_SAMPLERS?2u:3u));
    assert(sealed.work.texture_images-before.work.texture_images==(RGDS_P2_LIVE_SAMPLERS?2u:3u));
    assert(sealed.work.texture_subimages-before.work.texture_subimages==(RGDS_P2_LIVE_SAMPLERS?1u:0u));
    assert(sealed.dead_sampler_batches-before.dead_sampler_batches==(RGDS_P2_LIVE_SAMPLERS?2u:0u));
    assert(sealed.replay_merged_batches-before.replay_merged_batches==(RGDS_P2_LIVE_SAMPLERS?1u:0u));
    for(unsigned pose=1;pose<=3;pose++){
        assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
        expect_px(40,120,255,255,255);expect_px(120,120,255,255,255);
        expect_px(200,120,0,255,0);expect_px(280,120,0,0,255);
    }
    rgds_gles_record_abort();assert(texture_names==base);
    puts("PASS: P2 linked-out sampler skips dead generation, live green/blue generations immutable, adjacent merge");
}

static void test_texture_lifetime(void){
    float v[39];
    const uint8_t red[]={255,0,0,255},green[]={0,255,0,255},blue[]={0,0,255,255};
    unsigned id=api->new_texture();
    api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0);
    assert(rgds_gles_record_begin());rgds_gles_record_abort();
    unsigned base=texture_names;
    unsigned initial_generated=generated,initial_deleted=deleted;
    struct RgdsRenderStats before=rgds_gles_stats();
    for(unsigned i=0;i<1200;i++){
        assert(rgds_gles_record_begin()&&texture_names==base);
        api->start_frame();api->select_texture(0,id);api->set_sampler_parameters(0,false,2,2);
        api->upload_texture((uint8_t*)red,1,1);record_triangle(v,-.5f,.5f);
        api->upload_texture((uint8_t*)green,1,1);record_triangle(v,.5f,.5f);
        assert(rgds_gles_record_seal()&&texture_names==base+1);
        /* Upload after sealing must not mutate the recorded green texture. */
        api->upload_texture((uint8_t*)blue,1,1);assert(texture_names==base+2);
        for(unsigned pose=1;pose<=3;pose++){
            assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
            if(i%50==0||i==1199){expect_px(80,120,255,0,0);expect_px(240,120,0,255,0);}
        }
    }
    rgds_gles_record_abort();
    assert(texture_names==base&&generated-initial_generated==2400&&deleted-initial_deleted==2400);
    assert(rgds_gles_stats().replay_pose_draws-before.replay_pose_draws==3600);
    static _Alignas(8) uint16_t preview[64*112];
    assert(rgds_gles_request_preview(preview,64,112));
    assert(rgds_gles_record_begin());api->start_frame();
    api->upload_texture((uint8_t*)red,1,1);record_triangle(v,0,.5f);
    api->upload_texture((uint8_t*)green,1,1);
    rgds_gles_record_abort();assert(texture_names==base&&!rgds_gles_preview_pending());
    assert(!rgds_gles_draw_recorded(3));
    puts("PASS: 1200 records, 3600 poses, 2400 retired GL texture names released, sealed replay immutable and abort cleanup");
}
/* Explicitly opt in after the normal and reference paths ran unchanged.
 * Verify exact generations, cross-record reuse only, large rejection,
 * cleanup and failed subimage publication. */
static void test_experimental_retired_pool(void){
    assert(texture_names==0&&setenv("RGDS_P2_EXPERIMENTAL_RETIRED_POOL","1",1)==0);
    assert(rgds_gles_open(counted_get));
    uint8_t red[]={255,0,0,255},green[]={0,255,0,255},blue[]={0,0,255,255};
    float v[39];unsigned id=api->new_texture(),base=texture_names;
    api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0);
    for(unsigned iteration=0;iteration<3;iteration++){
        assert(rgds_gles_record_begin());
        api->start_frame();api->select_texture(0,id);api->set_sampler_parameters(0,false,2,2);
        api->upload_texture(red,1,1);record_triangle(v,-.5f,.5f);
        api->upload_texture(green,1,1);record_triangle(v,.5f,.5f);
        assert(rgds_gles_record_seal());
        api->upload_texture(blue,1,1);
        assert(texture_names==base+2);
        for(unsigned pose=1;pose<=3;pose++){
            assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
            expect_px(80,120,255,0,0);expect_px(240,120,0,255,0);
        }
    }
    struct RgdsRenderStats reused=rgds_gles_stats();
    assert(reused.work.texture_pool_retained==4&&reused.work.texture_pool_reuses==4);
    assert(reused.work.texture_pool_reuse_bytes==16&&reused.work.texture_same_size_renames==6);
    rgds_gles_record_abort();assert(texture_names==base);
    /* 257*256*4 exceeds the complete pool payload budget. */
    uint8_t *large=calloc(257u*256u,4);assert(large);
    assert(rgds_gles_record_begin());api->start_frame();
    api->select_texture(0,id);api->upload_texture(large,257,256);record_triangle(v,0,.5f);
    api->upload_texture(red,1,1);free(large);
    assert(rgds_gles_record_seal()&&texture_names==base+1);
    assert(rgds_gles_record_begin()&&texture_names==base);
    assert(rgds_gles_stats().work.texture_pool_retained==4);
    rgds_gles_record_abort();
    /* Leave one retired 1x1 image in the pool; abort drains it. */
    assert(rgds_gles_record_begin());api->start_frame();
    api->select_texture(0,id);record_triangle(v,0,.5f);
    api->upload_texture(green,1,1);assert(rgds_gles_record_seal());
    assert(rgds_gles_record_begin()&&texture_names==base+1);
    rgds_gles_record_abort();assert(texture_names==base);
    /* On a failed reuse, discard the borrowed name and keep the
     * previously published slot. The record must fail, not leak. */
    assert(rgds_gles_record_begin());api->start_frame();
    api->select_texture(0,id);record_triangle(v,0,.5f);
    api->upload_texture(blue,1,1);assert(rgds_gles_record_seal());
    assert(rgds_gles_record_begin()&&texture_names==base+1);
    api->start_frame();record_triangle(v,0,.5f);
    inject_subimage=1;api->upload_texture(red,1,1);
    assert(!inject_subimage&&texture_names==base&&strstr(rgds_gles_error(),"texture upload"));
    assert(!rgds_gles_record_seal()&&!rgds_gles_draw_recorded(3));
    rgds_gles_close();assert(texture_names==0&&framebuffer_names==0&&generated==deleted);
    assert(unsetenv("RGDS_P2_EXPERIMENTAL_RETIRED_POOL")==0);
    puts("PASS: opt-in retired texture storage, exact 9 poses, bounded payload, abort and failed reuse cleanup");
}
static void test_texture_allocation_failures(void){
    uint8_t rgba[]={1,2,3,255};float v[39];
    assert(texture_names==0&&rgds_gles_open(counted_get));
    unsigned base=texture_names,base_fbo=framebuffer_names;
    assert(rgds_gles_probe_top());
    /* Exhaust the allocation stages, including zero object names
     * and the second texture. No attachment to framebuffer zero,
     * no leaked name, no stale GL error, no cached partial target. */
    for(unsigned fault=0;fault<6;fault++){
        switch(fault){
        case 0:inject_gen=1;break;
        case 1:inject_image=1;break;
        case 2:inject_gen=2;break;
        case 3:inject_image=2;break;
        case 4:inject_fbo=1;break;
        case 5:inject_incomplete=1;break;
        }
        assert(!rgds_gles_prepare_resolution(1,480,360));
        assert(!inject_gen&&!inject_image&&!inject_fbo&&!inject_incomplete);
        assert(texture_names==base&&framebuffer_names==base_fbo&&!rgds_gles_error()[0]);
        assert(counted_error()==GL_NO_ERROR);
        rgds_gles_select_resolution(1);
        assert(rgds_gles_compose(320,480));
    }
    rgds_gles_select_resolution(1); /* rejected target never becomes live */
    float tri[39];
    assert(rgds_gles_record_begin());
    assert(!rgds_gles_record_begin()); /* never silently replace an active record */
    api->start_frame();
    api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    use(direct(CCS_SHADE,CCS_1),0);
    vertices(tri,.8f,0,0,0,0,1,0,0,1);
    float tri_alt[24];
    for(int i=0;i<3;i++){
        memcpy(tri_alt+8*i,tri+13*i,4*sizeof(float));
        memcpy(tri_alt+8*i+4,tri+13*i,4*sizeof(float));
    }
    assert(rgds_gles_record_batch(tri,tri_alt,3)&&rgds_gles_record_seal());
    assert(rgds_gles_draw_recorded(3)&&rgds_gles_finish_top());
    expect_px(160,120,255,0,0);
    rgds_gles_record_abort();
    assert(rgds_gles_prepare_resolution(1,480,360));
    assert(texture_names==base+2&&framebuffer_names==base_fbo+1);
    base=texture_names;
    inject_gen=1;assert(api->new_texture()==UINT32_MAX&&texture_names==base);
    assert(strstr(rgds_gles_error(),"texture"));
    rgds_gles_close();assert(texture_names==0);
    assert(rgds_gles_open(counted_get));unsigned id=api->new_texture();
    api->select_texture(0,id);api->upload_texture(rgba,1,1);
    assert(rgds_gles_record_begin());api->start_frame();use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0);
    record_triangle(v,0,.5f);base=texture_names;
    inject_image=1;api->upload_texture(rgba,1,1);
    assert(texture_names==base&&strstr(rgds_gles_error(),"texture upload"));
    assert(!rgds_gles_record_seal()&&!rgds_gles_draw_recorded(3));
    rgds_gles_close();assert(texture_names==0&&generated==deleted);
    puts("PASS: six target allocation rollback stages, active record guard, texture OOM, no failed texture/FBO publication or leak");
}

/* Real GLES regression: two near-coplanar sloped triangles. The second
 * is 0.0042 NDC Z farther away; one pixel of slope is too little, two
 * canonical pixels are enough. A nearer occluder must still win.
 * No write to the canonical depth attachment by the corrected decal. */
static void path_plane(float v[39],float delta,float r,float g,float b){
    vertices(v,.9f,0,0,0,0,r,g,b,1);
    v[2]=-.4f+delta;v[15]=.4f+delta;v[28]=delta;
}
static void path_emit(float v[39],int recording){
    if(recording){
        float alt[24];
        for(int i=0;i<3;i++){
            memcpy(alt+i*8,v+i*13,4*sizeof(float));
            memcpy(alt+i*8+4,v+i*13,4*sizeof(float));
        }
        assert(rgds_gles_record_batch(v,alt,3));
    }else api->draw_triangles(v,39,1);
}
static void path_scene(int recording,int decal,int write){
    float v[39];
    api->start_frame();api->set_depth_test(true);api->set_depth_mask(true);
    api->set_zmode_decal(false);api->set_use_alpha(false);
    use(direct(CCS_SHADE,CCS_1),0);
    path_plane(v,0,0,1,0);path_emit(v,recording);
    vertices(v,.16f,.4f,-.8f,0,0,0,0,1,1);path_emit(v,recording);
    api->set_depth_mask(write!=0);api->set_zmode_decal(decal!=0);
    path_plane(v,.0042f,1,0,0);path_emit(v,recording);
    /* A normal farther triangle must not inherit decal tolerance. */
    api->set_zmode_decal(false);api->set_depth_mask(false);
    path_plane(v,.0042f,1,1,0);path_emit(v,recording);
}

/* P1.9.5: expose the actual semantic gap, not a claim of RDP parity.
 * ParaLLEl-RDP 1cecd042 parallel-rdp/shaders/depth_test.h: DEC requires
 * farther && nearer && !max_z. GLideN64 a04081a uses the same predicate
 * in ShaderN64DepthCompare. Miyoo 2a7f379 uses one-sided tolerance.
 * Choose depths far apart compared with effective DZ, so neither
 * compressed-Z rounding nor polygon slope changes the classifications.
 * Bits: detached front, coincident, detached behind, clear depth. */
static void p195_decal_scene(int recorded){
    float v[39];
    api->start_frame();
    api->set_depth_test(true);api->set_depth_mask(true);
    api->set_zmode_decal(false);api->set_use_alpha(false);
    use(direct(CCS_SHADE,CCS_1),0);
    for(int i=0;i<3;i++){
        vertices(v,.18f,-.75f+.5f*i,0,0,0,0,1,0,1);
        path_emit(v,recorded);
    }
    api->set_depth_mask(false);api->set_zmode_decal(true);
    const float z[4]={-.5f,0,.5f,-.5f};
    for(int i=0;i<4;i++){
        vertices(v,.18f,-.75f+.5f*i,z[i],0,0,1,0,0,1);
        path_emit(v,recorded);
    }
}
static unsigned p195_decal_pixels(void){
    unsigned mask=0;
    for(int i=0;i<4;i++){
        uint8_t p[4];
        assert(rgds_gles_read_top(40+80*i,120,p));
        if(p[0]>250&&p[1]<3&&p[2]<3)mask|=1u<<i;
        else if(i<3)assert(p[0]<3&&p[1]>250&&p[2]<3);
        else assert(p[0]<3&&p[1]<3&&p[2]<3);
    }
    return mask;
}
static void test_p195_decal_reference_gap(void){
    const int z[4]={0x10000,0x20000,0x30000,0x10000};
    const int effective_dz=128; /* test input, not a hardware calibration */
    unsigned oracle=0,miyoo=0;
    for(int i=0;i<4;i++){
        int mem=i==3?0x3ffff:0x20000;
        if(z[i]+effective_dz>=mem&&z[i]-effective_dz<=mem&&mem!=0x3ffff)
            oracle|=1u<<i;
        if(z[i]<=mem+effective_dz)miyoo|=1u<<i;
    }
    assert(oracle==2u&&miyoo==11u);
    rgds_gles_select_resolution(0);
    for(int option=0;option<=1;option++){
        rgds_gles_set_vanishing_paths(option);
        p195_decal_scene(0);
        assert(rgds_gles_finish_top());
        unsigned direct_mask=p195_decal_pixels();
        /* Require the two-sided/no-clear classification for the new
         * candidate, and retain the reproduced legacy result in A/B. */
        assert(direct_mask==(RGDS_P195_DECAL_COMPARE_ENABLED?oracle:miyoo));
        printf("P1.9.5 DEC reference: option=%d RDP=0x%x Miyoo=0x%x GLES=0x%x UNRESOLVED=0x%x\n",
               option,oracle,miyoo,direct_mask,direct_mask^oracle);
        assert(rgds_gles_record_begin());
        p195_decal_scene(1);
        assert(rgds_gles_record_seal());
        for(unsigned pose=1;pose<=3;pose++){
            assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
            assert(p195_decal_pixels()==direct_mask);
        }
    }
    rgds_gles_set_vanishing_paths(0);
    api->set_zmode_decal(false);
    puts("PASS: DEC reference classifications (not full RDP DZ parity); direct and three replay poses agree");
}


/* Enter, leave, and re-enter the color-only target around actual depth
 * writes. The second decal must see the new depth, not a stale image.
 * An alpha-tested decal cannot change color or stored depth. */
static void test_p195_decal_target_order(void){
    for(int recorded=0;recorded<2;recorded++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(true);api->set_depth_mask(true);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        float v[39];
        use(direct(CCS_SHADE,CCS_1),0);
        vertices(v,.8f,0,0,0,0,0,1,0,1);path_emit(v,recorded);
        api->set_depth_mask(false);api->set_zmode_decal(true);
        vertices(v,.8f,0,0,0,0,1,0,0,1);path_emit(v,recorded);
        api->set_zmode_decal(false);api->set_depth_mask(true);
        vertices(v,.8f,0,-.5f,0,0,0,0,1,1);path_emit(v,recorded);
        api->set_depth_mask(false);api->set_zmode_decal(true);
        vertices(v,.8f,0,0,0,0,1,1,0,1);path_emit(v,recorded);
        use(direct(CCS_SHADE,CCS_SHADEA),SHADER_OPT_ALPHA|RGDS_SHADER_OPT_COVERAGE32);
        vertices(v,.8f,0,-.5f,0,0,1,1,0,0);path_emit(v,recorded);
        use(direct(CCS_SHADE,CCS_1),0);
        vertices(v,.8f,0,-.5f,0,0,0,1,1,1);path_emit(v,recorded);
        api->set_zmode_decal(false);
        vertices(v,.8f,0,0,0,0,1,0,1,1);path_emit(v,recorded);
        if(recorded)assert(rgds_gles_record_seal());
        struct RgdsRenderStats before=rgds_gles_stats();
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());expect_px(160,120,0,255,255);
        }
        Port3ds_RequestDepth();int w,h;
        const uint32_t *depth=Port3ds_GetDepth(&w,&h);
        assert(depth&&w==320&&h==240&&depth[120*w+160]>=0x3ffffeu&&depth[120*w+160]<=0x400002u);
        struct RgdsRenderStats after=rgds_gles_stats();
        if(RGDS_P195_DECAL_COMPARE_ENABLED&&recorded)
            assert(after.decal_target_entries-before.decal_target_entries==6);
        assert(after.depth_readbacks-before.depth_readbacks==1);
    }
    api->set_depth_mask(false);api->set_zmode_decal(false);
    puts("PASS: DEC ordered target transitions, fresh depth, alpha test and unchanged canonical Z");
}

/* Alternate all fixed targets (including equipment preview) and repeat
 * the same workload warm. Persistent aliases borrow color only and must
 * never reattach or revalidate after their first successful creation.
 * Check real color/depth, preview packing, upper composition and actual
 * READ/DRAW bindings before/after an explicit canonical capture. */
static void test_p2_fbo_lifetime(RgdsGetProc get){
    static const int sizes[4][2]={{320,240},{480,360},{640,480},{1024,768}};
    static _Alignas(8) uint16_t equipment[64*112];
    static uint8_t image[320*240*4],lower[320*240*4];
    float v[39];size_t bytes=0;
    typedef void (*Get)(GLenum,GLint*);
    Get getint;void *p=get("glGetIntegerv");memcpy(&getint,&p,sizeof p);
    GLint canonical=0;
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    rgds_gles_set_presentation_filter(0,0);rgds_gles_set_menu_visible(0);
    for(size_t i=0;i<sizeof lower;i+=4){
        lower[i]=23;lower[i+1]=67;lower[i+2]=101;lower[i+3]=255;
    }
    assert(rgds_gles_bottom(lower));
    struct RgdsRenderStats warmed={0};
    unsigned warmed_names=0;
    for(int round=0;round<2;round++){
        for(int preset=0;preset<4;preset++){
            rgds_gles_record_abort();assert(rgds_gles_prepare_resolution(preset,sizes[preset][0],sizes[preset][1]));
            rgds_gles_select_resolution(preset);
            memset(equipment,0x5a,sizeof equipment);
            assert(rgds_gles_request_preview(equipment,64,112));
            assert(rgds_gles_record_begin());api->start_frame();
            api->set_depth_test(true);api->set_depth_mask(true);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            use(direct(CCS_SHADE,CCS_1),0);
            vertices(v,1,0,0,0,0,0,1,0,1);
            const float pos[3][2]={{-1,-1},{3,-1},{-1,3}};
            for(int j=0;j<3;j++){v[j*13]=pos[j][0];v[j*13+1]=pos[j][1];}
            path_emit(v,1);
            api->set_depth_mask(false);api->set_zmode_decal(true);
            for(int j=0;j<3;j++){v[j*13+8]=1;v[j*13+9]=0;}
            path_emit(v,1);
            assert(rgds_gles_record_target(equipment,64));
            api->set_depth_mask(true);api->set_zmode_decal(false);
            for(int j=0;j<3;j++){v[j*13+8]=0;v[j*13+10]=1;}
            path_emit(v,1);
            api->set_depth_mask(false);api->set_zmode_decal(true);
            for(int j=0;j<3;j++){v[j*13+8]=1;v[j*13+9]=1;v[j*13+10]=0;}
            path_emit(v,1);
            /* Last batch is preview, so the canonical read/return path
             * must work even when no main draw follows the preview. */
            assert(rgds_gles_record_seal());
            struct RgdsRenderStats before=rgds_gles_stats();
            for(unsigned pose=1;pose<=3;pose++){
                assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
                GLint draw_fb,read_fb;
                getint(GL_DRAW_FRAMEBUFFER_BINDING,&draw_fb);getint(GL_READ_FRAMEBUFFER_BINDING,&read_fb);
                assert(draw_fb==read_fb&&draw_fb!=0);
                if(!preset)canonical=draw_fb;
                else if(canonical)assert((draw_fb!=canonical)==!!RGDS_P2_REPLAY_FBO);
                if(pose==3){
                    assert(rgds_gles_debug_capture_top(image,sizeof image));
                    for(size_t i=0;i<sizeof image;i+=4)
                        assert(image[i]==255&&image[i+1]==0&&image[i+2]==0&&image[i+3]==255);
                    Port3ds_RequestDepth();
                    const uint32_t *z=Port3ds_GetDepth(NULL,NULL);
                    assert(z&&z[120*320+160]>=0x7ffffeu&&z[120*320+160]<=0x800002u);
                    GLint after_draw,after_read;
                    getint(GL_DRAW_FRAMEBUFFER_BINDING,&after_draw);getint(GL_READ_FRAMEBUFFER_BINDING,&after_read);
                    assert(after_draw==draw_fb&&after_read==read_fb);
                }else{
                    assert(!rgds_gles_take_preview(&bytes)&&!bytes&&equipment[0]==0x5a5a);
                }
                assert(rgds_gles_compose(320,480));
                expect_default(get,160,360,255,0,0);expect_default(get,160,120,23,67,101);
            }
            assert(rgds_gles_take_preview(&bytes)==equipment&&bytes==sizeof equipment);
            for(unsigned i=0;i<64*112;i++)assert(equipment[i]==0xffc1);
            struct RgdsRenderStats after=rgds_gles_stats();
            assert(after.decal_target_entries-before.decal_target_entries==(preset?5u:4u));
            assert(after.decal_target_exits-before.decal_target_exits==(preset?5u:4u));
            assert(after.replay_canonical_bind_skips-before.replay_canonical_bind_skips==
                (RGDS_P2_REPLAY_FBO?(preset?3u:2u):0u));
        }
        struct RgdsRenderStats after=rgds_gles_stats();
        if(round==0){
            warmed=after;warmed_names=framebuffer_names;
            if(RGDS_P2_DECAL_ALIASES)assert(after.decal_alias_creates==5u);
        }else{
            assert(framebuffer_names==warmed_names);
            assert(after.decal_attachment_updates>=warmed.decal_attachment_updates);
            assert(after.decal_attachment_updates-warmed.decal_attachment_updates==
                after.decal_completeness_checks-warmed.decal_completeness_checks);
            if(RGDS_P2_DECAL_ALIASES)
                assert(after.decal_attachment_updates==warmed.decal_attachment_updates&&
                    after.decal_alias_creates==warmed.decal_alias_creates);
            else assert(after.decal_attachment_updates>warmed.decal_attachment_updates);
        }
    }
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    api->set_zmode_decal(false);api->set_depth_mask(false);api->set_depth_test(false);
    puts("PASS: P2.5.4/5 all five decal targets, warm reuse, exact RGBA/D24/preview, explicit bindings, no redundant canonical activation");
}

static void test_vanishing_paths(RgdsGetProc get){
    static const int sizes[][2]={{320,240},{480,360},{640,480},{1024,768}};
    int dw=0,dh=0;
    uint32_t canonical_depth;
    rgds_gles_select_resolution(0);
    rgds_gles_set_vanishing_paths(0);
    path_scene(0,1,0);assert(rgds_gles_finish_top());
    expect_px(160,120,0,255,0);expect_px(224,120,0,0,255);
    Port3ds_RequestDepth();const uint32_t* depth=Port3ds_GetDepth(&dw,&dh);
    assert(depth&&dw==320&&dh==240);canonical_depth=depth[120*dw+160];
    rgds_gles_set_vanishing_paths(1);
    path_scene(0,1,0);assert(rgds_gles_finish_top());
    expect_px(160,120,255,0,0);expect_px(224,120,0,0,255);
    Port3ds_RequestDepth();depth=Port3ds_GetDepth(&dw,&dh);
    assert(depth&&depth[120*dw+160]==canonical_depth);
    path_scene(0,0,0);assert(rgds_gles_finish_top());expect_px(160,120,0,255,0);
    path_scene(0,1,1);assert(rgds_gles_finish_top());expect_px(160,120,0,255,0);
    for(int enabled=0;enabled<=1;enabled++){
        rgds_gles_set_vanishing_paths(enabled);
        assert(rgds_gles_record_begin());path_scene(1,1,0);
        assert(rgds_gles_record_seal());
        struct RgdsRenderStats before=rgds_gles_stats();
        /* The immutable recording must keep its original policy even
         * when the live menu setting changes before presentation. */
        rgds_gles_set_vanishing_paths(!enabled);
        for(int preset=0;preset<4;preset++){
            assert(rgds_gles_prepare_resolution(preset,sizes[preset][0],sizes[preset][1]));
            rgds_gles_select_resolution(preset);
            for(unsigned pose=1;pose<=3;pose++){
                assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
                assert(rgds_gles_compose(320,480));
                expect_default(get,160,360,enabled?255:0,enabled?0:255,0);
                expect_default(get,224,360,0,0,255);
                if(pose==3){
                    expect_px(160,120,enabled?255:0,enabled?0:255,0);
                    Port3ds_RequestDepth();depth=Port3ds_GetDepth(&dw,&dh);
                    assert(depth&&depth[120*dw+160]==canonical_depth);
                }
            }
        }
        struct RgdsRenderStats after=rgds_gles_stats();
        /* 12 poses plus one extra presentation replay at each of the
         * three higher resolutions. Ground and occluder merge: three
         * ordered batches containing four triangles per replay. */
        assert(after.draws-before.draws==15*3);
        assert(after.triangles-before.triangles==15*4);
    }
    rgds_gles_select_resolution(0);rgds_gles_set_vanishing_paths(0);
    path_scene(0,1,0);assert(rgds_gles_finish_top());expect_px(160,120,0,255,0);
    puts("PASS: optional slope-scaled read-only decals, 4 resolutions, 3 poses, original depth and occlusion, immutable replay and Vanilla");
}

/* Separate the two conversions. A D24 texture is sampled as a normalized
 * float, which may have lost one unit before the shader sees it.
 * Mesa llvmpipe can sample both 0xfffffe and 0xffffff as 1.0.
 * First test the real D24 path with an independent storage read when
 * NV_read_depth is exposed. Then feed exact normalized R32F samples to
 * the same production snapshot shader and demand exact codes. The old
 * floor(x+0.5) shader fails the second test on odd high-half codes. */
static int has_extension(const char *list,const char *name){
    size_t len=strlen(name);
    if(!list)return 0;
    for(const char *p=list;(p=strstr(p,name))!=NULL;p+=len)
        if((p==list||p[-1]==' ')&&(p[len]==' '||p[len]=='\0'))return 1;
    return 0;
}
static void test_depth_snapshot_codes(RgdsGetProc get){
    void (*clear_depth)(GLfloat);
    void (*clear)(GLbitfield);
    const unsigned char *(*get_string)(GLenum);
    void (*read_pixels)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    void (*attachment)(GLenum,GLenum,GLenum,GLint*);
    void (*get_int)(GLenum,GLint*);
    void (*bind_texture)(GLenum,GLuint);
    void (*image)(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
    GLenum (*error)(void);
    GLenum (*status)(GLenum);
#define DEPTH_PROC(fn,name) do{void *p=get("gl" name);assert(p);memcpy(&fn,&p,sizeof p);}while(0)
    DEPTH_PROC(clear_depth,"ClearDepthf");
    DEPTH_PROC(clear,"Clear");
    DEPTH_PROC(get_string,"GetString");
    DEPTH_PROC(read_pixels,"ReadPixels");
    DEPTH_PROC(attachment,"GetFramebufferAttachmentParameteriv");
    DEPTH_PROC(get_int,"GetIntegerv");
    DEPTH_PROC(bind_texture,"BindTexture");
    DEPTH_PROC(image,"TexImage2D");
    DEPTH_PROC(error,"GetError");
    DEPTH_PROC(status,"CheckFramebufferStatus");
#undef DEPTH_PROC
    enum { EXTENSIONS=0x1f03,ATTACHMENT_OBJECT_NAME=0x8cd1,
           R32F=0x822e,RED=0x1903 };
    int direct_read=has_extension((const char*)get_string(EXTENSIONS),"GL_NV_read_depth");
    static const uint32_t codes[]={0,1,0x3fffff,0x7ffffe,0x7fffff,0x800000,
        0x800001,0x800003,0x9abcdf,0xfffffd,0xfffffe,0xffffff};
    unsigned inexact=0;
    float v[39];
    rgds_gles_select_resolution(0);
    api->set_depth_test(false);api->set_depth_mask(false);
    api->set_zmode_decal(false);api->set_use_alpha(false);
    use(direct(CCS_SHADE,CCS_1),0);
    for(unsigned i=0;i<sizeof codes/sizeof codes[0];i++){
        api->start_frame();
        api->set_depth_mask(true);
        clear_depth((float)((double)codes[i]/16777215.0));
        clear(GL_DEPTH_BUFFER_BIT);
        api->set_depth_mask(false);
        vertices(v,.2f,0,0,0,0,1,1,1,1);
        api->draw_triangles(v,39,1);
        assert(rgds_gles_finish_top());
        uint32_t stored=codes[i];
        if(direct_read){
            uint32_t raw=0;
            read_pixels(160,120,1,1,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,&raw);
            assert(error()==GL_NO_ERROR);
            /* D24 is expanded to the UNORM32 range; its high 24 bits
             * retain the original code. This is test-only, not gameplay. */
            stored=raw>>8;
            assert(abs((int)stored-(int)codes[i])<=1);
        }
        Port3ds_RequestDepth();
        int dw=0,dh=0;
        const uint32_t *depth=Port3ds_GetDepth(&dw,&dh);
        assert(depth&&dw==320&&dh==240);
        uint32_t sampled=depth[120*dw+160];
        if(sampled!=stored){
            printf("D24 normalization delta: requested=%06x stored=%06x sampled=%06x direct=%d\n",
                   codes[i],stored,sampled,direct_read);
            inexact++;
        }
        assert(abs((int)sampled-(int)stored)<=1);
        if(codes[i]==0||codes[i]==0xffffffu)assert(sampled==codes[i]);
    }
    clear_depth(1.0f);

    /* Test the real shader with known input floats, without the D24
     * normalization step. Redefine the existing mutable texture only
     * after finishing the frame. Its attached FBO is temporarily
     * incomplete; capture_depth binds its separate RGBA8 FBO before
     * drawing. Restore D24 storage before using the game FBO again. */
    static float samples[RGDS_W*RGDS_H];
    for(unsigned i=0;i<sizeof codes/sizeof codes[0];i++)
        samples[i]=(float)((double)codes[i]/16777215.0);
    api->start_frame();
    api->draw_triangles(v,39,1);
    assert(rgds_gles_finish_top());
    GLint depth_texture=0,old_binding=0;
    attachment(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,ATTACHMENT_OBJECT_NAME,&depth_texture);
    assert(depth_texture>0&&error()==GL_NO_ERROR);
    get_int(GL_TEXTURE_BINDING_2D,&old_binding);
    bind_texture(GL_TEXTURE_2D,(GLuint)depth_texture);
    image(GL_TEXTURE_2D,0,R32F,RGDS_W,RGDS_H,0,RED,GL_FLOAT,samples);
    assert(error()==GL_NO_ERROR);
    Port3ds_RequestDepth();
    int dw=0,dh=0;
    const uint32_t *depth=Port3ds_GetDepth(&dw,&dh);
    assert(depth&&dw==RGDS_W&&dh==RGDS_H);
    for(unsigned i=0;i<sizeof codes/sizeof codes[0];i++){
        if(depth[i]!=codes[i]){
            fprintf(stderr,"snapshot shader normalized input %06x expected %06x\n",depth[i],codes[i]);
            abort();
        }
    }
    bind_texture(GL_TEXTURE_2D,(GLuint)depth_texture);
    image(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,RGDS_W,RGDS_H,0,
          GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,NULL);
    bind_texture(GL_TEXTURE_2D,(GLuint)old_binding);
    assert(error()==GL_NO_ERROR&&status(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
    printf("PASS: normalized snapshot shader exact; D24 sample delta <= 1 (%u inexact, direct read=%d)\n",
           inexact,direct_read);
}

/* A depth-writing DEC draw must not bias the stored depth. The RDP
 * writes the compressed incoming Z, not a tolerance-shifted Z. A second
 * ordinary coplanar draw should still pass LEQUAL. Test both immediate
 * and immutable replay paths, including independent compare/write flags. */
static void depth_write_scene(int recorded,int compare,int decal_mode){
    float v[39];
    api->start_frame();
    api->set_depth_test(compare!=0);
    api->set_depth_mask(true);
    api->set_zmode_decal(decal_mode!=0);
    api->set_use_alpha(false);
    use(direct(CCS_SHADE,CCS_1),0);
    path_plane(v,0,1,0,0);
    path_emit(v,recorded);
    api->set_depth_test(true);
    api->set_depth_mask(false);
    api->set_zmode_decal(false);
    path_plane(v,0,0,0,1);
    path_emit(v,recorded);
}
static void test_decal_write_depth(void){
    static uint32_t reference[RGDS_W*RGDS_H];
    rgds_gles_select_resolution(0);
    for(int recorded=0;recorded<=1;recorded++)
      for(int compare=0;compare<=1;compare++)
        for(int enabled=0;enabled<=1;enabled++)
          for(int mode=0;mode<=1;mode++){
            rgds_gles_set_vanishing_paths(enabled);
            if(recorded)assert(rgds_gles_record_begin());
            depth_write_scene(recorded,compare,mode);
            if(recorded){
                assert(rgds_gles_record_seal());
                for(unsigned pose=1;pose<=3;pose++){
                    assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
                    expect_px(160,120,0,0,255);
                    if(pose!=3){Port3ds_RequestDepth();assert(!Port3ds_GetDepth(NULL,NULL));}
                }
            }else{
                assert(rgds_gles_finish_top());expect_px(160,120,0,0,255);
            }
            Port3ds_RequestDepth();
            int w=0,h=0;const uint32_t *depth=Port3ds_GetDepth(&w,&h);
            assert(depth&&w==RGDS_W&&h==RGDS_H);
            assert(depth[120*w+160]<0xffffffu);
            if(!mode)memcpy(reference,depth,sizeof reference);
            else assert(!memcmp(reference,depth,sizeof reference));
          }
    rgds_gles_record_abort();
    rgds_gles_set_vanishing_paths(0);
    puts("PASS: DEC writes retain unbiased D24, coplanar LEQUAL, independent compare/write and replay");
}

/* Check the existing GLES screen-linear shade alpha with unequal W. */

/* RDP texture perspective switch. Same screen triangle, unequal W:
 * at the center affine S is near 0.5; perspective S is near 0.2.
 * Both tile pairs must respect the immutable shader variant; alternate
 * pose W can differ without re-uploading attributes. */
static void test_p195_affine_uv(void){
    uint8_t tex[8*4];for(unsigned i=0;i<8;i++){
        tex[4*i]=i<3?255:0;tex[4*i+1]=i<3?0:255;
        tex[4*i+2]=0;tex[4*i+3]=255;
    }
    unsigned id=api->new_texture();
    api->select_texture(0,id);api->upload_texture(tex,8,1);api->set_sampler_parameters(0,false,2,2);
    api->select_texture(1,id);api->set_sampler_parameters(1,false,2,2);
    float v[39],alt[24];
    vertices(v,.8f,0,0,0,.5f,1,1,1,1);
    for(int i=0;i<3;i++){
        float *p=v+i*13,w=i==2?4.f:1.f;
        p[0]*=w;p[1]*=w;p[3]=w;
        p[4]=p[6]=i==2?.99f:.01f;p[5]=p[7]=.5f;
        memcpy(alt+i*8,p,4*sizeof(float));memcpy(alt+i*8+4,p,4*sizeof(float));
        /* Pose 1 equal W, same projected geometry: perspective and
         * affine now agree. Pose 2 and canonical keep W=4 at apex. */
        for(int j=0;j<4;j++)alt[i*8+j]/=w;
    }
    for(unsigned tile=0;tile<2;tile++)for(int recorded=0;recorded<2;recorded++)for(int affine=0;affine<2;affine++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        api->select_texture((int)tile,id);
        use(direct(tile?CCS_TEX1:CCS_TEX0,CCS_1),
            (tile?SHADER_OPT_TEX1:SHADER_OPT_TEX0)|(affine?RGDS_SHADER_OPT_AFFINE_UV:0));
        if(recorded){
            assert(rgds_gles_record_batch(v,alt,3));assert(rgds_gles_record_seal());
        }else api->draw_triangles(v,39,1);
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            int green=affine||(recorded&&pose==1);
            expect_px(160,120,green?0:255,green?255:0,0);
        }
        rgds_gles_record_abort();
    }
    puts("PASS: P1.9.5.5 affine/perspective UV for both texture units and unequal-W replay poses");
}


/* Four ordered alpha patterns, compared before threshold. Cycle-0
 * and final alpha differ; the shader must not destroy the original
 * intermediate when adding dither. The optional RGB filter stays off. */

/* A canonical color capture must not change either framebuffer
 * binding, including when READ != DRAW. Simulate a draw target
 * owned by a later pass. A subsequent replay must still work. */
static void test_p195_read_target_isolation(RgdsGetProc get){
    typedef void (*Gen)(GLsizei,GLuint*);
    typedef void (*Bind)(GLenum,GLuint);
    typedef void (*Get)(GLenum,GLint*);
    typedef void (*Del)(GLsizei,const GLuint*);
    Gen gen;Bind bindfb;Get getint;Del del;
    void *p=get("glGenFramebuffers");memcpy(&gen,&p,sizeof p);
    p=get("glBindFramebuffer");memcpy(&bindfb,&p,sizeof p);
    p=get("glGetIntegerv");memcpy(&getint,&p,sizeof p);
    p=get("glDeleteFramebuffers");memcpy(&del,&p,sizeof p);
    static uint64_t cap[320*240/4];
    static uint8_t rgba[320*240*4];
    float v[39];uint8_t px[4];
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    api->set_zmode_decal(false);use(direct(CCS_SHADE,CCS_1),0);
    vertices(v,.85f,0,0,0,0,1,0,0,1);api->draw_triangles(v,39,1);
    assert(rgds_gles_finish_top());
    GLuint fbo[2];gen(2,fbo);bindfb(GL_READ_FRAMEBUFFER,fbo[0]);bindfb(GL_DRAW_FRAMEBUFFER,fbo[1]);
    GLint r=0,d=0;
    assert(rgds_gles_read_top(160,120,px)&&px[0]==255);
    assert(rgds_gles_debug_capture_top(rgba,sizeof rgba)&&rgba[(120*320+160)*4]==255);
    assert(rgds_gles_capture_top5551(cap,sizeof cap)&&((uint16_t*)cap)[(119*320+160)^3]==0xf801);
    Port3ds_RequestDepth();
    int w=0,h=0;
    const uint32_t *z=Port3ds_GetDepth(&w,&h);
    assert(z&&w==320&&h==240&&z[120*w+160]==0xffffffu);
    getint(GL_READ_FRAMEBUFFER_BINDING,&r);getint(GL_DRAW_FRAMEBUFFER_BINDING,&d);
    assert(r==(GLint)fbo[0]&&d==(GLint)fbo[1]);
    bindfb(GL_FRAMEBUFFER,0);del(2,fbo);
    puts("PASS: P1.9.5.8 canonical RGB5551, D24 and diagnostic captures preserve split READ/DRAW framebuffer bindings");
}

/* Eager and deferred canonical must be byte-identical, with original
 * texture generation, DEC ordering and dither even after menu changes.
 * On demand must not count as another pose, top frame or presentation. */
static void test_p2_lazy_canonical(RgdsGetProc get){
    static uint8_t rgb0[320*240*4],rgb1[320*240*4],stack0[320*480*4],stack1[320*480*4];
    static uint32_t z0[320*240];
    static uint64_t cap[320*240/4];
    uint8_t tex[]={103,131,157,255},newer[]={250,1,9,255};
    float v[39];struct GfxCombineConsts cc={.prim={101,135,177,255}};
    rgds_gles_record_abort();
    assert(rgds_gles_prepare_resolution(2,640,480));rgds_gles_select_resolution(2);
    rgds_gles_set_dither_enabled(1);
    unsigned id=api->new_texture();api->select_texture(0,id);api->upload_texture(tex,1,1);
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(true);api->set_depth_mask(true);api->set_use_alpha(false);
    api->set_zmode_decal(false);rgds_gles_set_rdp_dither(0);
    api->select_texture(0,id);api->set_sampler_parameters(0,true,2,2);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0|RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_RGB555);
    vertices(v,.92f,0,0,.5f,.5f,1,1,1,1);path_emit(v,1);
    api->set_depth_mask(false);api->set_zmode_decal(true);
    api->set_combine_consts(&cc);
    use(direct(CCS_PRIM,CCS_1),RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_RGB555);
    vertices(v,.35f,.32f,0,0,0,1,1,1,1);path_emit(v,1);
    assert(rgds_gles_record_seal());
    rgds_gles_require_canonical();
    assert(rgds_gles_draw_recorded(3)&&rgds_gles_finish_top()&&rgds_gles_compose(320,480));
    assert(rgds_gles_debug_capture_top(rgb0,sizeof rgb0));
    Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);
    assert(z);memcpy(z0,z,sizeof z0);
    struct RgdsRenderStats before=rgds_gles_stats();
    assert(rgds_gles_draw_recorded(3)&&rgds_gles_finish_top()&&rgds_gles_compose(320,480));
    assert(rgds_gles_debug_capture_stacked(320,480,stack0,sizeof stack0));
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.canonical_deferred-before.canonical_deferred==(RGDS_P2_LAZY_CANONICAL?1u:0u));
    assert(after.canonical_materialized==before.canonical_materialized);
    assert(after.draws-before.draws==(RGDS_P2_LAZY_CANONICAL?2u:4u));
    /* Live state changes must not recolor the previous recorded frame. */
    rgds_gles_set_dither_enabled(0);
    api->select_texture(0,id);api->upload_texture(newer,1,1);
    typedef void (*Gen)(GLsizei,GLuint*);typedef void (*Bind)(GLenum,GLuint);
    typedef void (*Get)(GLenum,GLint*);typedef void (*Del)(GLsizei,const GLuint*);
    Gen gen;Bind bindfb;Get getint;Del del;
    void *p=get("glGenFramebuffers");memcpy(&gen,&p,sizeof p);
    p=get("glBindFramebuffer");memcpy(&bindfb,&p,sizeof p);
    p=get("glGetIntegerv");memcpy(&getint,&p,sizeof p);
    p=get("glDeleteFramebuffers");memcpy(&del,&p,sizeof p);
    GLuint fb[2];gen(2,fb);bindfb(GL_READ_FRAMEBUFFER,fb[0]);bindfb(GL_DRAW_FRAMEBUFFER,fb[1]);
    GLint read_before,draw_before,active_before,view_before[4],read_after,draw_after,active_after,view_after[4];
    getint(GL_READ_FRAMEBUFFER_BINDING,&read_before);getint(GL_DRAW_FRAMEBUFFER_BINDING,&draw_before);
    getint(GL_ACTIVE_TEXTURE,&active_before);getint(GL_VIEWPORT,view_before);
    Port3ds_RequestDepth();z=Port3ds_GetDepth(NULL,NULL);
    assert(z&&!memcmp(z,z0,sizeof z0));
    assert(rgds_gles_debug_capture_top(rgb1,sizeof rgb1)&&!memcmp(rgb0,rgb1,sizeof rgb0));
    assert(rgds_gles_capture_top5551(cap,sizeof cap));
    assert(rgds_gles_debug_capture_stacked(320,480,stack1,sizeof stack1)&&!memcmp(stack0,stack1,sizeof stack0));
    getint(GL_READ_FRAMEBUFFER_BINDING,&read_after);getint(GL_DRAW_FRAMEBUFFER_BINDING,&draw_after);
    getint(GL_ACTIVE_TEXTURE,&active_after);getint(GL_VIEWPORT,view_after);
    assert(read_before==read_after&&draw_before==draw_after&&active_before==active_after&&
        !memcmp(view_before,view_after,sizeof view_before));
    bindfb(GL_FRAMEBUFFER,0);del(2,fb);
    struct RgdsRenderStats resolved=rgds_gles_stats();
    assert(resolved.canonical_materialized-after.canonical_materialized==(RGDS_P2_LAZY_CANONICAL?1u:0u));
    assert(resolved.replay_pose_draws==after.replay_pose_draws&&resolved.top_frames==after.top_frames&&
        resolved.compositions==after.compositions);
    assert(resolved.draws-before.draws==4);
    Port3ds_RequestDepth();assert(Port3ds_GetDepth(NULL,NULL)==z);
    assert(rgds_gles_stats().canonical_materialized==resolved.canonical_materialized);
    /* A genuinely unconsumed previous image must not be replayed at
     * retirement, nor exposed after its record has been discarded. */
    assert(rgds_gles_draw_recorded(3)&&rgds_gles_finish_top());
    struct RgdsRenderStats unneeded=rgds_gles_stats();
    assert(rgds_gles_record_begin());
    if(RGDS_P2_LAZY_CANONICAL){
        assert(rgds_gles_stats().canonical_unneeded==unneeded.canonical_unneeded+1);
        Port3ds_RequestDepth();assert(!Port3ds_GetDepth(NULL,NULL));
    }
    assert(rgds_gles_stats().canonical_materialized==unneeded.canonical_materialized);
    rgds_gles_record_abort();rgds_gles_select_resolution(0);rgds_gles_set_dither_enabled(1);
    api->set_zmode_decal(false);api->set_depth_mask(false);
    puts("PASS: P2 deferred canonical exact RGBA/D24, pinned texture/dither, eager capture, split FBOs, unchanged stacked pixels, no extra poses and unneeded retirement");
}

/* DEC derivatives must be evaluated before the discard, while texture
 * lookups after it have explicit base-level LOD. Compare surviving
 * fragments with the identical non-DEC material, including varying UVs,
 * both triangles of three-point filtering and wrapped minification. */
/* At 30Hz the hidden pose must draw the exact canonical target but
 * never redraw the higher-resolution upper texture or compose/swap.
 * The preceding visible upper remains available to the settings UI. */
static void test_p2_hidden_canonical(RgdsGetProc get){
    float v[39],alt[24];static uint8_t lower[320*240*4];
    for(unsigned i=0;i<320*240;i++){
        lower[4*i]=29;lower[4*i+1]=53;lower[4*i+2]=79;lower[4*i+3]=255;
    }
    rgds_gles_record_abort();assert(rgds_gles_prepare_resolution(2,640,480));
    rgds_gles_select_resolution(2);assert(rgds_gles_bottom(lower));
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(true);api->set_depth_mask(true);api->set_zmode_decal(false);api->set_use_alpha(false);
    use(direct(CCS_SHADE,CCS_1),0);vertices(v,.30f,.5f,0,0,0,1,0,0,1);
    for(int i=0;i<3;i++){
        memcpy(alt+8*i,v+13*i,4*sizeof(float));memcpy(alt+8*i+4,v+13*i,4*sizeof(float));
        alt[8*i+4]-=1.f;
    }
    assert(rgds_gles_record_batch(v,alt,3)&&rgds_gles_record_seal());
    assert(rgds_gles_draw_recorded(2)&&rgds_gles_finish_top()&&rgds_gles_compose(320,480));
    expect_default(get,80,360,255,0,0);expect_default(get,240,360,0,0,0);
    expect_default(get,160,120,29,53,79);
    struct RgdsRenderStats before=rgds_gles_stats();
    assert(rgds_gles_draw_hidden_canonical()&&rgds_gles_finish_top());
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.draws==before.draws+1&&after.triangles==before.triangles+1);
    assert(after.compositions==before.compositions&&after.replay_pose_draws==before.replay_pose_draws+1);
    assert(after.upper_depth_discards==before.upper_depth_discards&&after.hidden_canonical_only==before.hidden_canonical_only+1);
    assert(after.canonical_deferred==before.canonical_deferred);
    expect_px(80,120,0,0,0);expect_px(240,120,255,0,0);
    Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);
    assert(z&&z[120*320+80]==0xffffffu&&z[120*320+240]<0xffffffu);
    assert(rgds_gles_compose(320,480));
    expect_default(get,80,360,255,0,0);expect_default(get,240,360,0,0,0);
    expect_default(get,160,120,29,53,79);
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    puts("PASS: P2 hidden 30Hz canonical only, retained upper/second screen and exact game depth");
}

static void test_p2_decal_early_reject(void){
    static uint8_t reference[320*240*4],actual[320*240*4];
    uint8_t tex[4*4*4];float v[39];
    for(unsigned i=0;i<16;i++){
        tex[4*i]=(uint8_t)(31*i+7);tex[4*i+1]=(uint8_t)(17*i+29);
        tex[4*i+2]=(uint8_t)(73*i+11);tex[4*i+3]=255;
    }
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned id=api->new_texture();api->select_texture(0,id);api->upload_texture(tex,4,4);
    vertices(v,1,0,0,0,0,1,1,1,1);
    const float pos[3][2]={{-1,-1},{3,-1},{-1,3}};
    for(int i=0;i<3;i++){
        v[13*i]=pos[i][0];v[13*i+1]=pos[i][1];
        v[13*i+4]=.137f+(pos[i][0]+1.f)*71.3f;
        v[13*i+5]=.293f+(pos[i][1]+1.f)*43.7f;
    }
    for(int filter=0;filter<2;filter++)for(int wrap_mode=0;wrap_mode<3;wrap_mode++){
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        api->select_texture(0,id);api->set_sampler_parameters(0,filter!=0,wrap_mode,wrap_mode);
        use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0|RGDS_SHADER_OPT_CC9);
        api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());
        assert(rgds_gles_debug_capture_top(reference,sizeof reference));
        for(int recorded=0;recorded<2;recorded++){
            if(recorded)assert(rgds_gles_record_begin());
            api->start_frame();api->set_depth_test(true);api->set_depth_mask(true);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            api->set_scissor(0,0,160,240);use(direct(CCS_SHADE,CCS_1),0);path_emit(v,recorded);
            api->set_scissor(0,0,320,240);api->set_depth_mask(false);api->set_zmode_decal(true);
            api->select_texture(0,id);api->set_sampler_parameters(0,filter!=0,wrap_mode,wrap_mode);
            use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0|RGDS_SHADER_OPT_CC9);
            path_emit(v,recorded);if(recorded)assert(rgds_gles_record_seal());
            for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
                if(recorded)assert(rgds_gles_draw_recorded(pose));
                assert(rgds_gles_finish_top());
                for(int y=4;y<240;y+=19)for(int x=5;x<320;x+=17){
                    uint8_t px[4];assert(rgds_gles_read_top(x,y,px));
                    const uint8_t black[4]={0,0,0,255};
                    const uint8_t *expected=x<160?reference+4*(320*y+x):black;
                    if(memcmp(px,expected,4)){fprintf(stderr,"P2 DEC sample mismatch filter=%d wrap=%d pose=%u x=%d y=%d\n",filter,wrap_mode,pose,x,y);abort();}
                }
            }
            assert(rgds_gles_debug_capture_top(actual,sizeof actual));
            for(int y=0;y<240;y++)for(int x=0;x<320;x++){
                const uint8_t black[4]={0,0,0,255};
                const uint8_t *expected=x<160?reference+4*(320*y+x):black;
                assert(!memcmp(actual+4*(320*y+x),expected,4));
            }
            rgds_gles_record_abort();
        }
    }
    api->set_zmode_decal(false);api->set_depth_test(false);api->set_depth_mask(false);
    puts("PASS: P2 explicit base LOD and early DEC rejection, varying UV/minification, point/three-point, all wraps, direct and replay");
}

static void test_p195_effects(void){
    static const unsigned matrices[2][16]={{0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0},
        {0,4,1,5,4,0,5,1,3,7,2,6,7,3,6,2}};
    const uint64_t key=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_PRIM)|
        source(1,0,3,CCS_COMB)|source(1,1,3,CCS_ENV);
    float v[39];
    rgds_gles_set_dither_enabled(0);
    for(int two=0;two<2;two++)for(int matrix=0;matrix<2;matrix++)for(int inv=0;inv<2;inv++)
      for(int recorded=0;recorded<2;recorded++){
        struct GfxCombineConsts cc={.prim={255,0,0,two?125:0},.env={0,0,0,two?0:125},.alpha_ref=128};
        uint32_t flags=SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD|
            RGDS_SHADER_OPT_ALPHA_PATTERN|(two?RGDS_SHADER_OPT_ALPHA_CYCLE0:0)|
            (matrix?RGDS_SHADER_OPT_ALPHA_BAYER:0)|(inv?RGDS_SHADER_OPT_ALPHA_INVERT:0);
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(true);api->set_depth_mask(true);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        api->set_combine_consts(&cc);use(key,flags);
        vertices(v,.85f,0,0,0,0,1,1,1,1);path_emit(v,recorded);
        if(recorded)assert(rgds_gles_record_seal());
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            for(int y=116;y<120;y++)for(int x=156;x<160;x++){
                unsigned a=matrices[matrix][((239-y)&3)*4+(x&3)];
                if(inv)a=7-a;
                expect_px(x,y,a>=3?255:0,0,0);
            }
        }
        Port3ds_RequestDepth();int w,h;
        const uint32_t *z=Port3ds_GetDepth(&w,&h);
        assert(z&&w==320&&h==240);
        for(int y=116;y<120;y++)for(int x=156;x<160;x++){
            unsigned a=matrices[matrix][((239-y)&3)*4+(x&3)];if(inv)a=7-a;
            assert((z[y*w+x]<0xffffffu)==(a>=3));
        }
        rgds_gles_record_abort();
    }
    rgds_gles_set_dither_enabled(1);
    /* First fog blender stage uses /32 integer weights, not /255.
     * A=255 is 31/32 here, not the final-cycle full-alpha bypass. */
    for(int prim=0;prim<2;prim++)for(int recorded=0;recorded<2;recorded++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
        use(direct(CCS_PRIM,CCS_1),SHADER_OPT_FOG|RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_FOG_RDP5|
            (prim?RGDS_SHADER_OPT_FOG_PRIM:0));
        for(unsigned i=0;i<5;i++){
            static const uint8_t values[]={7,15,127,248,255};
            struct GfxCombineConsts cc={.prim={255,0,0,255},.fog={0,0,255,values[i]}};
            api->set_combine_consts(&cc);
            vertices(v,.14f,-.72f+.36f*i,0,0,0,1,1,1,values[i]/255.f);path_emit(v,recorded);
        }
        if(recorded)assert(rgds_gles_record_seal());
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            for(unsigned i=0;i<5;i++){
                static const unsigned weights[]={0,1,15,31,31};
                uint8_t p[4];assert(rgds_gles_read_top(45+58*i,120,p));
                assert(p[0]==(255*(32-weights[i])>>5)&&p[1]==0&&p[2]==(255*weights[i]>>5));
            }
        }
        rgds_gles_record_abort();
    }
    puts("PASS: P1.9.5.7 ordered alpha dither before threshold, independent RGB toggle, cycle0, depth, five-bit fog weights and replay");
}


/* Exact CC9 byte RGB across fog+dither, all 16 ordered thresholds,
 * fractional values, disabled dither, direct and three replay poses. */
static void test_p2_byte_color(void){
    const unsigned matrix[2][16]={{0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0},
        {0,4,1,5,4,0,5,1,3,7,2,6,7,3,6,2}};
    struct GfxCombineConsts cc={.prim={3,131,250,117},.fog={253,15,41,123}};
    float v[39];rgds_gles_record_abort();rgds_gles_select_resolution(0);
    for(int fog=0;fog<2;fog++)for(int mode=0;mode<3;mode++)for(int recording=0;recording<2;recording++){
        if(recording)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        rgds_gles_set_dither_enabled(mode!=2);
        rgds_gles_set_rdp_dither(mode==1?1:0);
        api->set_combine_consts(&cc);
        use(direct(CCS_PRIM,CCS_PRIM),RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|
            RGDS_SHADER_OPT_RGB555|(fog?(SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_FOG_PRIM):0));
        vertices(v,.85f,0,0,0,0,1,1,1,1);path_emit(v,recording);
        if(recording)assert(rgds_gles_record_seal());
        for(unsigned pose=1;pose<=(recording?3u:1u);pose++){
            if(recording)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            for(int y=116;y<120;y++)for(int x=156;x<160;x++){
                unsigned threshold=mode==2?7:matrix[mode][((239-y)&3)*4+(x&3)];
                uint8_t px[4],want[4];assert(rgds_gles_read_top(x,y,px));
                for(int ch=0;ch<3;ch++){
                    unsigned f=cc.fog[3]>>3;
                    unsigned b=fog?(cc.fog[ch]*f+cc.prim[ch]*(32-f))>>5:cc.prim[ch];
                    unsigned q=(b>>3)+((b&7)>threshold);if(q>31)q=31;
                    want[ch]=(uint8_t)((q<<3)|(q>>2));
                }
                want[3]=cc.prim[3];
                if(memcmp(px,want,4)){
                    fprintf(stderr,"P2 RGB555/fog mismatch fog=%d mode=%d pose=%u x=%d y=%d\n",fog,mode,pose,x,y);abort();
                }
            }
        }
        rgds_gles_record_abort();
    }
    rgds_gles_set_dither_enabled(1);rgds_gles_set_rdp_dither(0);
    puts("PASS: P2 exact byte RGB555 plus RDP5 fog, all ordered thresholds, unchanged alpha and replay");
}

/* The RDP dithers shade alpha separately, after the combiner, even
 * if no combiner-alpha input is live. Verify both local fog and the
 * final shade-alpha blend, with an ordered pattern across a 4x4 block. */
static void test_p195_shade_pattern(void){
    static const unsigned magic[]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    float v[39];
    struct GfxCombineConsts cc={.prim={255,0,0,255},.fog={0,0,255,125}};
    for(int mode=0;mode<3;mode++)for(int recorded=0;recorded<2;recorded++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        use(direct(CCS_SHADE,CCS_1),0);
        vertices(v,.9f,0,0,0,0,0,0,1,1);path_emit(v,recorded);
        api->set_combine_consts(&cc);
        if(mode==2)api->set_use_alpha(true);
        use(direct(CCS_PRIM,CCS_1),RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_SHADE_PATTERN|
            (mode==2?(RGDS_SHADER_OPT_BLEND_RDP5|RGDS_SHADER_OPT_BLEND_SHADE_ALPHA):
                (SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|(mode==1?RGDS_SHADER_OPT_FOG_PRIM:0))));
        vertices(v,.85f,0,0,0,0,1,1,1,125/255.f);path_emit(v,recorded);
        if(recorded)assert(rgds_gles_record_seal());
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            for(int y=116;y<120;y++)for(int x=156;x<160;x++){
                int a=mode==1?0:(int)magic[((239-y)&3)*4+(x&3)];
                int w=(125+a)>>3;if(mode!=2)w=32-w;
                uint8_t px[4];assert(rgds_gles_read_top(x,y,px));
                assert(abs((int)px[0]-(255*w>>5))<=1&&px[1]==0&&abs((int)px[2]-(255*(32-w)>>5))<=1);
            }
        }
        rgds_gles_record_abort();
    }
    api->set_use_alpha(false);
    puts("PASS: P1.9.5.7 ordered shade-alpha fog and final blend, primitive fog unaffected, direct and replay");
}

static void test_screen_linear_fog(void){
    float v[39];
    struct GfxCombineConsts cc={.prim={255,0,0,255},.fog={0,0,255,64}};
    api->set_combine_consts(&cc);
    rgds_gles_select_resolution(0);
    api->set_depth_test(false);api->set_depth_mask(false);
    api->set_zmode_decal(false);api->set_use_alpha(false);
    for(int primitive=0;primitive<2;primitive++){
        api->start_frame();
        use(direct(CCS_PRIM,CCS_1),SHADER_OPT_FOG|(primitive?RGDS_SHADER_OPT_FOG_PRIM:0));
        vertices(v,.8f,0,0,0,0,1,1,1,0);
        for(int i=0;i<3;i++){
            float w=i==2?4.0f:1.0f;
            v[13*i]*=w;v[13*i+1]*=w;v[13*i+3]=w;
            v[13*i+11]=i==2?1.0f:0.0f;
        }
        api->draw_triangles(v,39,1);
        assert(rgds_gles_finish_top());
        if(primitive)expect_px(160,120,191,0,64);
        else expect_px(160,120,127,0,128);
    }
    puts("PASS: unequal-W screen-linear fog and independent primitive alpha");
}

/* The decoded opaque two-cycle key can still need intermediate alpha
 * for RGB. Exercise that exact key with the first tile's alpha, and
 * require the output alpha to remain opaque in both draw paths. */
static void test_combiner_intermediate_alpha(void){
    float v[39];
    const uint64_t k=source(0,1,3,CCS_TEX0)
        |source(1,0,0,CCS_PRIM)|source(1,0,2,CCS_COMBA)
        |source(1,1,3,CCS_1);
    struct GfxCombineConsts cc={.prim={200,100,40,255}};
    uint8_t tex[]={255,0,255,64};
    rgds_gles_select_resolution(0);
    rgds_gles_record_abort();
    unsigned id=api->new_texture();api->select_texture(0,id);
    api->upload_texture(tex,1,1);api->set_sampler_parameters(0,false,2,2);
    for(int recorded=0;recorded<2;recorded++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        api->set_combine_consts(&cc);use(k,SHADER_OPT_TEX0);
        vertices(v,.8f,0,0,.5f,.5f,1,1,1,1);path_emit(v,recorded);
        if(recorded){
            assert(rgds_gles_record_seal());
            for(unsigned pose=1;pose<=3;pose++){
                assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
                expect_px(160,120,50,25,10);
            }
        }else assert(rgds_gles_finish_top());
        expect_px(160,120,50,25,10);
        uint8_t rgba[4];assert(rgds_gles_read_top(160,120,rgba)&&rgba[3]==255);
    }
    rgds_gles_record_abort();
    puts("PASS: opaque RGB retains live cycle-0 texture alpha, immediate and three-pose replay");
}

/* Independent scalar reference: Miyoo cc_calc, using a portable
 * floor division for negative products instead of signed right shift. */
static int cc8_scalar(int a,int b,int c,int d){
    int n=(a-b)*c+128;
    int q=n>=0?n/256:-((-n+255)/256);
    int x=q+d;return x<0?0:x>255?255:x;
}
static void test_cc8_reference(void){
    enum {N=128};
    static float v[N*39],alt[N*24];
    static uint8_t expected[N][4];
    static const unsigned char prime[4]={200,40,255,127},env[4]={17,240,64,192};
    struct GfxCombineConsts cc={0};
    memcpy(cc.prim,prime,4);memcpy(cc.env,env,4);
    uint64_t k=source(0,0,0,CCS_SHADE)|source(0,0,1,CCS_ENV)
        |source(0,0,2,CCS_PRIMA)|source(0,0,3,CCS_PRIM)
        |source(0,1,0,CCS_SHADE)|source(0,1,2,CCS_ENV);
    uint64_t k2=k|source(1,0,0,CCS_COMB)|source(1,0,1,CCS_PRIM)
        |source(1,0,2,CCS_COMBA)|source(1,0,3,CCS_ENV)
        |source(1,1,0,CCS_COMB)|source(1,1,2,CCS_PRIM)
        |source(1,1,3,CCS_ENV);
    k|=source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    for(int cycles=1;cycles<=2;cycles++){
        for(int i=0;i<N;i++){
            int x=10+20*(i%16),y=15+30*(i/16);
            int rgba[4]={i*37%256,i*71%256,i*113%256,i*19%256};
            if(i==0){rgba[0]=rgba[1]=rgba[2]=rgba[3]=0;}
            if(i==1){rgba[0]=rgba[1]=rgba[2]=rgba[3]=255;}
            vertices(v+39*i,.045f,2.f*x/320.f-1.f,0,0,0,
                rgba[0]/255.f,rgba[1]/255.f,rgba[2]/255.f,rgba[3]/255.f);
            for(int j=0;j<3;j++){
                float *p=v+39*i+13*j;p[1]+=2.f*y/240.f-1.f;
                memcpy(alt+24*i+8*j,p,4*sizeof(float));
                memcpy(alt+24*i+8*j+4,p,4*sizeof(float));
            }
            int a=cc8_scalar(rgba[3],0,env[3],0);
            for(int ch=0;ch<3;ch++){
                int c=cc8_scalar(rgba[ch],env[ch],prime[3],prime[ch]);
                expected[i][ch]=(uint8_t)(cycles==2?cc8_scalar(c,prime[ch],a,env[ch]):c);
            }
            expected[i][3]=(uint8_t)(cycles==2?cc8_scalar(a,0,prime[3],env[3]):a);
        }
        for(int recorded=0;recorded<=1;recorded++){
            if(recorded)assert(rgds_gles_record_begin());
            api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            api->set_combine_consts(&cc);
            use(cycles==1?k:k2,SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC8_REFERENCE);
            if(recorded){
                assert(rgds_gles_record_batch(v,alt,N*3));
                assert(rgds_gles_record_seal());
            }else api->draw_triangles(v,N*39,N);
            for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
                if(recorded)assert(rgds_gles_draw_recorded(pose));
                assert(rgds_gles_finish_top());
                for(int i=0;i<N;i++){
                    uint8_t p[4];assert(rgds_gles_read_top(10+20*(i%16),15+30*(i/16),p));
                    if(memcmp(p,expected[i],4)){
                        fprintf(stderr,"CC8 c=%d case=%d pose=%u got %u,%u,%u,%u expected %u,%u,%u,%u\n",cycles,i,pose,p[0],p[1],p[2],p[3],expected[i][0],expected[i][1],expected[i][2],expected[i][3]);
                        abort();
                    }
                }
            }
            rgds_gles_record_abort();
        }
    }
    /* 255*255/256 rounds to 254, unlike normalized float multiply.
     * Prove variant selection is part of the immutable shader key. */
    uint64_t mul=source(0,0,0,CCS_1)|source(0,0,2,CCS_1)
        |source(0,1,3,CCS_1)|source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);
    for(int ref=0;ref<=1;ref++){
        api->start_frame();use(mul,ref?RGDS_SHADER_OPT_CC8_REFERENCE:0);
        api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());
        uint8_t p[4];assert(rgds_gles_read_top(10,15,p));
        assert(p[0]==(ref?254:255)&&p[1]==p[0]&&p[2]==p[0]&&p[3]==255);
    }
    puts("PASS: byte-domain combiner reference, 256 RGBA cases, signed products, saturation and all replay poses");
}


/* Independent integer oracle: interpret raw nine-bit patterns instead
 * of using the shader's floating-point modular arithmetic. */
static int cc9_signed(int v){
    unsigned bits=(unsigned)v&511u;
    return bits>=256u?(int)bits-512:(int)bits;
}
static int cc9_abd_scalar(int v){return cc9_signed(v-128)+128;}
static int cc9_eq_scalar(int a,int b,int c,int d){
    int n=(cc9_abd_scalar(a)-cc9_abd_scalar(b))*cc9_signed(c)+128;
    int q=n>=0?n/256:-((-n+255)/256);
    return q+cc9_abd_scalar(d);
}
static uint8_t cc9_final(int v){
    v=cc9_abd_scalar(v);
    return (uint8_t)(v<0?0:v>255?255:v);
}
static void test_cc9_reference(void){
    enum {N=128};
    static float v[N*39],alt[N*24];
    static uint8_t expected[N][4];
    struct GfxCombineConsts cc={.prim={255,200,40,193},.env={255,64,240,131}};
    /* c0 RGB: (shade-env)*primA+prim, A: (0-shadeA)*envA.
     * c1 RGB: (prim-combined)*combinedA+env,
     * A: (ONE-combinedA)*envA. Include negative and overflow
     * intermediate values and sign-extended multiplier inputs. */
    uint64_t first=source(0,0,0,CCS_SHADE)|source(0,0,1,CCS_ENV)
        |source(0,0,2,CCS_PRIMA)|source(0,0,3,CCS_PRIM)
        |source(0,1,1,CCS_SHADE)|source(0,1,2,CCS_ENV);
    uint64_t keys[2]={
        first|source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA),
        first|source(1,0,0,CCS_PRIM)|source(1,0,1,CCS_COMB)|source(1,0,2,CCS_COMBA)
        |source(1,0,3,CCS_ENV)|source(1,1,0,CCS_1)|source(1,1,1,CCS_COMB)|source(1,1,2,CCS_ENV)
    };
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned neg=0,over=0;
    for(int cycle=0;cycle<2;cycle++){
        for(int i=0;i<N;i++){
            int x=10+20*(i%16),y=15+30*(i/16);
            int rgba[4]={i*37%256,i*71%256,i*113%256,i*19%256};
            if(i==1)rgba[0]=rgba[1]=rgba[2]=rgba[3]=255;
            vertices(v+39*i,.045f,2.f*x/320.f-1.f,0,0,0,
                rgba[0]/255.f,rgba[1]/255.f,rgba[2]/255.f,rgba[3]/255.f);
            for(int j=0;j<3;j++){
                float *p=v+39*i+13*j;p[1]+=2.f*y/240.f-1.f;
                memcpy(alt+24*i+8*j,p,4*sizeof(float));
                memcpy(alt+24*i+8*j+4,p,4*sizeof(float));
            }
            int a=cc9_eq_scalar(0,rgba[3],cc.env[3],0);
            neg+=a<0;
            for(int ch=0;ch<3;ch++){
                int z=cc9_eq_scalar(rgba[ch],cc.env[ch],cc.prim[3],cc.prim[ch]);
                over+=z>255;neg+=z<0;
                expected[i][ch]=cc9_final(cycle?cc9_eq_scalar(cc.prim[ch],z,a,cc.env[ch]):z);
            }
            expected[i][3]=cc9_final(cycle?cc9_eq_scalar(256,a,cc.env[3],0):a);
        }
        for(int recorded=0;recorded<2;recorded++){
            if(recorded)assert(rgds_gles_record_begin());
            api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            api->set_combine_consts(&cc);use(keys[cycle],SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9);
            if(recorded){
                assert(rgds_gles_record_batch(v,alt,N*3));assert(rgds_gles_record_seal());
            }else api->draw_triangles(v,N*39,N);
            for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
                if(recorded)assert(rgds_gles_draw_recorded(pose));
                assert(rgds_gles_finish_top());
                for(int i=0;i<N;i++){
                    uint8_t px[4];assert(rgds_gles_read_top(10+20*(i%16),15+30*(i/16),px));
                    if(memcmp(px,expected[i],4)){
                        fprintf(stderr,"CC9 cycle=%d case=%d pose=%u got %u,%u,%u,%u expected %u,%u,%u,%u\n",cycle,i,pose,px[0],px[1],px[2],px[3],expected[i][0],expected[i][1],expected[i][2],expected[i][3]);abort();
                    }
                }
            }
            rgds_gles_record_abort();
        }
    }
    assert(neg&&over);
    puts("PASS: CC9 signed nine-bit RDP operands, ONE=256, 256 RGBA vectors, signed intermediate and all three replay poses");
}

/* Broader synthetic mux keys than the donor: check each pixel against
 * the independent integer oracle, not against the new GLSL generator. */
static unsigned p2_rng=0x9b5fda23u;
static unsigned p2_next(void){p2_rng^=p2_rng<<13;p2_rng^=p2_rng>>17;p2_rng^=p2_rng<<5;return p2_rng;}
static int p2_operand(unsigned src,int ch,const uint8_t rgba[4],const struct GfxCombineConsts *cc,const int prev[4]){
    switch(src){
    case CCS_0:return 0;case CCS_1:return 256;
    case CCS_TEX0:case CCS_TEX1:case CCS_TEX0A:case CCS_TEX1A:return 255;
    case CCS_SHADE:return rgba[ch];case CCS_SHADEA:return rgba[3];
    case CCS_PRIM:return cc->prim[ch];case CCS_PRIMA:return cc->prim[3];
    case CCS_ENV:return cc->env[ch];case CCS_ENVA:return cc->env[3];
    case CCS_LODF:return cc->lod_frac;case CCS_PRIMLODF:return cc->prim_lod_frac;
    case CCS_COMB:return prev[ch];case CCS_COMBA:return prev[3];
    default:abort();
    }
}
static void test_p2_cc9_specialization(void){
    enum{N=32,KEYS=64};
    float v[39*N],alt[24*N];uint8_t expected[N][4];
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    for(unsigned k=0;k<KEYS;k++){
        uint64_t key=((uint64_t)p2_next()<<32)|p2_next();
        if(k<16)key=direct(k,15-k);
        else if(k<24)key=source(0,0,0,CCS_PRIM)|source(0,0,1,CCS_PRIM)|
            source(0,0,2,k-16)|source(0,0,3,CCS_ENV)|source(0,1,3,CCS_SHADE)|
            source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);
        else if(k<32)key=source(0,0,0,k-24)|source(0,0,1,CCS_SHADE)|
            source(0,0,2,CCS_1)|source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_ENV)|
            source(1,0,0,CCS_COMB)|source(1,0,2,CCS_COMBA)|source(1,1,3,CCS_COMBA);
        struct GfxCombineConsts cc={0};
        for(unsigned i=0;i<4;i++){cc.prim[i]=(uint8_t)p2_next();cc.env[i]=(uint8_t)p2_next();}
        cc.lod_frac=(uint8_t)p2_next();cc.prim_lod_frac=(uint8_t)p2_next();
        for(unsigned i=0;i<N;i++){
            uint8_t rgba[4];for(int ch=0;ch<4;ch++)rgba[ch]=(uint8_t)p2_next();
            if(i==0)memset(rgba,0,4);
            if(i==1)memset(rgba,255,4);
            if(i==2){rgba[0]=127;rgba[1]=128;rgba[2]=254;rgba[3]=255;}
            int x=20+40*(int)(i%8),y=30+60*(int)(i/8);
            vertices(v+39*i,.08f,2.f*x/320.f-1.f,0,0,0,
                rgba[0]/255.f,rgba[1]/255.f,rgba[2]/255.f,rgba[3]/255.f);
            for(int j=0;j<3;j++){
                float *p=v+39*i+13*j;p[1]+=2.f*y/240.f-1.f;
                memcpy(alt+24*i+8*j,p,4*sizeof(float));memcpy(alt+24*i+8*j+4,p,4*sizeof(float));
            }
            int prev[4]={0,0,0,0};
            for(int cycle=0;cycle<2;cycle++){
                int next[4];
                for(int ch=0;ch<4;ch++){
                    int a[4];for(int j=0;j<4;j++)a[j]=p2_operand(CC_SRC(key,cycle,ch==3,j),ch,rgba,&cc,prev);
                    next[ch]=cc9_eq_scalar(a[0],a[1],a[2],a[3]);
                }
                memcpy(prev,next,sizeof prev);
            }
            for(int ch=0;ch<4;ch++)expected[i][ch]=cc9_final(prev[ch]);
        }
        for(int recorded=0;recorded<2;recorded++){
            if(recorded)assert(rgds_gles_record_begin());
            api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            api->set_combine_consts(&cc);use(key,SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9);
            if(recorded){assert(rgds_gles_record_batch(v,alt,N*3));assert(rgds_gles_record_seal());}
            else api->draw_triangles(v,N*39,N);
            for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
                if(recorded)assert(rgds_gles_draw_recorded(pose));
                assert(rgds_gles_finish_top());
                for(unsigned i=0;i<N;i++){
                    uint8_t px[4];assert(rgds_gles_read_top(20+40*(i%8),30+60*(i/8),px));
                    if(memcmp(px,expected[i],4)){
                        fprintf(stderr,"P2 CC9 key=%016llx sample=%u pose=%u actual=%u,%u,%u,%u expected=%u,%u,%u,%u\n",
                            (unsigned long long)key,i,pose,px[0],px[1],px[2],px[3],
                            expected[i][0],expected[i][1],expected[i][2],expected[i][3]);abort();
                    }
                }
            }
            rgds_gles_record_abort();
        }
    }
    puts("PASS: P2 exact CC9 specialization, 64 mux keys, 2048 RGBA vectors, direct and three replay poses");
}

/* Alpha compare is independent of blend. Miyoo's coverage-times-alpha
 * approximation rejects bytes 0..31. Register thresholds are inclusive.
 * Read the actual canonical depth to detect discarded fragments writing Z,
 * including the Lens of Truth memory-preserving draw. */

/* Separate first-cycle threshold from final alpha-to-coverage.
 * Each row renders on a fresh depth attachment, with a live blend
 * alpha reference. Verify color and canonical Z, including rejection
 * when cycle 0 passes but final coverage is below 32. */
static void test_p195_cycle0_alpha(void){
    static const uint8_t a0[]={31,32,128,127,200,128,128,128};
    static const uint8_t a1[]={255,255,0,255,31,32,127,255};
    static const uint8_t refs[]={32,32,128,128,128,128,128,128};
    static const uint8_t cvg[]={0,0,0,0,1,1,0,0};
    const uint64_t key=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_PRIM)|
        source(1,0,3,CCS_COMB)|source(1,1,3,CCS_ENV);
    float v[39];
    for(int recorded=0;recorded<2;recorded++)for(unsigned i=0;i<sizeof a0;i++){
        struct GfxCombineConsts cc={.prim={255,0,0,a0[i]},.env={0,0,0,a1[i]},.alpha_ref=refs[i]};
        uint32_t flags=SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD|
            RGDS_SHADER_OPT_ALPHA_CYCLE0|(cvg[i]?RGDS_SHADER_OPT_COVERAGE32:0);
        int pass=a0[i]>=refs[i]&&(!cvg[i]||a1[i]>=32);
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(true);api->set_depth_mask(true);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        api->set_combine_consts(&cc);use(key,flags);
        vertices(v,.8f,0,0,0,0,1,1,1,1);path_emit(v,recorded);
        if(recorded){assert(rgds_gles_record_seal());cc.alpha_ref=255;api->set_combine_consts(&cc);}
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());expect_px(160,120,pass?255:0,0,0);
        }
        Port3ds_RequestDepth();int w,h;
        const uint32_t *z=Port3ds_GetDepth(&w,&h);
        assert(z&&w==320&&h==240&&(z[120*w+160]<0xffffffu)==pass);
        rgds_gles_record_abort();
    }
    api->set_depth_mask(false);
    puts("PASS: P1.9.5.4 cycle-0 threshold, independent final coverage, exact reference boundaries, color and depth, direct and three replay poses");
}

static void test_alpha_compare_policy(void){
    for(int cycle=0;cycle<=1;cycle++)
      for(int blend=0;blend<=1;blend++)
        for(int edge=0;edge<=1;edge++)
          for(int threshold=0;threshold<=1;threshold++){
            uint32_t k=rgds_gles_alpha_flags(cycle,blend,edge,threshold);
            if(cycle){
                assert(!!(k&SHADER_OPT_ALPHA)==!!(blend||edge||threshold));
                assert(!!(k&RGDS_SHADER_OPT_ALPHA_THRESHOLD)==threshold);
                assert(!!(k&RGDS_SHADER_OPT_COVERAGE32)==edge);
                assert(!(k&SHADER_OPT_TEXTURE_EDGE));
            }else{
                assert(!!(k&SHADER_OPT_ALPHA)==!!(blend||edge));
                assert(!!(k&SHADER_OPT_TEXTURE_EDGE)==!!(edge||(threshold&&blend)));
                assert(!(k&(RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_COVERAGE32)));
            }
          }
    enum { N=16, ROWS=8 };
    static const unsigned char values[N]={0,1,7,8,9,30,31,32,33,47,48,63,64,127,128,255};
    static const unsigned char refs[ROWS]={0,8,128,0,16,64,8,8};
    static const unsigned char limits[ROWS]={0,8,128,32,32,64,8,8};
    static const unsigned char edges[ROWS]={0,0,0,1,1,1,0,0};
    static const unsigned char thresholds[ROWS]={1,1,1,0,1,1,1,1};
    float v[N*39],alt[N*24];
    struct GfxCombineConsts cc={0};
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    for(int recorded=0;recorded<=1;recorded++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(true);api->set_depth_mask(true);
        api->set_zmode_decal(false);
        struct RgdsRenderStats before=rgds_gles_stats();
        for(int row=0;row<ROWS;row++){
            int blend=row>=6;
            cc.alpha_ref=refs[row];api->set_combine_consts(&cc);
            api->set_use_alpha(blend!=0);
            uint32_t flags=rgds_gles_alpha_flags(1,blend,edges[row],thresholds[row]);
            if(row==7)flags|=RGDS_SHADER_OPT_KEEP_COLOR;
            use(direct(CCS_SHADE,CCS_SHADEA),flags);
            for(int i=0;i<N;i++){
                int x=10+20*i,y=15+30*row;
                vertices(v+39*i,.045f,2.f*x/320.f-1.f,0,0,0,1,0,0,values[i]/255.f);
                for(int j=0;j<3;j++){
                    float *p=v+39*i+13*j;p[1]+=2.f*y/240.f-1.f;
                    memcpy(alt+24*i+8*j,p,4*sizeof(float));
                    memcpy(alt+24*i+8*j+4,p,4*sizeof(float));
                }
            }
            if(recorded)assert(rgds_gles_record_batch(v,alt,N*3));
            else api->draw_triangles(v,N*39,N);
        }
        if(recorded){
            assert(rgds_gles_record_seal());
            struct RgdsRenderStats sealed=rgds_gles_stats();
            assert(sealed.replay_input_batches-before.replay_input_batches==ROWS);
            assert(sealed.replay_merged_batches==before.replay_merged_batches);
            /* A later register write must not mutate any recorded row. */
            cc.alpha_ref=255;api->set_combine_consts(&cc);
        }
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            for(int row=0;row<ROWS;row++)for(int i=0;i<N;i++){
                int pass=values[i]>=limits[row];
                int red=pass?(row==7?0:row==6?values[i]:255):0;
                expect_px(10+20*i,15+30*row,red,0,0);
            }
        }
        Port3ds_RequestDepth();
        int w=0,h=0;const uint32_t *depth=Port3ds_GetDepth(&w,&h);
        assert(depth&&w==RGDS_W&&h==RGDS_H);
        for(int row=0;row<ROWS;row++)for(int i=0;i<N;i++){
            uint32_t z=depth[(15+30*row)*w+10+20*i];
            if(values[i]>=limits[row])assert(z>=0x7ffffeu&&z<=0x800002u);
            else assert(z==0xffffffu);
        }
        rgds_gles_record_abort();
    }
    api->set_use_alpha(false);
    puts("PASS: independent alpha reference and coverage, 128 color/depth cases, immutable threshold and memory-only lens mask");
}

/* Coverage-selected alpha and the alpha compare dither are independent
 * of ordinary RGB555 dither. Test actual fixed-function blending, color
 * and canonical depth, and every 4x4 position at multiple alpha values. */
static void test_alpha_coverage_dither(RgdsGetProc get){
    static const unsigned char matrix[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    static const int alphas[]={0,8,31,32,128,248,255};
    float v[39];struct GfxCombineConsts cc={0};
    for(int blend=0;blend<=1;blend++)
      for(int edge=0;edge<=1;edge++)
        for(int mode=0;mode<4;mode++)
          for(int sel=0;sel<=1;sel++){
            uint32_t flags=rgds_gles_alpha_flags_full(1,blend,edge,mode,sel);
            int live=edge||mode==1||mode==3||(blend&&(!sel||edge));
            assert(!!(flags&SHADER_OPT_ALPHA)==live);
            assert(!!(flags&RGDS_SHADER_OPT_ALPHA_CVG_ONE)==(live&&sel&&!edge));
            assert(!!(flags&RGDS_SHADER_OPT_ALPHA_DITHER)==(mode==3));
            assert(!!(flags&RGDS_SHADER_OPT_ALPHA_THRESHOLD)==(mode==1));
            assert(!!(flags&RGDS_SHADER_OPT_COVERAGE32)==edge);
          }
    rgds_gles_select_resolution(0);rgds_gles_record_abort();
    for(int recorded=0;recorded<=1;recorded++)
      for(int sel=0;sel<=1;sel++)
        for(int edge=0;edge<=1;edge++)
          for(int compare=0;compare<=1;compare++){
            if(recorded)assert(rgds_gles_record_begin());
            api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            use(direct(CCS_SHADE,CCS_1),0);
            vertices(v,.9f,0,0,0,0,0,0,1,1);path_emit(v,recorded);
            cc.alpha_ref=compare?128:32;api->set_combine_consts(&cc);
            api->set_depth_test(true);api->set_depth_mask(true);
            api->set_use_alpha(true);
            use(direct(CCS_SHADE,CCS_SHADEA),
                rgds_gles_alpha_flags_full(1,1,edge,1,sel));
            vertices(v,.7f,0,0,0,0,1,0,0,64.f/255.f);path_emit(v,recorded);
            if(recorded)assert(rgds_gles_record_seal());
            for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
                if(recorded)assert(rgds_gles_draw_recorded(pose));
                assert(rgds_gles_finish_top());
                int a=compare?0:sel&&!edge?255:64;
                expect_px(160,120,a,0,255-a);
            }
            Port3ds_RequestDepth();int w=0,h=0;
            const uint32_t *z=Port3ds_GetDepth(&w,&h);
            assert(z&&w==RGDS_W&&h==RGDS_H);
            assert(compare?z[120*w+160]==0xffffffu:z[120*w+160]<0xffffffu);
            rgds_gles_record_abort();
          }
    /* 640x480 is exact 2x canonical scaling. Test the presented image
     * too, so a target-space instead of canonical-space Bayer pattern
     * would fail. Both alpha dither alone and combined RGB555 compile. */
    for(int edge=0;edge<=1;edge++)
      for(int rgb555=0;rgb555<=1;rgb555++)
        for(unsigned a=0;a<sizeof alphas/sizeof alphas[0];a++){
            assert(rgds_gles_record_begin());api->start_frame();
            api->set_depth_test(true);api->set_depth_mask(true);
            api->set_use_alpha(false);api->set_zmode_decal(false);
            use(direct(CCS_SHADE,CCS_SHADEA),rgds_gles_alpha_flags_full(1,0,edge,3,0)
                |(rgb555?RGDS_SHADER_OPT_RGB555:0));
            vertices(v,.9f,0,0,0,0,1,0,0,alphas[a]/255.f);
            path_emit(v,1);assert(rgds_gles_record_seal());
            for(int preset=0;preset<=2;preset+=2){
                rgds_gles_select_resolution(preset);
                for(unsigned pose=1;pose<=3;pose++){
                    assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
                    assert(rgds_gles_compose(320,480));
                    for(int y=120;y<124;y++)for(int x=160;x<164;x++){
                        int threshold=16*matrix[(239-y)&3][x&3]+8;
                        if(edge&&threshold<32)threshold=32;
                        int pass=alphas[a]>=threshold;
                        expect_default(get,x,240+y,pass?255:0,0,0);
                    }
                }
                Port3ds_RequestDepth();int w=0,h=0;
                const uint32_t *z=Port3ds_GetDepth(&w,&h);
                assert(z&&w==RGDS_W&&h==RGDS_H);
                for(int y=120;y<124;y++)for(int x=160;x<164;x++){
                    int threshold=16*matrix[(239-y)&3][x&3]+8;
                    if(edge&&threshold<32)threshold=32;
                    assert((z[y*w+x]<0xffffffu)==(alphas[a]>=threshold));
                }
            }
            rgds_gles_record_abort();rgds_gles_select_resolution(0);
        }
    api->set_use_alpha(false);
    puts("PASS: alpha coverage substitution after tests; Miyoo 4x4 alpha compare at canonical and 2x targets, all poses");
}

static uint32_t blend_mux(unsigned p,unsigned a,unsigned m,unsigned b,int second){
    unsigned sh=second?0u:2u;
    return p<<(28+sh)|a<<(24+sh)|m<<(20+sh)|b<<(16+sh);
}

/* Independent RDP force-blend equation for complementary weights.
 * RGB8 GLES rounds rather than truncates; permit one unit of
 * destination precision error (not the old eight-bit weight error). */
static void test_p195_blend_rdp5(void){
    static const uint8_t aa[]={0,1,7,8,15,31,63,64,127,128,191,247,248,254,255};
    const uint32_t kinds[]={0,RGDS_SHADER_OPT_BLEND_FOG_ALPHA,RGDS_SHADER_OPT_BLEND_SHADE_ALPHA};
    float v[39];
    const struct RgdsBlendPlan plans[]={{RGDS_BLEND_SRC_ALPHA,0},{RGDS_BLEND_FOG_ALPHA,0},
        {RGDS_BLEND_SHADE_ALPHA,0},{RGDS_BLEND_FOG_ADD,0},{RGDS_BLEND_SRC_ALPHA,1}};
    for(unsigned i=0;i<5;i++){
        assert(rgds_gles_blend_rdp5(0x4000u,plans[i],1)==(i<3));
        assert(!rgds_gles_blend_rdp5(0x4000u,plans[i],0));
        assert(!rgds_gles_blend_rdp5(0x4080u,plans[i],1));
        assert(!rgds_gles_blend_rdp5(0x5000u,plans[i],1));
        assert(!rgds_gles_blend_rdp5(0x6000u,plans[i],1));
    }
    for(unsigned kind=0;kind<3;kind++)for(int recorded=0;recorded<2;recorded++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        use(direct(CCS_SHADE,CCS_1),0);
        vertices(v,.95f,0,0,0,0,0,0,1,1);path_emit(v,recorded);
        api->set_use_alpha(true);
        use(direct(CCS_PRIM,CCS_PRIM),SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9|kinds[kind]|RGDS_SHADER_OPT_BLEND_RDP5);
        for(unsigned i=0;i<sizeof aa;i++){
            /* 15 small triangles in a horizontal row, entirely inside
             * a single scissored blue background strip drawn below. */
            struct GfxCombineConsts cc={.prim={255,0,0,aa[i]},.fog={0,0,0,aa[i]}};
            api->set_combine_consts(&cc);
            vertices(v,.04f,((float)(i*8+104)+.5f)/160.f-1.f,0,0,0,1,1,1,aa[i]/255.f);
            path_emit(v,recorded);
        }
        if(recorded)assert(rgds_gles_record_seal());
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            for(unsigned i=0;i<sizeof aa;i++){
                unsigned a=aa[i]>>3;if(kind==0&&aa[i]==255)a=32;
                uint8_t p[4];assert(rgds_gles_read_top(i*8+104,120,p));
                int r=(255*a)>>5,b=(255*(32-a))>>5;
                if(abs((int)p[0]-r)>1||p[1]>1||abs((int)p[2]-b)>1){
                    fprintf(stderr,"RDP5 kind=%u alpha=%u got %u,%u,%u expected %d,0,%d\n",kind,aa[i],p[0],p[1],p[2],r,b);abort();
                }
            }
        }
        rgds_gles_record_abort();
    }
    api->set_use_alpha(false);
    puts("PASS: P1.9.5.4 forced complementary five-bit blend weights, 45 RGB vectors, <=1 byte from RDP truncate, all replay poses");
}

/* Independent exhaustive byte oracle for the final RDP5 blend weight.
 * Test 256 input alphas, coverage, compare dither, ordered pattern,
 * cycle-0 threshold versus a different final alpha, and RGB-only fog.
 * Rejected pixels must leave canonical depth untouched. */
/* Actual KEEP memory blend: no color change, including destination
 * alpha, but a successful fragment may update Z. Same flag with
 * blending disabled is a normal color draw. Check both alpha-gated
 * and unconditional masks, depth-disabled mask, subsequent writes,
 * canonical-only and deferred high-resolution presentation. */
static void test_p2_depth_only(RgdsGetProc get){
    float v[39];uint8_t color[4],tex[]={255,7,31,127, 255,7,31,128};
    const uint8_t blue[4]={0,0,255,193},green[4]={0,255,0,255};
    static uint8_t canonical[320*240*4],actual[320*240*4];
    static uint32_t canonical_z[320*240];
    struct GfxCombineConsts cc={.alpha_ref=128};
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned id=api->new_texture();api->select_texture(0,id);api->upload_texture(tex,2,1);
    const uint32_t keep=RGDS_SHADER_OPT_KEEP_COLOR|RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA;
    const uint64_t shade=direct(CCS_SHADE,CCS_SHADEA),textured=direct(CCS_TEX0,CCS_TEX0A);
    for(int mode=0;mode<3;mode++){
        if(mode==2){assert(rgds_gles_prepare_resolution(2,640,480));rgds_gles_select_resolution(2);}
        if(mode)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        use(shade,SHADER_OPT_ALPHA);vertices(v,1,0,0,0,0,0,0,1,193/255.f);
        const float p[3][2]={{-1,-1},{3,-1},{-1,3}};
        for(int i=0;i<3;i++){v[13*i]=p[i][0];v[13*i+1]=p[i][1];}
        path_emit(v,mode!=0);
        api->set_depth_test(true);api->set_depth_mask(true);api->set_use_alpha(true);
        api->set_combine_consts(&cc);api->select_texture(0,id);api->set_sampler_parameters(0,false,2,2);
        use(textured,keep|SHADER_OPT_TEX0|RGDS_SHADER_OPT_ALPHA_THRESHOLD);
        /* x=40 reject, x=100 pass at inclusive threshold. */
        vertices(v,.14f,-.75f,-.5f,.25f,.5f,1,1,1,1);path_emit(v,mode!=0);
        vertices(v,.14f,-.375f,-.5f,.75f,.5f,1,1,1,1);path_emit(v,mode!=0);
        use(shade,keep);
        /* x=160 unconditional depth write, x=220 no depth write. */
        vertices(v,.14f,0,-.5f,0,0,1,0,0,1);path_emit(v,mode!=0);
        api->set_depth_mask(false);
        vertices(v,.14f,.375f,-.5f,0,0,1,0,0,1);path_emit(v,mode!=0);
        /* KEEP while blend is disabled must NOT mask writes. */
        api->set_depth_mask(true);api->set_use_alpha(false);
        vertices(v,.14f,.75f,-.5f,0,0,0,1,0,1);path_emit(v,mode!=0);
        /* Later red fragment fails only behind x=100 and x=160. */
        use(shade,SHADER_OPT_ALPHA);
        for(int j=0;j<4;j++){
            vertices(v,.075f,-.75f+.375f*j,.0f,0,0,1,0,0,1);
            for(int k=0;k<3;k++)v[13*k+1]-=.07f;
            path_emit(v,mode!=0);
        }
        if(mode)assert(rgds_gles_record_seal());
        struct RgdsRenderStats before=rgds_gles_stats();
        for(unsigned pose=1;pose<=(mode?3u:1u);pose++){
            if(mode)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            if(mode==2&&pose!=3)continue;
            for(int j=0;j<4;j++){
                int x=40+60*j;
                assert(rgds_gles_read_top(x,123,color)&&!memcmp(color,blue,4));
                assert(rgds_gles_read_top(x,111,color));
                if(j==1||j==2)assert(!memcmp(color,blue,4));
                else assert(color[0]==255&&color[1]==0&&color[2]==0&&color[3]==255);
            }
            assert(rgds_gles_read_top(280,120,color)&&!memcmp(color,green,4));
        }
        Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);assert(z);
        assert(z[123*320+40]==0xffffffu&&z[123*320+220]==0xffffffu);
        assert(z[123*320+100]>=0x3ffffeu&&z[123*320+100]<=0x400002u);
        assert(z[123*320+160]==z[123*320+100]&&z[120*320+280]==z[123*320+100]);
        assert(rgds_gles_debug_capture_top(mode?actual:canonical,sizeof canonical));
        if(mode)assert(!memcmp(canonical,actual,sizeof canonical));
        if(!mode)memcpy(canonical_z,z,sizeof canonical_z);
        else assert(!memcmp(canonical_z,z,sizeof canonical_z));
        struct RgdsRenderStats after=rgds_gles_stats();
        /* Three masks write depth; the fourth has no observable effect.
         * Keep actual GPU draws separate from elided geometry. Immediate
         * draw stats were counted before the baseline above. */
        if(mode){
            unsigned passes=mode==2?4u:3u;
            unsigned elided=RGDS_P2_DEPTH_ONLY&&RGDS_P2_ELIDE_NO_EFFECT?passes:0u;
            assert(after.depth_only_triangles-before.depth_only_triangles==
                (RGDS_P2_DEPTH_ONLY?passes*4u-elided:0u));
            assert(after.elided_no_effect_triangles-before.elided_no_effect_triangles==elided);
        }
        assert(rgds_gles_compose(320,480));
        expect_default(get,280,360,0,255,0);
        typedef void (*Get)(GLenum,GLint*);
        Get getint;void *ptr=get("glGetIntegerv");memcpy(&getint,&ptr,sizeof ptr);
        GLint mask[4];getint(GL_COLOR_WRITEMASK,mask);
        assert(mask[0]&&mask[1]&&mask[2]&&mask[3]);
        rgds_gles_record_abort();
    }
    rgds_gles_select_resolution(0);api->set_depth_test(false);api->set_depth_mask(false);
    puts("PASS: P2 KEEP depth-only color mask and shader, alpha thresholds, no depth write, blend-off, later draws, lazy canonical and composition");
}

/* Revisit the same exact DEC/KEEP variants under changing fixed-function
 * state; the optional depth-only path must not poison a later color draw.
 * Existing RGBA/D24 fixture checks the corresponding image semantics. */
static void test_p2_draw_variants(void){
    float v[39];
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    assert(rgds_gles_record_begin());api->start_frame();
    use(direct(CCS_ENV,CCS_SHADEA),RGDS_SHADER_OPT_KEEP_COLOR|SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9);
    for(unsigned i=0;i<4;i++){
        api->set_depth_test(true);api->set_depth_mask(!(i&1));api->set_zmode_decal(!!(i&1));
        api->set_use_alpha(!!(i&2));record_triangle(v,0,0);
    }
    struct RgdsRenderStats before=rgds_gles_stats();
    for(unsigned repeat=0;repeat<8;repeat++)for(unsigned i=0;i<4;i++){
        api->set_depth_test(true);api->set_depth_mask(!(i&1));api->set_zmode_decal(!!(i&1));
        api->set_use_alpha(!!(i&2));record_triangle(v,0,0);
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.shader_program_creates==before.shader_program_creates);
    if(RGDS_P2_DRAW_VARIANTS){
        uint64_t expected=8u*(!!RGDS_P195_DECAL_COMPARE_ENABLED+!!RGDS_P2_DEPTH_ONLY+
                               !!(RGDS_P195_DECAL_COMPARE_ENABLED||RGDS_P2_DEPTH_ONLY));
        assert(after.work.draw_variant_requests-before.work.draw_variant_requests==expected);
        assert(after.work.draw_variant_hits-before.work.draw_variant_hits==expected);
        assert(after.shader_lookup_requests==before.shader_lookup_requests);
    }
    assert(after.work.shader_create_timed+after.work.shader_create_clock_invalid==after.shader_program_creates);
    assert(rgds_gles_record_seal());
    for(unsigned pose=1;pose<=3;pose++)assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
    rgds_gles_record_abort();api->set_zmode_decal(false);
    api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    puts("PASS: P2.8.4 stable positive-only derived shader variants and host compile accounting");
}
/* Even an all-no-effect record must not turn into a fake pose.
 * Preserve one real draw per pass, preserve clear color/depth, count
 * only submitted triangles, and never drop a blend-off KEEP draw. */
static void test_p2_elide_no_effect(void){
    float v[39];uint8_t px[4];
    const uint8_t clear[4]={0,0,0,255};
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(true);api->set_depth_mask(false);
    api->set_zmode_decal(false);api->set_use_alpha(true);
    use(direct(CCS_SHADE,CCS_SHADEA),RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_KEEP_COLOR|SHADER_OPT_ALPHA);
    for(int j=0;j<3;j++){
        api->set_scissor(0,0,320-20*j,240);
        record_triangle(v,-.5f+.5f*j,.5f);
    }
    assert(rgds_gles_record_seal());
    struct RgdsRenderStats before=rgds_gles_stats();
    for(unsigned pose=1;pose<=3;pose++){
        assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
        assert(rgds_gles_read_top(160,120,px)&&!memcmp(px,clear,4));
        assert(rgds_gles_read_top(80,120,px)&&!memcmp(px,clear,4));
    }
    Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);assert(z);
    assert(z[120*320+80]==0xffffffu&&z[120*320+160]==0xffffffu);
    struct RgdsRenderStats after=rgds_gles_stats();
    unsigned elided=RGDS_P2_DEPTH_ONLY&&RGDS_P2_ELIDE_NO_EFFECT?6u:0u;
    assert(after.draws-before.draws==9u-elided&&after.triangles-before.triangles==9u-elided);
    assert(after.elided_no_effect_draws-before.elided_no_effect_draws==elided);
    assert(after.elided_no_effect_triangles-before.elided_no_effect_triangles==elided);
    assert(after.replay_pose_draws-before.replay_pose_draws==3);
    rgds_gles_record_abort();api->set_use_alpha(false);api->set_depth_test(false);
    puts("PASS: P2 no-effect replay elision, actual first draw, clear RGBA/D24, no synthetic pose");
}

static void test_p2_byte_alpha(void){
    static const uint8_t magic[16]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    static const uint8_t bayer[16]={0,4,1,5,4,0,5,1,3,7,2,6,7,3,6,2};
    const uint64_t different=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_SHADEA)|
        source(1,0,3,CCS_COMB)|source(1,1,3,CCS_ENV);
    enum{N=256};float v[N*39],alt[N*24];
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    for(int mode=0;mode<8;mode++)for(int recorded=0;recorded<2;recorded++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        use(direct(CCS_SHADE,CCS_1),0);
        float background[39];vertices(background,.99f,0,0,0,0,0,0,1,1);
        /* Oversized full-screen triangle: exactly one uniform blue memory image. */
        const float p[3][2]={{-1,-1},{3,-1},{-1,3}};
        for(int j=0;j<3;j++){background[13*j]=p[j][0];background[13*j+1]=p[j][1];}
        path_emit(background,recorded);
        api->set_depth_test(true);api->set_depth_mask(true);api->set_use_alpha(true);
        struct GfxCombineConsts cc={.prim={255,0,0,255},.env={0,0,0,127},
            .fog={0,255,0,64},.alpha_ref=(uint8_t)(mode==2?16:128)};
        api->set_combine_consts(&cc);
        uint32_t flags=RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|RGDS_SHADER_OPT_BLEND_RDP5;
        if(mode==1||mode==2||mode==4||mode==5||mode==6||mode==7)flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD;
        if(mode==2||mode==3||mode==5||mode==6)flags|=RGDS_SHADER_OPT_COVERAGE32;
        if(mode==3)flags|=RGDS_SHADER_OPT_ALPHA_DITHER;
        if(mode==4||mode==6)flags|=RGDS_SHADER_OPT_ALPHA_PATTERN;
        if(mode==5||mode==6)flags|=RGDS_SHADER_OPT_ALPHA_CYCLE0;
        if(mode==6)flags|=RGDS_SHADER_OPT_ALPHA_BAYER|RGDS_SHADER_OPT_ALPHA_INVERT;
        if(mode==7)flags|=RGDS_SHADER_OPT_ALPHA_CVG_ONE|SHADER_OPT_FOG|
            RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_FOG_PRIM;
        use((mode==5||mode==6)?different:direct(CCS_PRIM,CCS_SHADEA),flags);
        for(int i=0;i<N;i++){
            int x=10+19*(i%16),y=7+14*(i/16);
            vertices(v+39*i,.033f,2.f*x/320.f-1.f,0,0,0,1,1,1,i/255.f);
            for(int j=0;j<3;j++){
                float *q=v+39*i+13*j;q[1]+=2.f*y/240.f-1.f;
                memcpy(alt+24*i+8*j,q,4*sizeof(float));memcpy(alt+24*i+8*j+4,q,4*sizeof(float));
            }
        }
        if(recorded){assert(rgds_gles_record_batch(v,alt,N*3));assert(rgds_gles_record_seal());}
        else api->draw_triangles(v,N*39,N);
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            uint8_t got[4];
            for(int i=0;i<N;i++){
                int x=10+19*(i%16),y=7+14*(i/16),idx=(x&3)|(((239-y)&3)<<2);
                int first=i,a=(mode==5||mode==6)?127:i;
                int ad=mode==4?magic[idx]:mode==6?7-bayer[idx]:0;
                first+=ad;a+=ad;if(first>255)first=255;if(a>255)a=255;
                int pass=1;
                if(mode==1||mode==4||mode==7)pass=a>=128;
                if(mode==2)pass=a>=32;
                if(mode==3){int dx=x,dy=239-y,ab=dx^dy;
                    int v0=(ab&1)*8+(dy&1)*4+(ab&2)+((dy&2)>>1);
                    int threshold=16*v0+8;if(threshold<32)threshold=32;pass=a>=threshold;}
                if(mode==5||mode==6)pass=first>=128&&a>=32;
                if(mode==7)a=255;
                int w=!pass?0:a==255?32:a>>3;
                int srcR=mode==7?191:255,srcG=mode==7?63:0;
                int wantR=(srcR*w)>>5,wantG=(srcG*w)>>5,wantB=(255*(32-w))>>5;
                assert(rgds_gles_read_top(x,y,got));
                if(abs((int)got[0]-wantR)>1||abs((int)got[1]-wantG)>1||abs((int)got[2]-wantB)>1){
                    fprintf(stderr,"P2 RDP5 alpha mode=%d a=%d pose=%u got=%u,%u,%u expected=%d,%d,%d\n",
                        mode,i,pose,got[0],got[1],got[2],wantR,wantG,wantB);abort();}
            }
        }
        Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);assert(z);
        for(int i=0;i<N;i++){
            int x=10+19*(i%16),y=7+14*(i/16),idx=(x&3)|(((239-y)&3)<<2);
            int a=i,first=i,pass=1;
            if(mode==1||mode==7)pass=a>=128;
            if(mode==2)pass=a>=32;
            if(mode==3){int dy=239-y,ab=x^dy;
                int v0=(ab&1)*8+(dy&1)*4+(ab&2)+((dy&2)>>1);
                int threshold=16*v0+8;if(threshold<32)threshold=32;pass=a>=threshold;}
            if(mode==4)pass=a+magic[idx]>=128;
            if(mode==5)pass=first>=128;
            if(mode==6)pass=first+7-bayer[idx]>=128;
            assert((z[y*320+x]<0xffffffu)==pass);
        }
        rgds_gles_record_abort();
    }
    api->set_use_alpha(false);api->set_depth_test(false);api->set_depth_mask(false);
    puts("PASS: P2 RDP5 byte alpha, all 256 values x 8 modes, direct and all replay poses, independent RGB/Z oracle");
}

/* Exercise every fog register and shade byte with exact RDP5 weights,
 * including ordered shade alpha, nontrivial RGB and independent alpha.
 * The reference executable uses the original normalization and arrays. */
static void test_p2_fog_weights(void){
    static const uint8_t magic[16]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    static const uint8_t bayer[16]={0,4,1,5,4,0,5,1,3,7,2,6,7,3,6,2};
    struct GfxCombineConsts cc={.prim={213,117,23,177},.fog={17,201,239,0}};
    float v[39];
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    for(int cc9=0;cc9<2;cc9++)for(int mode=0;mode<4;mode++)for(int recorded=0;recorded<2;recorded++){
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        uint32_t flags=SHADER_OPT_ALPHA|SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|
            (cc9?RGDS_SHADER_OPT_CC9:0)|(mode==0?RGDS_SHADER_OPT_FOG_PRIM:0);
        if(mode>=2)flags|=RGDS_SHADER_OPT_SHADE_PATTERN|(mode==3?(RGDS_SHADER_OPT_ALPHA_BAYER|RGDS_SHADER_OPT_ALPHA_INVERT):0);
        use(direct(CCS_PRIM,CCS_PRIMA),flags);
        struct RgdsWorkStats before=rgds_gles_stats().work;
        for(int i=0;i<256;i++){
            int x=10+19*(i%16),y=7+14*(i/16);
            cc.fog[3]=(uint8_t)i;api->set_combine_consts(&cc);
            vertices(v,.033f,2.f*x/320.f-1.f,0,0,0,1,1,1,i/255.f);
            for(int j=0;j<3;j++)v[13*j+1]+=2.f*y/240.f-1.f;
            path_emit(v,recorded);
        }
        if(recorded)assert(rgds_gles_record_seal());
        struct RgdsWorkStats after=rgds_gles_stats().work;
        const char *raw=getenv("RGDS_P2R_RAW_REGISTERS");
        unsigned quantized=RGDS_P2_EFFECTIVE_STATE&&RGDS_P2_FOG_WEIGHTS&&(!raw||strcmp(raw,"1"));
        assert(after.quantized_register_merges-before.quantized_register_merges==
            (recorded&&mode==0&&quantized?224u:0u));
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top());
            for(int i=0;i<256;i++){
                int x=10+19*(i%16),y=7+14*(i/16),idx=(x&3)|(((239-y)&3)<<2);
                unsigned a=i+(mode==2?magic[idx]:mode==3?7-bayer[idx]:0);
                if(a>255)a=255;
                unsigned w=a>>3;
                uint8_t want[4],got[4];
                for(unsigned ch=0;ch<3;ch++)want[ch]=(uint8_t)((cc.fog[ch]*w+cc.prim[ch]*(32-w))>>5);
                want[3]=cc.prim[3];
                assert(rgds_gles_read_top(x,y,got));
                if(memcmp(got,want,4)){
                    fprintf(stderr,"P2 fog weights cc9=%d mode=%d byte=%d pose=%u got=%u,%u,%u,%u want=%u,%u,%u,%u\n",
                        cc9,mode,i,pose,got[0],got[1],got[2],got[3],want[0],want[1],want[2],want[3]);abort();}
            }
        }
        rgds_gles_record_abort();
    }
    puts("PASS: P2 primitive/shade RDP5 fog weights, 256 bytes x 4 modes x 2 combiners, exact RGBA, all poses");
}

/* Equivalent coverage thresholds can coalesce, while first-cycle
 * comparison and independent raw final blend weight must stay live.
 * Exercise both actual merged draws and forced state splits. */
static void test_p2r_quantized_registers(void){
    float v[39];struct GfxCombineConsts cc={.prim={255,0,0,255},.fog={0,255,0,64}};
    const char *raw=getenv("RGDS_P2R_RAW_REGISTERS");
    int quantized=RGDS_P2_EFFECTIVE_STATE&&(!raw||strcmp(raw,"1"));
    static const uint8_t refs[]={0,31,32,33};
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    for(int mode=0;mode<3;mode++){
        int split=mode==1,cycle0=mode==2;
        struct RgdsRenderStats before=rgds_gles_stats();
        assert(rgds_gles_record_begin());api->start_frame();
        api->set_depth_test(true);api->set_depth_mask(true);api->set_zmode_decal(false);
        api->set_use_alpha(false);
        use(direct(CCS_PRIM,CCS_SHADEA),RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|
            RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_COVERAGE32|
            (cycle0?RGDS_SHADER_OPT_ALPHA_CYCLE0:0));
        for(unsigned i=0;i<4;i++){
            cc.alpha_ref=refs[i];api->set_combine_consts(&cc);
            if(split)api->set_scissor((int)i,0,320-(int)i,240);
            vertices(v,.22f,-.75f+.5f*i,0,0,0,1,1,1,32.f/255.f);path_emit(v,1);
        }
        assert(rgds_gles_record_seal());
        struct RgdsRenderStats sealed=rgds_gles_stats();
        unsigned merges=quantized&&mode==0?2u:0u;
        assert(sealed.replay_merged_batches-before.replay_merged_batches==merges);
        assert(sealed.work.quantized_register_merges-before.work.quantized_register_merges==merges);
        for(unsigned pose=1;pose<=3;pose++){
            assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
            for(unsigned i=0;i<4;i++)expect_px(40+80*(int)i,120,i<3?255:0,0,0);
        }
        Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);assert(z);
        for(unsigned i=0;i<4;i++)assert((z[120*320+40+80*i]<0xffffffu)==(i<3));
        struct RgdsRenderStats after=rgds_gles_stats();
        assert(after.work.quantized_alpha_uniform_skips-sealed.work.quantized_alpha_uniform_skips==(quantized&&split?6u:0u));
        rgds_gles_record_abort();
    }
    for(int mode=0;mode<4;mode++){
        /* 64 and 71 share a five-bit fog weight; 72 differs. */
        struct RgdsRenderStats before=rgds_gles_stats();
        assert(rgds_gles_record_begin());api->start_frame();
        api->set_depth_test(false);api->set_depth_mask(false);api->set_zmode_decal(false);
        api->set_use_alpha(mode==1);
        uint32_t flags=RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_PRIM;
        if(mode!=2)flags|=RGDS_SHADER_OPT_FOG_RDP5;
        if(mode==1)flags|=RGDS_SHADER_OPT_BLEND_FOG_ALPHA;
        use(direct(CCS_PRIM,CCS_PRIMA),flags);
        static const uint8_t fogs[]={64,71,72};
        for(unsigned i=0;i<3;i++){
            cc.fog[3]=fogs[i];api->set_combine_consts(&cc);
            if(mode==3)api->set_scissor((int)i,0,320-(int)i,240);
            record_triangle(v,-.6f+.6f*i,0);
        }
        assert(rgds_gles_record_seal());
        struct RgdsRenderStats sealed=rgds_gles_stats();
        int enabled=quantized&&RGDS_P2_FOG_WEIGHTS;
        assert(sealed.replay_merged_batches-before.replay_merged_batches==(enabled&&mode==0?1u:0u));
        for(unsigned pose=1;pose<=3;pose++){
            assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
            if(mode==0||mode==3){
                expect_px(64,120,191,63,0);expect_px(160,120,191,63,0);expect_px(256,120,183,71,0);
            }else if(mode==1){
                uint8_t a[4],b[4];assert(rgds_gles_read_top(64,120,a)&&rgds_gles_read_top(160,120,b));
                assert(memcmp(a,b,4)); /* same fog, different raw blend weight */
            }
        }
        struct RgdsRenderStats after=rgds_gles_stats();
        assert(after.work.quantized_fog_uniform_skips-sealed.work.quantized_fog_uniform_skips==
            (enabled&&(mode==1||mode==3)?3u:0u));
        rgds_gles_record_abort();
    }
    api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    puts("PASS: exact effective fog and coverage registers, all poses, D24 and independent raw blend/cycle0");
}

/* Isolated runtime fallback in the same optimized executable,
 * without disabling any unrelated P2 compile switches. */
int run_p2r_register_reference_fixture(RgdsGetProc get){
    assert(setenv("RGDS_P2R_RAW_REGISTERS","1",1)==0);
    assert(rgds_gles_open(get));
    test_p2r_quantized_registers();
    struct RgdsRenderStats r=rgds_gles_stats();
    struct RgdsStallSpan span=rgds_gles_take_shader_stall_window();
    assert(span.calls&&span.calls==r.work.shader_create_timed+r.work.shader_create_clock_invalid);
    assert(span.invalid==r.work.shader_create_clock_invalid&&span.total_ns==r.work.shader_create_ns);
    assert(!rgds_gles_take_shader_stall_window().calls);
    rgds_gles_close();
    assert(unsetenv("RGDS_P2R_RAW_REGISTERS")==0);
    puts("PASS: isolated raw register fallback and shader stall window reset");
    return 0;
}

static void test_blend_plan(void){
    /* Raw SDK muxes, including G_RM_PASS, G_RM_FOG_SHADE_A,
     * G_RM_FOG_PRIM_A, RM_XLU_SURF, RM_ADD and the lens mask. */
    uint32_t pass=blend_mux(0,3,0,2,0),shadefog=blend_mux(3,2,0,0,0);
    uint32_t primfog=blend_mux(3,1,0,0,0),xlu=blend_mux(0,0,1,0,0);
    uint32_t add=blend_mux(0,1,1,2,0),fog=blend_mux(0,1,1,0,0);
    uint32_t shade=blend_mux(0,2,1,0,0),keep=blend_mux(2,3,1,0,0);
    const uint32_t force=0x4000u;
    struct RgdsBlendPlan p=rgds_gles_blend_plan(pass|(xlu>>2)|force,0);
    assert(p.kind==RGDS_BLEND_REPLACE&&!p.fog); /* inactive second mux */
    assert(rgds_gles_blend_plan(xlu,0).kind==RGDS_BLEND_REPLACE);
    assert(rgds_gles_blend_plan(xlu|force,0).kind==RGDS_BLEND_SRC_ALPHA);
    assert(rgds_gles_blend_plan(add|force,0).kind==RGDS_BLEND_FOG_ADD);
    assert(rgds_gles_blend_plan(keep|force,0).kind==RGDS_BLEND_KEEP);
    assert(rgds_gles_blend_plan(xlu|(xlu>>2)|force,1).kind==RGDS_BLEND_LEGACY);
    /* Unsupported first-memory feedback must not be silently fused. */
    assert(rgds_gles_blend_plan(xlu|(add>>2)|force,1).kind==RGDS_BLEND_LEGACY);
    static const struct {unsigned kind,fog;} want[]={
        {RGDS_BLEND_REPLACE,0},{RGDS_BLEND_SRC_ALPHA,0},{RGDS_BLEND_KEEP,0},
        {RGDS_BLEND_FOG_ALPHA,0},{RGDS_BLEND_SHADE_ALPHA,0},{RGDS_BLEND_FOG_ADD,0},
        {RGDS_BLEND_SRC_ALPHA,1},{RGDS_BLEND_SRC_ALPHA,2},{RGDS_BLEND_FOG_ADD,2},
        {RGDS_BLEND_REPLACE,1}
    };
    uint32_t raw[]={pass|force,xlu|force,keep|force,fog|force,shade|force,add|force,
        shadefog|(xlu>>2)|force,primfog|(xlu>>2)|force,primfog|(add>>2)|force,
        shadefog|(xlu>>2)};
    float v[39];struct GfxCombineConsts cc={.prim={255,0,0,192},.fog={0,255,0,128}};
    rgds_gles_select_resolution(0);rgds_gles_record_abort();
    for(unsigned i=0;i<sizeof raw/sizeof raw[0];i++){
        p=rgds_gles_blend_plan(raw[i],i>=6);
        assert(p.kind==want[i].kind&&p.fog==want[i].fog);
        for(int recorded=0;recorded<=1;recorded++)
          for(int reject=0;reject<=1;reject++){
            if(recorded)assert(rgds_gles_record_begin());
            api->start_frame();api->set_depth_test(false);api->set_depth_mask(false);
            api->set_zmode_decal(false);api->set_use_alpha(false);
            use(direct(CCS_SHADE,CCS_1),0);
            vertices(v,.9f,0,0,0,0,0,0,1,1);path_emit(v,recorded);
            cc.alpha_ref=reject?200:128;cc.fog[3]=128;api->set_combine_consts(&cc);
            api->set_depth_test(true);api->set_depth_mask(true);
            int blend=p.kind!=RGDS_BLEND_REPLACE;
            uint32_t flags=rgds_gles_blend_flags(p);
            api->set_use_alpha(blend!=0);
            flags|=rgds_gles_alpha_flags_full(1,blend&&!flags,0,1,0);
            if(p.fog)flags|=SHADER_OPT_FOG;
            if(p.fog==2)flags|=RGDS_SHADER_OPT_FOG_PRIM;
            use(direct(CCS_PRIM,CCS_PRIM),flags);
            vertices(v,.7f,0,0,0,0,1,1,1,64.f/255.f);path_emit(v,recorded);
            if(recorded){
                assert(rgds_gles_record_seal());
                cc.fog[3]=255;api->set_combine_consts(&cc);
            }
            float w=1.f;
            if(p.kind==RGDS_BLEND_SRC_ALPHA)w=192.f/255.f;
            if(p.kind==RGDS_BLEND_KEEP||reject)w=0;
            if(p.kind==RGDS_BLEND_FOG_ALPHA&&!reject)w=128.f/255.f;
            if(p.kind==RGDS_BLEND_SHADE_ALPHA&&!reject)w=64.f/255.f;
            if(p.kind==RGDS_BLEND_FOG_ADD&&!reject)w=128.f/383.f;
            float q=p.fog==1?64.f/255.f:p.fog==2?128.f/255.f:0.f;
            for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
                if(recorded)assert(rgds_gles_draw_recorded(pose));
                assert(rgds_gles_finish_top());
                expect_px(160,120,(int)(255*w*(1-q)+.5f),(int)(255*w*q+.5f),
                          (int)(255*(1-w)+.5f));
            }
            Port3ds_RequestDepth();int width=0,height=0;
            const uint32_t *z=Port3ds_GetDepth(&width,&height);
            assert(z&&width==RGDS_W&&height==RGDS_H);
            assert((z[120*width+160]<0xffffffu)==!reject);
            rgds_gles_record_abort();
          }
    }
    api->set_use_alpha(false);
    puts("PASS: active blender cycle, local pass/fog plus final memory mix, fog/ shade weights, normalized ADD and keep-color");
}

/* Exercise actual full-row, partial-row, unchanged and disjoint edits.
 * Compare every lower RGBA byte with the original CPU buffer after
 * composing, including alpha. Resume must re-upload even identical data. */
static void test_p2_panel_dirty(RgdsGetProc get){
    static uint8_t rgba[320*240*4],readback[320*240*4];
    const unsigned stride=320u*4u;
    typedef void (*Read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    Read read;void *proc=get("glReadPixels");memcpy(&read,&proc,sizeof proc);
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    rgds_perf_overlay_set_enabled(0);
    rgds_gles_set_presentation_filter(0,0);rgds_gles_set_menu_visible(0);
    assert(rgds_gles_verify_state()&&rgds_gles_probe_top());
    for(unsigned y=0;y<240;y++)for(unsigned x=0;x<320;x++){
        size_t off=(y*320u+x)*4u;
        rgba[off]=(uint8_t)(x+y);rgba[off+1]=(uint8_t)(x*3u+y*5u);
        rgba[off+2]=(uint8_t)(255u-y);rgba[off+3]=(uint8_t)(x*7u+y);
    }
    const unsigned rows[6]={240,0,1,101,240,240};
    struct RgdsRenderStats before=rgds_gles_stats();
    for(unsigned i=0;i<6;i++){
        if(i==2){for(unsigned x=0;x<320;x++)rgba[73u*stride+x*4u+1]^=0x9a;}
        if(i==3){rgba[20u*stride+3]^=0xff;rgba[120u*stride+7]^=0x37;}
        if(i==4){rgba[0]^=1;rgba[239u*stride+2]^=1;}
        if(i==5)assert(rgds_gles_verify_state());
        struct RgdsRenderStats a=rgds_gles_stats();
        assert(rgds_gles_bottom(rgba));
        struct RgdsRenderStats b=rgds_gles_stats();
        unsigned uploaded=RGDS_P2_PANEL_DIRTY?rows[i]:240u;
        assert(b.bottom_uploads-a.bottom_uploads==(uploaded?1u:0u));
        assert(b.bottom_upload_bytes-a.bottom_upload_bytes==(uint64_t)uploaded*stride);
        assert(b.bottom_unchanged-a.bottom_unchanged==(uploaded?0u:1u));
        assert(b.bottom_partial_uploads-a.bottom_partial_uploads==(uploaded&&uploaded<240u?1u:0u));
        assert(rgds_gles_compose(320,480));
        read(0,0,320,240,GL_RGBA,GL_UNSIGNED_BYTE,readback);
        for(unsigned y=0;y<240;y++)assert(!memcmp(readback+(239u-y)*stride,rgba+y*stride,stride));
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.bottom_upload_bytes-before.bottom_upload_bytes==
        (uint64_t)(RGDS_P2_PANEL_DIRTY?822u:1440u)*stride);
    puts("PASS: P2.7.3 dirty panel rows 240/0/1/101/240/240, complete RGBA including alpha, forced full resume");
}

/* Index-level stress at the real program capacity, with a forced
 * 64-entry collision chain and exact flags. No need to compile 1024
 * GLES programs just to test the bounded host-side table. */
static void test_p2_shader_index(void){
    static struct RgdsShaderIndex index;
    static uint64_t keys[RGDS_SHADER_INDEX_LIMIT];
    static uint32_t flags[RGDS_SHADER_INDEX_LIMIT];
    unsigned bucket=rgds_shader_bucket(0,0),n=0;
    memset(&index,0,sizeof index);
    for(uint64_t key=0;n<64u;key++){
        uint32_t f=(uint32_t)(key>>3);
        if(rgds_shader_bucket(key,f)!=bucket)continue;
        keys[n]=key;flags[n]=f;
        assert(rgds_shader_index_add(&index,key,f,n+1u));n++;
    }
    /* Identical key, distinct flag words are distinct entries. */
    keys[n]=UINT64_C(0xfedcba9876543210);flags[n]=1;
    assert(rgds_shader_index_add(&index,keys[n],flags[n],n+1u));n++;
    keys[n]=keys[n-1];flags[n]=2;
    assert(rgds_shader_index_add(&index,keys[n],flags[n],n+1u));n++;
    assert(!rgds_shader_index_add(&index,keys[0],flags[0],n+1u)&&index.count==n);
    assert(!rgds_shader_index_add(&index,0,0,0));
    for(;n<RGDS_SHADER_INDEX_LIMIT;n++){
        keys[n]=UINT64_C(0x8000000000000000)+n;flags[n]=n*2654435761u;
        assert(rgds_shader_index_add(&index,keys[n],flags[n],n+1u));
    }
    assert(index.count==RGDS_SHADER_INDEX_LIMIT);
    assert(!rgds_shader_index_add(&index,UINT64_MAX,0,n+1u));
    unsigned probes=0;
    for(unsigned i=0;i<n;i++){
        unsigned p=0;
        assert(rgds_shader_index_find(&index,keys[i],flags[i],&p)==i+1u);
        assert(p>=1&&p<=RGDS_SHADER_INDEX_BUCKETS);probes+=p;
    }
    unsigned p=0;
    assert(!rgds_shader_index_find(&index,UINT64_MAX,0,&p)&&p<=RGDS_SHADER_INDEX_BUCKETS);
    assert(!rgds_shader_index_find(&index,UINT64_C(0xfedcba9876543210),3,NULL));
    /* Compare work to the exact linear search over the same pool. */
    assert(probes<n*(n+1u)/2u);
    printf("PASS: P2.8.2 exact %u-slot index, 64 forced collisions, %u lookup probes vs %u linear, capacity and flags\n",
        n,probes,n*(n+1u)/2u);
    memset(&index,0,sizeof index);
    assert(!rgds_shader_index_find(&index,keys[0],flags[0],NULL));
    assert(rgds_shader_index_add(&index,keys[0],flags[0],1));
    /* Actual API: two live program pointers with same mux and different
     * flags; a cache hit may not compile or replace either object. */
    uint64_t key=direct(CCS_ENV,CCS_PRIMA);
    struct ShaderProgram *a=api->create_and_load_new_shader(key,SHADER_OPT_ALPHA);
    struct ShaderProgram *b=api->create_and_load_new_shader(key,SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9);
    assert(a&&b&&a!=b);
    struct RgdsRenderStats before=rgds_gles_stats();
    for(unsigned i=0;i<128;i++){
        assert(api->lookup_shader(key,SHADER_OPT_ALPHA)==a);
        assert(api->lookup_shader(key,SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9)==b);
    }
    assert(api->create_and_load_new_shader(key,SHADER_OPT_ALPHA)==a);
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.shader_program_creates==before.shader_program_creates);
    assert(after.shader_lookup_requests-before.shader_lookup_requests==257);
    assert(after.shader_lookup_hits-before.shader_lookup_hits==257);
}

/* A/B/A materials: reuse uniforms across intervening programs and
 * independent texture/sampler bindings across an unused unit. One
 * later A changes the live alpha; never reuse a stale value. */
static void test_p2_scoped_replay(RgdsGetProc get){
    uint8_t tex_a[]={255,0,0,255,0,255,0,255};
    uint8_t tex_b[]={0,0,255,255,255,255,0,255};
    const uint8_t want[7][4]={{0,255,0,201},{255,255,255,255},{0,255,0,201},
        {255,0,0,201},{255,255,255,255},{0,0,255,113},{255,255,0,113}};
    const uint64_t a=direct(CCS_TEX0,CCS_PRIMA),b=direct(CCS_SHADE,CCS_1);
    const uint32_t af=RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|SHADER_OPT_TEX0;
    struct GfxCombineConsts cc={.prim={255,255,255,201}};
    float v[39];uint8_t px[4];
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    unsigned ta=api->new_texture(),tb=api->new_texture();
    api->select_texture(0,ta);api->upload_texture(tex_a,2,1);
    api->select_texture(0,tb);api->upload_texture(tex_b,2,1);
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(false);api->set_depth_mask(false);api->set_zmode_decal(false);
    api->set_use_alpha(false);
    for(unsigned i=0;i<7;i++){
        if(i==1||i==4)use(b,0);
        else{
            use(a,af);
            cc.prim[3]=i>=5?113:201;api->set_combine_consts(&cc);
            api->select_texture(0,i>=5?tb:ta);
            api->set_sampler_parameters(0,false,(i==3||i==5)?0:2,2);
        }
        record_triangle(v,2.f*(25.f+45.f*i)/320.f-1.f,1.25f);
    }
    assert(rgds_gles_record_seal());
    struct RgdsRenderStats before=rgds_gles_stats();
    for(unsigned pose=1;pose<=3;pose++){
        assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
        for(unsigned i=0;i<7;i++){
            assert(rgds_gles_read_top(25+45*(int)i,120,px));
            if(memcmp(px,want[i],4)){
                fprintf(stderr,"P2 scoped replay pose=%u batch=%u got=%u,%u,%u,%u want=%u,%u,%u,%u\n",
                    pose,i,px[0],px[1],px[2],px[3],want[i][0],want[i][1],want[i][2],want[i][3]);abort();
            }
        }
        /* Composition and depth readback cannot keep a cached scope
         * alive. The next pose must reinstall its first program/units. */
        assert(rgds_gles_compose(320,480));
        if(pose==3){Port3ds_RequestDepth();assert(Port3ds_GetDepth(NULL,NULL));}
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    assert(after.draws-before.draws==21&&after.triangles-before.triangles==21);
    assert(after.replay_uniform_revisits-before.replay_uniform_revisits==(RGDS_P2_SCOPED_REPLAY?9u:0u));
    assert(after.replay_texture_bind_skips-before.replay_texture_bind_skips==(RGDS_P2_SCOPED_REPLAY?9u:0u));
    assert(after.replay_sampler_bind_skips-before.replay_sampler_bind_skips==(RGDS_P2_SCOPED_REPLAY?6u:0u));
    expect_default(get,25,360,0,255,0);expect_default(get,250,360,0,0,255);
    rgds_gles_record_abort();
    /* Resume invalidates all logical texture selections; index stays
     * valid on the same verified context but no replay state survives. */
    assert(rgds_gles_verify_state());
    assert(api->lookup_shader(a,af));
    puts("PASS: P2.8.3 per-pass A/B/A uniforms, separate texture/sampler bindings, live alpha changes, exact RGBA and reset at composition/resume");
}

/* Five distinct material classes in three actual upper passes plus
 * exactly one eager/deferred canonical. No composition double count. */
static void test_p2_work_census(void){
    float v[39];uint8_t rgba[4];
    struct GfxCombineConsts cc={.alpha_ref=128,.prim={255,255,255,255}};
    rgds_gles_record_abort();assert(rgds_gles_prepare_resolution(2,640,480));rgds_gles_select_resolution(2);
    assert(rgds_gles_record_begin());api->start_frame();
    api->set_depth_test(true);api->set_depth_mask(true);api->set_zmode_decal(false);
    api->set_use_alpha(false);api->set_combine_consts(&cc);
    use(direct(CCS_SHADE,CCS_1),0);record_triangle(v,-.75f,0);
    use(direct(CCS_SHADE,CCS_SHADEA),SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD);
    record_triangle(v,-.25f,0);
    api->set_use_alpha(true);use(direct(CCS_SHADE,CCS_SHADEA),SHADER_OPT_ALPHA);record_triangle(v,.25f,0);
    use(direct(CCS_SHADE,CCS_1),RGDS_SHADER_OPT_KEEP_COLOR|SHADER_OPT_ALPHA);record_triangle(v,.75f,0);
    api->set_use_alpha(false);api->set_depth_mask(false);api->set_zmode_decal(true);
    use(direct(CCS_SHADE,CCS_1),0);record_triangle(v,-.75f,0);
    assert(rgds_gles_record_seal());
    struct RgdsRenderStats b=rgds_gles_stats();
    for(unsigned pose=1;pose<=3;pose++)assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
    struct RgdsRenderStats a=rgds_gles_stats();
    assert(a.work.pass_clears[RGDS_WORK_UPPER]-b.work.pass_clears[RGDS_WORK_UPPER]==3);
    assert(a.work.pass_clears[RGDS_WORK_CANONICAL]-b.work.pass_clears[RGDS_WORK_CANONICAL]==(RGDS_P2_LAZY_CANONICAL?0u:1u));
    assert(rgds_gles_read_top(160,120,rgba));
    struct RgdsRenderStats z=rgds_gles_stats();
    assert(z.work.pass_clears[RGDS_WORK_CANONICAL]-b.work.pass_clears[RGDS_WORK_CANONICAL]==1);
    assert(z.work.target_draws[RGDS_WORK_CANONICAL]-b.work.target_draws[RGDS_WORK_CANONICAL]==5);
    assert(z.work.target_draws[RGDS_WORK_UPPER]-b.work.target_draws[RGDS_WORK_UPPER]==15);
    assert(z.work.target_draws[RGDS_WORK_PREVIEW]==b.work.target_draws[RGDS_WORK_PREVIEW]);
    assert(z.draws-b.draws==20&&z.triangles-b.triangles==20);
    for(unsigned i=0;i<RGDS_WORK_CLASSES;i++){
        assert(z.work.material_draws[i]-b.work.material_draws[i]==4);
        assert(z.work.material_triangles[i]-b.work.material_triangles[i]==4);
    }
    assert(z.work.discard_draws-b.work.discard_draws==8);
    assert(z.work.read_calls-b.work.read_calls==1&&z.work.read_rgba_bytes-b.work.read_rgba_bytes==4);
    assert(z.work.fbo_binds>b.work.fbo_binds);
    assert(z.replay_pose_draws-b.replay_pose_draws==3);
    assert(z.work.texture_uploads==b.work.texture_uploads);
    assert(rgds_gles_compose(320,480));
    assert(rgds_gles_stats().draws==z.draws);
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    api->set_zmode_decal(false);api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    puts("PASS: P2.1.4 five classes, actual geometry and target clears, one RGBA read, deferred canonical, composition separate");
}

/* First-cycle alpha observes only its live mux operands. Two texture
 * units are used by the final RGB regardless of the threshold result.
 * Exercise each early dependency (0/1/both/none), cancellation, initial
 * COMBINED=0, point/3-point and mid-texel, exact threshold equality and
 * all replay poses. The independent expected RGB uses the signed
 * integer product, not the optimized shader as an oracle. */
static void test_p2_deferred_alpha_samples(void){
    static const uint8_t color[2][3]={{51,102,153},{198,76,34}};
    const uint64_t rgb_mux=source(0,0,3,CCS_TEX0)|
        source(1,0,0,CCS_TEX1)|source(1,0,1,CCS_COMB)|
        source(1,0,2,CCS_ENVA)|source(1,0,3,CCS_COMB)|
        source(1,1,3,CCS_ENV);
    const uint64_t alphas[]={
        source(0,1,3,CCS_TEX0A),source(0,1,3,CCS_TEX1A),source(0,1,3,CCS_PRIM),
        source(0,1,0,CCS_TEX0)|source(0,1,1,CCS_TEX0)|source(0,1,2,CCS_TEX1)|source(0,1,3,CCS_PRIM),
        source(0,1,0,CCS_TEX0)|source(0,1,1,CCS_TEX1)|source(0,1,2,CCS_COMBA)|source(0,1,3,CCS_PRIM),
        source(0,1,0,CCS_TEX0)|source(0,1,1,CCS_TEX1)|source(0,1,2,CCS_ENVA)|source(0,1,3,CCS_TEX1)
    };
    float v[39];uint8_t tex[16],px[4];
    unsigned ids[2]={api->new_texture(),api->new_texture()};
    uint8_t expected[4];
    for(unsigned i=0;i<3;i++){
        /* Small positive byte-domain values and C=128 cannot wrap. */
        int x=cc9_eq_scalar(color[1][i],color[0][i],128,color[0][i]);
        assert(x>=0&&x<=255);expected[i]=(uint8_t)x;
    }
    expected[3]=128;
    rgds_gles_record_abort();rgds_gles_select_resolution(0);
    for(unsigned k=0;k<sizeof alphas/sizeof alphas[0];k++)
      for(unsigned pass=0;pass<2;pass++)for(int filter=0;filter<2;filter++)
      for(int recorded=0;recorded<2;recorded++){
        rgds_gles_record_abort();
        if(recorded)assert(rgds_gles_record_begin());
        api->start_frame();api->set_depth_test(true);api->set_depth_mask(true);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        for(unsigned u=0;u<2;u++){
            for(unsigned j=0;j<4;j++){
                memcpy(tex+4*j,color[u],3);tex[4*j+3]=(uint8_t)(127+pass);
            }
            api->select_texture(u,ids[u]);api->upload_texture(tex,2,2);
            api->set_sampler_parameters(u,filter!=0,(k+u)%3,(k+2*u)%3);
        }
        struct GfxCombineConsts cc={.prim={255,255,255,(uint8_t)(127+pass)},.env={0,0,0,128},.alpha_ref=128};
        api->set_combine_consts(&cc);
        use(rgb_mux|alphas[k],SHADER_OPT_ALPHA|SHADER_OPT_TEX0|SHADER_OPT_TEX1|
            RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_ALPHA_THRESHOLD|
            RGDS_SHADER_OPT_MID_TEXEL|((k&1)?RGDS_SHADER_OPT_AFFINE_UV:0));
        vertices(v,.8f,0,0,.5f,.5f,1,1,1,1);path_emit(v,recorded);
        if(recorded)assert(rgds_gles_record_seal());
        for(unsigned pose=1;pose<=(recorded?3u:1u);pose++){
            if(recorded)assert(rgds_gles_draw_recorded(pose));
            assert(rgds_gles_finish_top()&&rgds_gles_read_top(160,120,px));
            const uint8_t black[]={0,0,0,255};
            if(memcmp(px,pass?expected:black,4)){
                fprintf(stderr,"P2 deferred alpha key=%u pass=%u filter=%d pose=%u got=%u,%u,%u,%u\n",k,pass,filter,pose,px[0],px[1],px[2],px[3]);abort();
            }
        }
        Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);
        assert(z&&((z[120*320+160]<0xffffffu)==!!pass));
      }
    rgds_gles_record_abort();
    api->set_depth_test(false);api->set_depth_mask(false);
    puts("PASS: P2.3.5 deferred later-only samples, six mux dependency cases, exact RGBA/D24, point/mid-texel and three poses");
}

/* Only skip work whose scissor is empty or whose static alpha
 * necessarily rejects every fragment. Compare against immediate GLES
 * (never elided) for every canonical case, plus full stacked images
 * across default/reference CI, forced and deferred canonical paths.
 * Draw order includes a later state-sensitive sentinel. */
static void p244_emit(float v[39],int recorded,int move){
    if(!recorded){api->draw_triangles(v,39,1);return;}
    float alt[24];
    for(int i=0;i<3;i++){
        memcpy(alt+8*i,v+13*i,4*sizeof(float));
        memcpy(alt+8*i+4,v+13*i,4*sizeof(float));
        if(move){alt[8*i]-=.13f;alt[8*i+4]+=.11f;}
    }
    assert(rgds_gles_record_batch(v,alt,3));
}
static void p244_scene(unsigned k,int recorded){
    float v[39];
    struct GfxCombineConsts cc={.prim={255,0,0,127},.env={0,0,0,255},.alpha_ref=128};
    uint64_t key=direct(CCS_PRIM,CCS_PRIMA);
    uint32_t flags=SHADER_OPT_ALPHA|RGDS_SHADER_OPT_CC9;
    int x=0,y=0,width=320,height=240,blended=0,depthmask=1;
    switch(k){
    case 0:width=0;break;
    case 1:height=0;break;
    case 2:x=-10;width=10;break;
    case 3:x=320;width=10;break;
    case 4:y=-10;height=10;break;
    case 5:y=240;height=10;break;
    case 6:x=-5;width=165;break; /* partially intersects: retain */
    case 7:flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD;break;
    case 8:flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD;cc.prim[3]=128;break;
    case 9: /* first alpha rejected even though final alpha passes */
        flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_ALPHA_CYCLE0;
        key=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_PRIMA)|
            source(1,0,3,CCS_COMB)|source(1,1,3,CCS_ENVA);break;
    case 10: /* first threshold passes, final coverage rejects */
        flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_COVERAGE32;
        cc.prim[3]=128;cc.env[3]=31;
        key=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_PRIMA)|
            source(1,0,3,CCS_COMB)|source(1,1,3,CCS_ENVA);break;
    case 11:flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_ALPHA_PATTERN;break;
    case 12:flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD;key=direct(CCS_PRIM,CCS_SHADEA);break;
    case 13:cc.prim[3]=0;blended=1;break; /* zero blend may still write depth */
    case 14:flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD;
        key=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_PRIMA)|
            source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);break;
    case 15: /* initial combined multiplier is exactly zero */
        flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD;
        key=source(0,0,3,CCS_PRIM)|source(0,1,0,CCS_SHADEA)|source(0,1,2,CCS_COMBA)|source(0,1,3,CCS_PRIMA)|
            source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);break;
    case 16:flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_COVERAGE32;
        cc.alpha_ref=0;cc.prim[3]=31;break;
    case 17:flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD|RGDS_SHADER_OPT_ALPHA_CVG_ONE;break;
    case 18: /* explicitly do NOT remove ordinary zero-alpha blending */
        cc.prim[3]=0;blended=1;depthmask=0;break;
    case 19: /* A=B cancellation despite shade dependency */
        flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD;
        key=source(0,0,3,CCS_PRIM)|source(0,1,0,CCS_SHADEA)|source(0,1,1,CCS_SHADEA)|
            source(0,1,2,CCS_ENVA)|source(0,1,3,CCS_PRIMA)|
            source(1,0,3,CCS_COMB)|source(1,1,3,CCS_COMBA);break;
    case 20: /* runtime COMBINED zero is not a source-proven product collapse */
        flags|=RGDS_SHADER_OPT_ALPHA_THRESHOLD;cc.prim[3]=0;
        key=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_PRIMA)|
            source(1,0,3,CCS_COMB)|source(1,1,0,CCS_SHADEA)|source(1,1,2,CCS_COMBA)|source(1,1,3,CCS_PRIMA);
        break;
    default:abort();
    }
    api->start_frame();api->set_depth_test(true);api->set_depth_mask(true);
    api->set_zmode_decal(false);api->set_use_alpha(false);api->set_scissor(0,0,320,240);
    use(direct(CCS_SHADE,CCS_1),0);
    vertices(v,1,0,.5f,0,0,0,0,1,1);
    v[0]=-1;v[1]=-1;v[13]=3;v[14]=-1;v[26]=-1;v[27]=3;
    p244_emit(v,recorded,0);
    api->set_scissor(x,y,width,height);api->set_depth_mask(depthmask!=0);
    api->set_use_alpha(blended!=0);api->set_combine_consts(&cc);use(key,flags);
    vertices(v,.65f,0,0,0,0,1,1,1,0);p244_emit(v,recorded,1);
    api->set_depth_mask(true);api->set_use_alpha(false);api->set_scissor(0,0,320,240);
    use(direct(CCS_SHADE,CCS_1),0);
    vertices(v,.15f,.8f,-.5f,0,0,0,1,0,1);p244_emit(v,recorded,0);
}
static void test_p2_safe_elisions(RgdsGetProc get){
    static uint8_t ref[320*240*4],actual[320*240*4],stack[320*480*4],forced[320*480*4];
    static uint32_t depth[320*240];
    typedef void (*Read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    Read read;void *proc=get("glReadPixels");memcpy(&read,&proc,sizeof read);
    const char *out=getenv("RGDS_P2_ELISION_DUMP");
    FILE *dump=out?fopen(out,"wb"):NULL;if(out)assert(dump);
    rgds_gles_record_abort();rgds_gles_set_presentation_filter(0,0);
    rgds_gles_set_menu_visible(0);rgds_gles_set_dither_enabled(1);
    assert(rgds_gles_prepare_resolution(2,640,480));
    for(unsigned k=0;k<21;k++){
        rgds_gles_select_resolution(0);p244_scene(k,0);
        assert(rgds_gles_finish_top()&&rgds_gles_debug_capture_top(ref,sizeof ref));
        Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);assert(z);memcpy(depth,z,sizeof depth);
        unsigned empty=k<6?1u:0u;
        unsigned alpha=k==7||k==9||k==10||k==14||k==15||k==16||k==17||k==19;
        unsigned skip=(empty&&RGDS_P2_ELIDE_EMPTY_SCISSOR)||(alpha&&RGDS_P2_ELIDE_CONST_ALPHA&&RGDS_P2_CC9_SPECIALIZE);
        /* Direct reference sees actual state; explicit center checks for
         * rejects, exact threshold equality and transparent depth write. */
        const uint8_t *center=ref+4*(120*320+160);
        if(empty||alpha||k==12||k==13||k==18||k==20){
            assert(center[0]==0&&center[1]==0&&center[2]==255);
        }else if(k==8)assert(center[0]==255&&center[2]==0);
        if(k==13)assert(depth[120*320+160]<depth[120*320+30]);
        for(int upper=0;upper<2;upper++){
            struct RgdsWorkStats census_before=rgds_gles_stats().work;
            assert(rgds_gles_record_begin());p244_scene(k,1);assert(rgds_gles_record_seal());
            struct RgdsWorkStats census_after=rgds_gles_stats().work;
            /* Case 8 equality passes; case 7 one below never passes,
             * shade/ordered patterns cannot be proven by the subset.
             * Coverage and cycle-0 reject cases must stay excluded. */
            unsigned candidate=RGDS_P2_CC9_SPECIALIZE&&k==8;
            assert(census_after.alpha_pass_candidates-census_before.alpha_pass_candidates==candidate);
            assert(census_after.alpha_pass_candidate_triangles-census_before.alpha_pass_candidate_triangles==candidate);
            rgds_gles_select_resolution(upper?2:0);
            struct RgdsRenderStats b=rgds_gles_stats();
            for(unsigned pose=1;pose<=3;pose++){
                assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top()&&rgds_gles_compose(320,480));
                read(0,0,320,480,GL_RGBA,GL_UNSIGNED_BYTE,stack);
                if(dump)assert(fwrite(stack,1,sizeof stack,dump)==sizeof stack);
            }
            memcpy(forced,stack,sizeof forced);
            assert(rgds_gles_debug_capture_top(actual,sizeof actual)&&!memcmp(actual,ref,sizeof ref));
            Port3ds_RequestDepth();z=Port3ds_GetDepth(NULL,NULL);assert(z&&!memcmp(z,depth,sizeof depth));
            struct RgdsRenderStats q=rgds_gles_stats();
            unsigned passes=upper?4:3;
            assert(q.draws-b.draws==passes*(3u-skip)&&q.triangles-b.triangles==passes*(3u-skip));
            assert(q.work.empty_scissor_draws_elided-b.work.empty_scissor_draws_elided==passes*empty*RGDS_P2_ELIDE_EMPTY_SCISSOR);
            assert(q.work.const_alpha_draws_elided-b.work.const_alpha_draws_elided==passes*alpha*RGDS_P2_ELIDE_CONST_ALPHA*RGDS_P2_CC9_SPECIALIZE);
            assert(q.replay_pose_draws-b.replay_pose_draws==3);
            if(upper){
                rgds_gles_require_canonical();
                assert(rgds_gles_draw_recorded(3)&&rgds_gles_finish_top()&&rgds_gles_compose(320,480));
                assert(rgds_gles_debug_capture_stacked(320,480,stack,sizeof stack)&&!memcmp(stack,forced,sizeof stack));
                assert(rgds_gles_debug_capture_top(actual,sizeof actual)&&!memcmp(actual,ref,sizeof ref));
                Port3ds_RequestDepth();z=Port3ds_GetDepth(NULL,NULL);assert(z&&!memcmp(z,depth,sizeof depth));
            }
            if(dump){
                assert(fwrite(actual,1,sizeof actual,dump)==sizeof actual);
                assert(fwrite(z,1,sizeof depth,dump)==sizeof depth);
            }
            rgds_gles_record_abort();
        }
    }
    if(dump)assert(fclose(dump)==0);
    /* All-empty record still submits its first batch; logo-marked and
     * preview records never use the new elisions. */
    for(int logo=0;logo<2;logo++){
        float v[39];rgds_gles_select_resolution(0);assert(rgds_gles_record_begin());api->start_frame();
        api->set_depth_test(false);api->set_depth_mask(false);api->set_zmode_decal(false);api->set_use_alpha(false);
        use(direct(CCS_SHADE,CCS_1),0);
        if(logo)rgds_gles_record_logo_mark(0);
        for(unsigned i=0;i<3;i++){api->set_scissor(320+(int)i,0,2,240);record_triangle(v,0,0);}
        if(logo)rgds_gles_record_logo_mark(1);
        assert(rgds_gles_record_seal());struct RgdsRenderStats b=rgds_gles_stats();
        assert(rgds_gles_draw_recorded(3)&&rgds_gles_finish_top());
        struct RgdsRenderStats a=rgds_gles_stats();
        assert(a.draws-b.draws==(logo||!RGDS_P2_ELIDE_EMPTY_SCISSOR?3u:1u));
        expect_px(160,120,0,0,0);rgds_gles_record_abort();
    }
    rgds_gles_select_resolution(0);api->set_depth_test(false);api->set_depth_mask(false);api->set_use_alpha(false);
    puts("PASS: P2.4 exact scissor/constant-alpha elisions, 21 cases, all poses, 320/640, eager/lazy D24/RGBA, first draw and logo preserved");
}

/* Laboratory: render separately with original and proven-pass flags.
 * No production selector, no altered shader emitter, no runtime
 * cache policy. All three real poses, two upper presets, full pixels
 * and canonical D24 must agree. */
int run_p6_alpha_pass_fixture(RgdsGetProc get){
    /* Intermediate display poses intentionally have no canonical depth.
     * Read the actual composed default FBO, like the P2.4 pose fixture,
     * instead of imposing a canonical-ready debug capture contract. */
    typedef void (*Read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    typedef GLenum (*Error)(void);
    Read read;Error error;void *proc=get("glReadPixels");memcpy(&read,&proc,sizeof read);
    proc=get("glGetError");memcpy(&error,&proc,sizeof error);
    assert(read&&error);
    real_get=get;
    assert(rgds_gles_open(counted_get));api->init();
    assert(rgds_gles_prepare_resolution(2,640,480));
    rgds_gles_set_dither_enabled(0);
    uint8_t tex[2][16]={
        {20,80,150,16, 90,30,210,64, 180,200,40,128, 230,20,80,255},
        {220,30,60,255, 10,240,140,31, 80,120,160,127, 200,170,50,32}
    };
    unsigned ids[2]={api->new_texture(),api->new_texture()};
    for(unsigned u=0;u<2;u++){
        api->select_texture(u,ids[u]);api->upload_texture(tex[u],2,2);
        api->set_sampler_parameters(u,true,u,2);
    }
    static uint8_t lower[320*240*4],stack[3][320*480*4],actual[320*480*4];
    static uint8_t color[320*240*4],now[320*240*4];
    static uint32_t depth[320*240];
    for(size_t i=0;i<sizeof lower;i+=4){lower[i]=19;lower[i+1]=83;lower[i+2]=157;lower[i+3]=255;}
    assert(rgds_gles_bottom(lower));
    unsigned comparisons=0;
    for(unsigned k=0;k<10;k++){
        uint64_t key=direct(CCS_PRIM,CCS_PRIMA);
        uint32_t flags=RGDS_SHADER_OPT_CC9|SHADER_OPT_ALPHA|RGDS_SHADER_OPT_ALPHA_THRESHOLD;
        struct GfxCombineConsts cc={.prim={219,66,135,128},.env={51,177,220,32},.fog={31,209,77,80},
            .alpha_ref=128,.lod_frac=127,.prim_lod_frac=92};
        int blend=0,write=1;
        switch(k){
        case 0:break; /* inclusive final threshold */
        case 1:flags|=RGDS_SHADER_OPT_COVERAGE32;cc.alpha_ref=0;cc.prim[3]=32;break;
        case 2:flags|=RGDS_SHADER_OPT_ALPHA_CYCLE0|RGDS_SHADER_OPT_COVERAGE32;
            key=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_PRIMA)|source(1,0,3,CCS_COMB)|source(1,1,3,CCS_ENVA);break;
        case 3: /* First alpha constant; later texture alpha remains live. */
            flags|=RGDS_SHADER_OPT_ALPHA_CYCLE0|SHADER_OPT_TEX0|SHADER_OPT_TEX1|RGDS_SHADER_OPT_MID_TEXEL|RGDS_SHADER_OPT_AFFINE_UV;
            key=source(0,0,3,CCS_TEX0)|source(0,1,3,CCS_PRIMA)|source(1,0,0,CCS_TEX1)|
                source(1,0,1,CCS_COMB)|source(1,0,2,CCS_PRIMLODF)|source(1,0,3,CCS_COMB)|source(1,1,3,CCS_TEX1A);
            blend=1;write=0;break;
        case 4:cc.alpha_ref=cc.prim[3]=0;blend=1;break; /* zero alpha still writes depth */
        case 5:key=direct(CCS_PRIM,CCS_1);cc.alpha_ref=255;blend=1;flags|=RGDS_SHADER_OPT_BLEND_RDP5;break;
        case 6:flags|=SHADER_OPT_FOG|RGDS_SHADER_OPT_FOG_RDP5|RGDS_SHADER_OPT_FOG_PRIM|RGDS_SHADER_OPT_RGB555;
            key|=source(0,1,0,CCS_SHADEA)|source(0,1,2,CCS_COMBA);break;
        case 7:key=direct(CCS_PRIM,CCS_LODF);cc.alpha_ref=cc.lod_frac;flags|=RGDS_SHADER_OPT_ALPHA_CVG_ONE;break;
        case 8:key=direct(CCS_PRIM,CCS_PRIMLODF);cc.alpha_ref=cc.prim_lod_frac;
            key|=source(0,1,0,CCS_SHADEA)|source(0,1,1,CCS_SHADEA)|source(0,1,2,CCS_ENVA);break;
        case 9:cc.prim[3]=31;cc.alpha_ref=31;blend=1;flags|=RGDS_SHADER_OPT_BLEND_RDP5;break;
        }
        uint32_t variant=0;
        assert(rgds_alpha_pass_lab_flags(key,flags,&cc,1,0,&variant)&&flags!=variant);
        char source_before[8192],source_after[8192];
        assert(rgds_shader_fragment_source(source_before,sizeof source_before,key,flags));
        assert(rgds_shader_fragment_source(source_after,sizeof source_after,key,variant));
        assert(strstr(source_before,"discard;")&&strstr(source_before,"uniform float alpha_ref;"));
        assert(!strstr(source_after,"discard;")&&!strstr(source_after,"uniform float alpha_ref;"));
        for(unsigned upper=0;upper<2;upper++)for(unsigned candidate=0;candidate<2;candidate++){
            rgds_gles_record_abort();rgds_gles_select_resolution(upper?2:0);
            assert(rgds_gles_record_begin());api->start_frame();
            api->set_depth_test(true);api->set_depth_mask(true);api->set_use_alpha(false);
            api->set_zmode_decal(false);api->set_scissor(0,0,320,240);
            float v[39];
            use(direct(CCS_SHADE,CCS_1),0);
            vertices(v,1,0,.5f,0,0,0,0,1,1);
            v[0]=-1;v[1]=-1;v[13]=3;v[14]=-1;v[26]=-1;v[27]=3;
            p244_emit(v,1,0);
            api->set_depth_mask(write!=0);api->set_use_alpha(blend!=0);
            api->set_combine_consts(&cc);
            use(key,candidate?variant:flags);
            vertices(v,.8f,0,0,.375f,.625f,1,1,1,.75f);
            p244_emit(v,1,1);
            /* Later overlapping geometry observes depth, color and state. */
            api->set_depth_mask(true);api->set_use_alpha(false);
            use(direct(CCS_SHADE,CCS_1),0);
            vertices(v,.3f,.25f,.2f,0,0,0,1,0,1);p244_emit(v,1,0);
            assert(rgds_gles_record_seal());
            for(unsigned pose=1;pose<=3;pose++){
                assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top()&&rgds_gles_compose(320,480));
                read(0,0,320,480,GL_RGBA,GL_UNSIGNED_BYTE,actual);
                assert(error()==GL_NO_ERROR);
                if(!candidate)memcpy(stack[pose-1],actual,sizeof actual);
                else{assert(!memcmp(stack[pose-1],actual,sizeof actual));comparisons++;}
            }
            assert(rgds_gles_debug_capture_top(now,sizeof now));
            Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);assert(z);
            if(!candidate){memcpy(color,now,sizeof now);memcpy(depth,z,sizeof depth);}
            else{assert(!memcmp(color,now,sizeof now)&&!memcmp(depth,z,sizeof depth));}
        }
    }
    assert(comparisons==60);
    rgds_gles_record_abort();rgds_gles_close();
    assert(texture_names==0&&framebuffer_names==0);
    puts("PASS: alpha-pass lab, 60 full stacked RGBA pairs and 20 canonical RGBA/D24 pairs, original discard removed only under proof");
    return 0;
}

int run_fixture(RgdsGetProc get){
    real_get=get;
    assert(unsetenv("RGDS_P2_EXPERIMENTAL_RETIRED_POOL")==0);
    assert(unsetenv("RGDS_P2R_COMPOSE_CLEAR")==0&&unsetenv("RGDS_P2R_KEEP_UPPER_DEPTH")==0);
    assert(rgds_gles_open(counted_get));
    injected_error=GL_CONTEXT_LOST;
    assert(!rgds_gles_verify_state()&&!injected_error);
    rgds_gles_close();
    assert(rgds_gles_open(counted_get));
    persistent_errors=32;
    assert(!rgds_gles_verify_state()&&persistent_errors==16);
    persistent_errors=0;
    rgds_gles_close();
    assert(!texture_names&&!framebuffer_names);
    puts("PASS: context loss and persistent resume errors return control for shutdown");
    assert(rgds_gles_open(counted_get));printf("GLES renderer: %s\n",rgds_gles_renderer());
    int presentation_epoch=rgds_gles_presentation_epoch();
    rgds_gles_set_menu_visible(1);
    assert(rgds_gles_presentation_epoch()==presentation_epoch+1);
    rgds_gles_set_menu_visible(1);
    assert(rgds_gles_presentation_epoch()==presentation_epoch+1);
    rgds_gles_set_presentation_filter(2,75);
    assert(rgds_gles_presentation_epoch()==presentation_epoch+2);
    rgds_gles_set_presentation_filter(2,75);
    assert(rgds_gles_presentation_epoch()==presentation_epoch+2);
    rgds_gles_set_menu_visible(0);
    rgds_gles_set_presentation_filter(0,0);
    api->init();assert(!api->z_is_from_0_to_1());
    float v[39];struct GfxCombineConsts cc={.prim={255,0,0,255},.env={0,255,0,255},.fog={0,0,255,255}};
    api->set_combine_consts(&cc);api->start_frame();use(direct(CCS_PRIM,CCS_1),0);
    vertices(v,.9f,0,0,0,0,1,1,1,1);api->draw_triangles(v,39,1);
    assert(rgds_gles_finish_top());expect_px(160,120,255,0,0);expect_px(1,239,0,0,0);
    api->start_frame();use(direct(CCS_PRIM,CCS_1),SHADER_OPT_FOG);
    vertices(v,.9f,0,0,0,0,1,1,1,.5f);api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());expect_px(160,120,128,0,128);
    /* Two independent combiner cycles: first prim, then multiply by env. */
    cc.prim[0]=200;cc.prim[1]=100;cc.env[0]=128;cc.env[1]=255;api->set_combine_consts(&cc);
    uint64_t k=source(0,0,3,CCS_PRIM)|source(0,1,3,CCS_1)|source(1,0,0,CCS_COMB)|source(1,0,2,CCS_ENV)|source(1,1,3,CCS_COMBA);
    api->start_frame();use(k,0);api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());expect_px(160,120,100,100,0);
    /* 2x2 texture: two triangle halves of 3-point sampling, not bilinear. */
    uint8_t tex[16]={0,0,0,255, 255,0,0,255, 0,255,0,255, 0,0,255,255};
    unsigned id=api->new_texture();api->select_texture(0,id);api->set_sampler_parameters(0,true,2,2);api->upload_texture(tex,2,2);
    use(direct(CCS_TEX0,CCS_1),SHADER_OPT_TEX0);
    api->start_frame();vertices(v,.9f,0,0,.375f,.375f,1,1,1,1);api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());expect_px(160,120,64,64,0);
    api->start_frame();vertices(v,.9f,0,0,.625f,.625f,1,1,1,1);api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());expect_px(160,120,64,64,128);
    /* Depth compare independent from depth mask: near geometry rejects far. */
    api->set_depth_test(true);api->set_depth_mask(true);api->start_frame();use(direct(CCS_SHADE,CCS_1),0);
    vertices(v,.9f,0,-.5f,0,0,0,1,0,1);api->draw_triangles(v,39,1);vertices(v,.9f,0,.5f,0,0,1,0,0,1);api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());expect_px(160,120,0,255,0);
    /* Actual depth attachment, on-demand once per completed canonical target. */
    int dw=0,dh=0;
    assert(rgds_gles_stats().depth_readbacks==0);
    Port3ds_RequestDepth();
    const uint32_t *depth=Port3ds_GetDepth(&dw,&dh);
    assert(depth&&dw==320&&dh==240);
    assert(depth[120*dw+160]>=0x3ffffeu&&depth[120*dw+160]<=0x400002u);
    assert(depth[239*dw+1]==0xffffffu);
    Port3ds_RequestDepth();assert(Port3ds_GetDepth(&dw,&dh)==depth);
    assert(rgds_gles_stats().depth_readbacks==1);
    expect_px(160,120,0,255,0);
    api->set_depth_test(false);api->set_depth_mask(false);api->start_frame();use(direct(CCS_SHADE,CCS_SHADE),SHADER_OPT_ALPHA|SHADER_OPT_TEXTURE_EDGE);
    vertices(v,.9f,0,0,0,0,1,0,0,.1f);api->draw_triangles(v,39,1);assert(rgds_gles_finish_top());expect_px(160,120,0,0,0);
    api->start_frame();
    use(direct(CCS_SHADE,CCS_1),0);
    vertices(v,.17f,.5f,0,0,0,1,0,0,1);
    api->draw_triangles(v,39,1);
    assert(rgds_gles_finish_top());
    uint8_t *bottom=calloc(320*240,4);assert(bottom);for(int y=0;y<240;y++)for(int x=0;x<320;x++){size_t i=(size_t)(y*320+x)*4;bottom[i+1]=y<120?255:0;bottom[i+2]=y<120?0:255;bottom[i+3]=255;}
    assert(rgds_gles_bottom(bottom));free(bottom);assert(rgds_gles_compose(320,480));expect_default(get,240,357,255,0,0);expect_default(get,160,180,0,255,0);expect_default(get,160,60,0,0,255);
    assert(rgds_gles_probe_top());assert(rgds_gles_compose(320,480));
    expect_default(get,80,420,255,0,0);expect_default(get,240,420,0,255,0);
    expect_default(get,80,300,0,0,255);expect_default(get,240,300,255,255,0);
    struct RgdsFrameClock fake={0};
    assert(!rgds_perf_overlay_enabled());
    rgds_perf_overlay_update(1000000000ULL,&fake);
    assert(!rgds_perf_overlay_snapshot()&&!rgds_perf_overlay_pixels());
    rgds_perf_overlay_set_enabled(1);
    rgds_perf_overlay_update(1000000000ULL,&fake);
    assert(rgds_perf_overlay_snapshot()&&!rgds_perf_overlay_snapshot()->draw_fps.valid);
    fake.logic_updates=20;fake.canonical_draws=20;fake.interpolated_draws=40;fake.swap_requests=59;
    fake.interval_count=60;fake.interval_cursor=60;fake.swap_interval_count=59;fake.swap_interval_cursor=59;
    for(unsigned i=0;i<60;i++){fake.intervals_ns[i]=16666667;fake.swap_intervals_ns[i]=17000000;}
    rgds_perf_overlay_update(2000000000ULL,&fake);
    const struct RgdsPerfSnapshot *sample=rgds_perf_overlay_snapshot();
    assert(sample&&sample->draw_fps.valid&&sample->draw_fps.value==60);
    assert(sample->swap_hz.valid&&sample->swap_hz.value==59);
    assert(sample->logic_hz.valid&&sample->logic_hz.value==20);
    assert(sample->draw_p95_ms.valid&&sample->draw_p95_ms.value>16.6&&sample->draw_p95_ms.value<16.8);
    char lines[RGDS_PERF_ROWS][RGDS_PERF_COLS+1];rgds_perf_overlay_format(sample,lines);
    assert(strstr(lines[1],"PANEL FPS N/A"));
    struct RgdsPerfStats ps0=rgds_perf_overlay_stats();
    assert(rgds_gles_compose(320,480));expect_default(get,5,474,12,17,20);
    expect_default(get,160,180,0,255,0);expect_default(get,160,60,0,0,255);
    assert(rgds_gles_compose(320,480));expect_default(get,5,474,12,17,20);
    struct RgdsPerfStats ps1=rgds_perf_overlay_stats();
    assert(ps1.texture_uploads==ps0.texture_uploads+1&&ps1.composition_draws==ps0.composition_draws+2);
    expect_px(80,180,255,0,0);
    rgds_perf_overlay_update(2100000000ULL,&fake);
    assert(rgds_perf_overlay_stats().samples==ps1.samples);
    rgds_perf_overlay_set_enabled(0);assert(!rgds_perf_overlay_snapshot());
    assert(rgds_gles_compose(320,480));expect_default(get,5,474,255,0,0);
    expect_default(get,160,180,0,255,0);expect_default(get,160,60,0,0,255);
    assert(rgds_perf_overlay_stats().composition_draws==ps1.composition_draws);
    puts("PASS: overlay toggling, real GLES upper composition, unchanged game target/lower panel, separate draw and swap rates, cached uploads");
    /* A filtered+dim upper must not affect any of the actual overlay
     * bytes or lower pixels. Overlay publishes flip=1 for lower. */
    rgds_perf_overlay_set_enabled(1);
    rgds_perf_overlay_update(3000000000ULL,&fake);
    assert(rgds_perf_overlay_pixels());
    rgds_gles_set_presentation_filter(2,75);rgds_gles_set_menu_visible(1);
    struct RgdsRenderStats composition=rgds_gles_stats();
    assert(rgds_gles_compose(320,480));
    typedef void (*ReadOverlay)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    ReadOverlay read_overlay;void *read_proc=get("glReadPixels");memcpy(&read_overlay,&read_proc,sizeof read_proc);
    static uint8_t overlay_image[RGDS_PERF_W*RGDS_PERF_H*4];
    read_overlay(4,480-4-RGDS_PERF_H,RGDS_PERF_W,RGDS_PERF_H,GL_RGBA,GL_UNSIGNED_BYTE,overlay_image);
    const uint8_t *overlay_pixels=rgds_perf_overlay_pixels();
    for(unsigned y=0;y<RGDS_PERF_H;y++)assert(!memcmp(overlay_image+(RGDS_PERF_H-1u-y)*RGDS_PERF_W*4u,
        overlay_pixels+y*RGDS_PERF_W*4u,RGDS_PERF_W*4u));
    expect_default(get,160,180,0,255,0);expect_default(get,160,60,0,0,255);
    struct RgdsRenderStats composed=rgds_gles_stats();
    assert(composed.compose_flip_skips-composition.compose_flip_skips==(RGDS_P2_COMPOSE_STATE?1u:0u));
    assert(composed.compose_program_binds-composition.compose_program_binds==(RGDS_P2_COMPOSE_PLAIN?2u:1u));
    assert(composed.compose_uniform_calls-composition.compose_uniform_calls==
        (RGDS_P2_COMPOSE_PLAIN?(RGDS_P2_COMPOSE_STATE?5u:6u):(RGDS_P2_COMPOSE_STATE?7u:8u)));
    rgds_perf_overlay_set_enabled(0);rgds_gles_set_presentation_filter(0,0);rgds_gles_set_menu_visible(0);
    puts("PASS: P2.7.2/4 filtered upper, exact unfiltered overlay RGBA and lower pixels, redundant flip skipped");
    /* Switch to the compact overlay using the same GL texture owner.
     * No stretched black rectangle or stale detailed rows may remain. */
    rgds_perf_overlay_set_mode(RGDS_PERF_SIMPLE);
    rgds_perf_overlay_update(4000000000ULL,&fake);
    assert(rgds_gles_compose(320,480));
    expect_default(get,5,474,12,17,20);
    expect_default(get,5,440,255,0,0);
    expect_default(get,160,180,0,255,0);
    expect_default(get,160,60,0,0,255);
    rgds_perf_overlay_set_mode(RGDS_PERF_DETAILED);
    rgds_perf_overlay_update(5000000000ULL,&fake);
    assert(rgds_gles_compose(320,480));
    expect_default(get,5,440,12,17,20);
    rgds_perf_overlay_set_mode(RGDS_PERF_OFF);
    assert(rgds_gles_compose(320,480));expect_default(get,5,440,255,0,0);
    puts("PASS: compact Simple overlay, real GLES resize, no stale detailed pixels, unchanged lower screen");
    test_p2_panel_dirty(get);
    test_record_trace_timing();test_replay_state();test_p2_effective_batches();test_replay_texture_restore();test_ordered_blend_merge();test_record_state_deferral();test_two_tile_samplers();test_filter_fixed5();test_p195_mid_texel();test_p2_byte_textures();test_p2_filter_bounds();test_p2_single_texel();test_p2_strip_filter();test_p2_live_samplers();test_texture_lifetime();test_upper_options(get);test_vanishing_paths(get);test_p195_decal_reference_gap();test_p195_decal_target_order();test_p2_fbo_lifetime(get);test_depth_snapshot_codes(get);test_decal_write_depth();test_p195_affine_uv();test_p195_effects();test_p2_byte_color();test_p195_shade_pattern();test_p195_read_target_isolation(get);test_p2_lazy_canonical(get);test_p2_hidden_canonical(get);test_p2_decal_early_reject();test_screen_linear_fog();test_combiner_intermediate_alpha();test_cc8_reference();test_cc9_reference();test_p2_cc9_specialization();test_p195_cycle0_alpha();test_alpha_compare_policy();test_alpha_coverage_dither(get);test_blend_plan();test_p195_blend_rdp5();test_p2_byte_alpha();test_p2_fog_weights();test_p2r_quantized_registers();test_p2_depth_only(get);test_p2_draw_variants();test_p2_elide_no_effect();test_p2_shader_index();test_p2_scoped_replay(get);test_p2_work_census();test_p2_deferred_alpha_samples();test_p2_safe_elisions(get);rgds_gles_close();assert(texture_names==0&&framebuffer_names==0);test_texture_allocation_failures();test_experimental_retired_pool();assert(framebuffer_names==0);puts("PASS: native target, combiner, fog, both 3-point halves, depth, alpha cutout, independent top/bottom composition and native pose replay");return 0;
}

/* Run on a pbuffer whose actual size equals w/h, not a smaller viewport
 * in the main test surface. Each case has hand-specified fitted
 * rectangles, independent of dobra_layout. Poison the old image twice
 * and verify every RGBA byte with filters/dim off and on. Bars must be
 * opaque black. A partial write mask must preserve its disabled bytes. */
int run_p2_composition_fixture(RgdsGetProc get,int w,int h){
    struct Case {int w,h,x0,x1,top0,top1,bottom0,bottom1;};
    static const struct Case cases[]={
        {320,480,0,320,0,240,240,480},
        {640,960,0,640,0,480,480,960},
        {1024,1536,0,1024,0,768,768,1536},
        {304,456,0,304,0,228,228,456},
        {320,481,0,320,0,240,240,480},
        {319,480,0,319,0,239,240,479},
        {318,480,0,318,1,239,241,479},
        {320,478,1,319,0,239,239,478},
    };
    const struct Case *k=NULL;
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++)
        if(cases[i].w==w&&cases[i].h==h)k=&cases[i];
    assert(k);
    int full=k->x0==0&&k->x1==w&&k->top0==0&&k->top1==k->bottom0&&k->bottom1==h;
    typedef void (*Mask)(GLboolean,GLboolean,GLboolean,GLboolean);
    typedef void (*ClearColor)(GLfloat,GLfloat,GLfloat,GLfloat);
    typedef void (*Clear)(GLbitfield);
    typedef void (*Disable)(GLenum);
    typedef void (*Read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    typedef void (*Get)(GLenum,GLint*);
    Mask mask;ClearColor clear_color;Clear clear;Disable disable;Read read;Get getint;
    void *p=get("glColorMask");memcpy(&mask,&p,sizeof p);
    p=get("glClearColor");memcpy(&clear_color,&p,sizeof p);
    p=get("glClear");memcpy(&clear,&p,sizeof p);
    p=get("glDisable");memcpy(&disable,&p,sizeof p);
    p=get("glReadPixels");memcpy(&read,&p,sizeof p);
    p=get("glGetIntegerv");memcpy(&getint,&p,sizeof p);
    assert(rgds_gles_open(get));
    rgds_perf_overlay_set_enabled(0);
    assert(rgds_gles_probe_top());
    static uint8_t lower[320*240*4];
    const uint8_t a[4]={23,67,101,173},b[4]={53,79,149,211};
    for(int y=0;y<240;y++)for(int x=0;x<320;x++)
        memcpy(lower+4*(y*320+x),y<120?a:b,4);
    assert(rgds_gles_bottom(lower));
    size_t bytes=(size_t)w*h*4u;
    uint8_t *first=malloc(bytes),*second=malloc(bytes);assert(first&&second);
    /* Composition establishes the default DRAW/READ framebuffer. */
    assert(rgds_gles_compose(w,h));
    struct RgdsRenderStats before=rgds_gles_stats();
    for(int filter=0;filter<3;filter++)for(int dim=0;dim<2;dim++){
        rgds_gles_set_presentation_filter(filter,75);
        rgds_gles_set_menu_visible(dim);
        for(int poison=0;poison<2;poison++){
            mask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);disable(GL_SCISSOR_TEST);
            clear_color(poison?.2f:.9f,poison?.7f:.1f,.3f,poison?.4f:.8f);
            clear(GL_COLOR_BUFFER_BIT);
            assert(rgds_gles_compose(w,h));
            read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,poison?second:first);
        }
        assert(!memcmp(first,second,bytes));
        /* CI compares these complete deterministic images byte-for-byte
         * across optimized and all-switches-off reference builds. */
        const char *dump=getenv("RGDS_P2_COMPOSE_DUMP_DIR");
        if(dump&&*dump){
            char path[1024];
            int n=snprintf(path,sizeof path,"%s/%dx%d-filter%d-dim%d.rgba",dump,w,h,filter,dim);
            assert(n>0&&(size_t)n<sizeof path);
            FILE *out=fopen(path,"wb");assert(out);
            assert(fwrite(first,1,bytes,out)==bytes&&fclose(out)==0);
        }
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            int row=h-1-y;
            const uint8_t *px=first+4*((size_t)y*w+x);
            int inside=x>=k->x0&&x<k->x1;
            int top=inside&&row>=k->top0&&row<k->top1;
            int bot=inside&&row>=k->bottom0&&row<k->bottom1;
            if(!top&&!bot){const uint8_t black[4]={0,0,0,255};assert(!memcmp(px,black,4));}
            if(bot){
                /* Ignore the center sampling seam, not alpha or bars. */
                int rel=row-k->bottom0,span=k->bottom1-k->bottom0;
                if(2*rel<span-3)assert(!memcmp(px,a,4));
                else if(2*rel>span+3)assert(!memcmp(px,b,4));
            }
            if(top)assert(px[3]==255);
        }
        if(!filter&&!dim){
            const uint8_t colors[][4]={{255,0,0,255},{0,255,0,255},{0,0,255,255},{255,255,0,255}};
            for(int q=0;q<4;q++){
                int x=k->x0+(k->x1-k->x0)*(1+2*(q&1))/4;
                int row=k->top0+(k->top1-k->top0)*(1+2*(q>>1))/4;
                assert(!memcmp(first+4*((size_t)(h-1-row)*w+x),colors[q],4));
            }
        }
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    unsigned discarded=RGDS_P2_COMPOSE_DISCARD&&full?12u:0u;
    assert(after.compose_full_overwrites-before.compose_full_overwrites==discarded);
    assert(after.compose_clears-before.compose_clears==12u-discarded);
    assert(after.compose_plain_layers-before.compose_plain_layers==(RGDS_P2_COMPOSE_PLAIN?14u:0u));
    assert(after.compose_effect_layers-before.compose_effect_layers==(RGDS_P2_COMPOSE_PLAIN?10u:24u));
    assert(after.compose_program_binds-before.compose_program_binds==(RGDS_P2_COMPOSE_PLAIN?22u:12u));
    assert(after.compose_viewport_skips-before.compose_viewport_skips==(RGDS_P2_COMPOSE_STATE?12u:0u));
    /* Legacy: five uniforms per compose plus two dim updates on
     * six dimmed compositions; plain: two on each of two plain-only
     * compositions and five on each of the ten effects compositions. */
    assert(after.compose_uniform_calls-before.compose_uniform_calls==(RGDS_P2_COMPOSE_PLAIN?54u:72u));
    /* Poison green/alpha with exactly representable values, then mask
     * them off. Even a full layout must take the original clear path. */
    rgds_gles_set_presentation_filter(0,0);rgds_gles_set_menu_visible(0);
    mask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    clear_color(0,1,0,0);clear(GL_COLOR_BUFFER_BIT);
    mask(GL_TRUE,GL_FALSE,GL_TRUE,GL_FALSE);
    assert(rgds_gles_compose(w,h));
    read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,first);
    for(size_t i=0;i<bytes;i+=4)assert(first[i+1]==255&&first[i+3]==0);
    GLint state[4];getint(GL_COLOR_WRITEMASK,state);
    assert(state[0]&&!state[1]&&state[2]&&!state[3]);
    struct RgdsRenderStats partial=rgds_gles_stats();
    assert(partial.compose_clears==after.compose_clears+1);
    assert(partial.compose_full_overwrites==after.compose_full_overwrites);
    mask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    free(first);free(second);rgds_gles_close();
    printf("PASS: P2.7.1 actual %dx%d surface, %u discarded clears/12, RGBA poison equality, bars, filters, dim and partial mask\n",w,h,discarded);
    return 0;
}


/* Host-only, actual 1024x1536 pbuffer, all four resolution presets.
 * Compare each image and canonical depth byte-for-byte, not a sample
 * or checksum. Temp reference stream never contains retail assets.
 * No production readbacks or changes to the GLES command queue. */
static void p2r_exact(FILE *ref,int profile,const void *bytes,size_t size,void *scratch){
    if(!profile)assert(fwrite(bytes,1,size,ref)==size);
    else{
        assert(fread(scratch,1,size,ref)==size);
        assert(!memcmp(bytes,scratch,size));
    }
}
int run_p2r_transition_fixture(RgdsGetProc get,int w,int h){
    assert(w==1024&&h==1536);
    static const int sizes[4][2]={{320,240},{480,360},{640,480},{1024,768}};
    static const int route[]={0,3,1,2,3,0};
    static uint8_t lower[320*240*4],canonical[320*240*4];
    typedef void (*Read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    Read read;void *proc=get("glReadPixels");memcpy(&read,&proc,sizeof proc);
    size_t bytes=(size_t)w*h*4;
    uint8_t *image=malloc(bytes),*previous=malloc(bytes),*scratch=malloc(bytes);
    FILE *ref=tmpfile();assert(image&&previous&&scratch&&ref);
    for(unsigned i=0;i<320u*240u;i++){
        lower[4*i]=23;lower[4*i+1]=(uint8_t)(i%320);lower[4*i+2]=101;lower[4*i+3]=255;
    }
    for(int profile=0;profile<4;profile++){
        assert(setenv("RGDS_P2R_COMPOSE_CLEAR",(profile&1)?"1":"0",1)==0);
        assert(setenv("RGDS_P2R_KEEP_UPPER_DEPTH",(profile&2)?"1":"0",1)==0);
        if(profile)rewind(ref);
        assert(rgds_gles_open(get));rgds_perf_overlay_set_enabled(0);
        assert(rgds_gles_bottom(lower));
        assert(rgds_gles_probe_top()&&rgds_gles_compose(w,h));
        read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,previous);
        assert(!rgds_gles_prepare_resolution(-1,320,240));
        assert(!rgds_gles_prepare_resolution(4,320,240));
        assert(!rgds_gles_prepare_resolution(0,640,480));
        assert(!rgds_gles_prepare_resolution(3,0,768));
        rgds_gles_select_resolution(-1);rgds_gles_select_resolution(4);
        rgds_gles_select_resolution(3); /* not prepared */
        assert(rgds_gles_compose(w,h));read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,image);
        assert(!memcmp(previous,image,bytes));
        uint64_t high_poses=0,composed=0;
        struct RgdsRenderStats before=rgds_gles_stats();
        assert(rgds_gles_record_begin());api->start_frame();
        assert(!rgds_gles_prepare_resolution(3,1024,768));
        rgds_gles_select_resolution(3); /* active record */
        api->set_depth_test(true);api->set_depth_mask(true);api->set_use_alpha(false);
        use(direct(CCS_SHADE,CCS_1),0);
        float v[39],alt[24];
        vertices(v,.8f,0,.2f,0,0,0,1,0,1);
        for(int i=0;i<3;i++){
            memcpy(alt+8*i,v+13*i,4*sizeof(float));
            memcpy(alt+8*i+4,v+13*i,4*sizeof(float));
            alt[8*i]-=.13f;alt[8*i+4]+=.17f;
        }
        assert(rgds_gles_record_batch(v,alt,3));
        api->set_depth_mask(false);api->set_use_alpha(true);
        use(direct(CCS_SHADE,CCS_SHADE),SHADER_OPT_ALPHA);
        vertices(v,.4f,0,-.2f,0,0,1,0,0,.5f);
        for(int i=0;i<3;i++){
            memcpy(alt+8*i,v+13*i,4*sizeof(float));
            memcpy(alt+8*i+4,v+13*i,4*sizeof(float));
            alt[8*i]-=.13f;alt[8*i+4]+=.17f;
        }
        assert(rgds_gles_record_batch(v,alt,3)&&rgds_gles_record_seal());
        for(unsigned k=0;k<sizeof route/sizeof route[0];k++){
            int preset=route[k];
            assert(rgds_gles_prepare_resolution(preset,sizes[preset][0],sizes[preset][1]));
            assert(!rgds_gles_prepare_resolution(preset,sizes[preset][0]+1,sizes[preset][1]));
            rgds_gles_select_resolution(preset);
            /* A settings resolution commit must retain the preceding
             * image until a complete draw at the new target exists. */
            assert(rgds_gles_compose(w,h));composed++;
            read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,image);
            assert(!memcmp(previous,image,bytes));
            for(unsigned pose=1;pose<=3;pose++){
                assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
                assert(rgds_gles_compose(w,h));composed++;
                read(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,image);
                p2r_exact(ref,profile,image,bytes,scratch);
                memcpy(previous,image,bytes);
                high_poses+=preset!=0;
                if(pose==3){
                    assert(rgds_gles_debug_capture_top(canonical,sizeof canonical));
                    p2r_exact(ref,profile,canonical,sizeof canonical,scratch);
                    Port3ds_RequestDepth();
                    const uint32_t *z=Port3ds_GetDepth(NULL,NULL);
                    assert(z);p2r_exact(ref,profile,z,320u*240u*sizeof *z,scratch);
                }
            }
        }
        struct RgdsRenderStats after=rgds_gles_stats();
        assert(after.upper_depth_discards-before.upper_depth_discards==
            ((RGDS_P2_DISCARD_UPPER_DEPTH&&!(profile&2))?high_poses:0));
        assert(after.compose_full_overwrites-before.compose_full_overwrites==
            ((RGDS_P2_COMPOSE_DISCARD&&!(profile&1))?composed:0));
        assert(after.compose_clears-before.compose_clears==
            ((RGDS_P2_COMPOSE_DISCARD&&!(profile&1))?0:composed));
        if(profile)assert(fgetc(ref)==EOF);
        else assert(!fflush(ref));
        rgds_gles_close();
        printf("PASS: P2.R.3 profile=%d 1024x1536, six resolution transitions, 18 full RGBA and six canonical RGBA/D24 snapshots, prior image retained\n",profile);
    }
    assert(!fclose(ref));free(image);free(previous);free(scratch);
    assert(unsetenv("RGDS_P2R_COMPOSE_CLEAR")==0&&unsetenv("RGDS_P2R_KEEP_UPPER_DEPTH")==0);
    return 0;
}


/* Exercise all probe modes against one immutable workload. Read actual
 * composed pixels before any canonical materialization. Compare the
 * unchecked DEC alias against the unchecked main target, not against
 * the faithful image: both intentionally remove the DEC depth test. */
int run_p2_gpu_probe_fixture(RgdsGetProc get){
    static const char *const modes[]={"exact","flat-rgb","dec-alias","dec-main"};
    enum { TOP_BYTES=320*240*4, STACK_BYTES=320*480*4 };
    static uint8_t exact[2][3][STACK_BYTES],alias[3][STACK_BYTES],image[STACK_BYTES];
    static uint8_t lower[TOP_BYTES],canonical[TOP_BYTES],canonical_ref[2][TOP_BYTES];
    static uint32_t zref[2][320*240];
    static uint64_t draws[2],triangles[2],entries[2],merges[2],uploads[2];
    typedef void (*Read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    Read read;void *proc=get("glReadPixels");memcpy(&read,&proc,sizeof proc);
    for(size_t i=0;i<sizeof lower;i+=4){
        lower[i]=17;lower[i+1]=91;lower[i+2]=39;lower[i+3]=255;
    }
    assert(setenv("RGDS_P2_GPU_PROBE","invalid",1)==0);
    assert(!rgds_gles_open(get));
    for(unsigned mode=0;mode<4;mode++){
        assert(setenv("RGDS_P2_GPU_PROBE",modes[mode],1)==0);
        assert(rgds_gles_open(get));rgds_perf_overlay_set_enabled(0);
        assert(rgds_gles_bottom(lower));
        assert(rgds_gles_prepare_resolution(2,640,480));
        uint8_t tex[]={240,20,30,0,10,230,40,255,30,40,220,255,220,190,40,0};
        unsigned id=api->new_texture();api->select_texture(0,id);
        api->set_sampler_parameters(0,true,2,2);api->upload_texture(tex,2,2);
        float v[39];
        struct GfxCombineConsts cc={.alpha_ref=128};
        assert(rgds_gles_record_begin());api->start_frame();
        api->set_depth_test(true);api->set_depth_mask(true);
        api->set_zmode_decal(false);api->set_use_alpha(false);
        api->set_combine_consts(&cc);use(direct(CCS_SHADE,CCS_1),0);
        vertices(v,.95f,0,0,0,0,0,1,0,1);path_emit(v,1);
        /* Rejected by faithful DEC; both diagnostic DEC paths accept. */
        api->set_depth_mask(false);api->set_zmode_decal(true);
        vertices(v,.75f,0,.5f,0,0,1,0,0,1);path_emit(v,1);
        /* Normal depth-writing work between two alias runs. */
        api->set_zmode_decal(false);api->set_depth_mask(true);
        vertices(v,.28f,-.20f,-.5f,0,0,0,0,1,1);path_emit(v,1);
        api->set_depth_mask(false);api->set_zmode_decal(true);
        vertices(v,.18f,-.20f,.5f,0,0,1,1,0,1);path_emit(v,1);
        /* This normal behind-surface draw must still fail the depth
         * test after DEC-main restores the normal state. */
        api->set_zmode_decal(false);api->set_depth_mask(true);
        vertices(v,.25f,-.20f,.6f,0,0,1,0,1,1);path_emit(v,1);
        /* Both a rejected and accepted filtered-alpha material. Flat
         * RGB must keep alpha samples, tests, blend and depth effects. */
        api->set_depth_mask(false);api->set_use_alpha(true);
        use(direct(CCS_TEX0,CCS_TEX0A),SHADER_OPT_TEX0|SHADER_OPT_ALPHA|
            RGDS_SHADER_OPT_CC9|RGDS_SHADER_OPT_ALPHA_THRESHOLD);
        vertices(v,.20f,.52f,-.7f,.25f,.25f,1,1,1,1);path_emit(v,1);
        vertices(v,.20f,.48f,-.7f,.75f,.25f,1,1,1,1);path_emit(v,1);
        use(direct(CCS_SHADE,CCS_SHADE),SHADER_OPT_ALPHA);
        vertices(v,.28f,.34f,-.75f,0,0,1,.5f,0,.65f);path_emit(v,1);
        assert(rgds_gles_record_seal());
        struct RgdsRenderStats sealed=rgds_gles_stats();
        for(unsigned preset=0;preset<2;preset++){
            rgds_gles_select_resolution(preset?2:0);
            struct RgdsRenderStats before=rgds_gles_stats();
            for(unsigned pose=1;pose<=3;pose++){
                assert(rgds_gles_draw_recorded(pose)&&rgds_gles_finish_top());
                assert(rgds_gles_compose(320,480));
                read(0,0,320,480,GL_RGBA,GL_UNSIGNED_BYTE,image);
                if(!mode)memcpy(exact[preset][pose-1],image,sizeof image);
                else if(!preset)assert(!memcmp(exact[preset][pose-1],image,sizeof image));
                else{
                    const uint8_t *ref=exact[preset][pose-1];
                    assert(!memcmp(ref,image,TOP_BYTES)); /* lower */
                    assert(memcmp(ref+TOP_BYTES,image+TOP_BYTES,TOP_BYTES));
                    if(mode==1){
                        for(size_t i=3;i<sizeof image;i+=4)assert(image[i]==ref[i]);
                    }else if(mode==2)memcpy(alias[pose-1],image,sizeof image);
                    else assert(!memcmp(alias[pose-1],image,sizeof image));
                }
            }
            struct RgdsRenderStats after=rgds_gles_stats();
            uint64_t d=after.draws-before.draws,t=after.triangles-before.triangles;
            uint64_t e=after.decal_target_entries-before.decal_target_entries;
            assert(e==after.decal_target_exits-before.decal_target_exits);
            if(!mode){
                draws[preset]=d;triangles[preset]=t;entries[preset]=e;
                merges[preset]=sealed.replay_merged_batches;uploads[preset]=sealed.replay_upload_bytes;
                assert(e==6);
            }else{
                assert(d==draws[preset]&&t==triangles[preset]);
                assert(e==((preset&&mode==3)?0:entries[preset]));
                assert(sealed.replay_merged_batches==merges[preset]&&sealed.replay_upload_bytes==uploads[preset]);
            }
            assert(after.compositions-before.compositions==3);
            assert(rgds_gles_debug_capture_top(canonical,sizeof canonical));
            Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);assert(z);
            if(!mode){
                memcpy(canonical_ref[preset],canonical,sizeof canonical);
                memcpy(zref[preset],z,sizeof zref[preset]);
            }else{
                assert(!memcmp(canonical_ref[preset],canonical,sizeof canonical));
                assert(!memcmp(zref[preset],z,sizeof zref[preset]));
            }
        }
        rgds_gles_close();
        printf("PASS: GPU probe %s; three poses, canonical RGBA/D24 and lower exact; immutable geometry; paired DEC control\n",modes[mode]);
    }
    assert(unsetenv("RGDS_P2_GPU_PROBE")==0);
    return 0;
}
