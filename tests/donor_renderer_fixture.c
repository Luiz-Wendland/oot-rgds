/* Real pinned donor gfx_pc.c + actual SDL and GLES. No game ROM.
 * Only the game-owned symbols below are fixture data, not renderer stubs. */
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL.h>
#include <GLES3/gl3.h>
#include "native_texture_order.h"
#include <PR/gbi.h>
#include "ultra64/gs2dex.h"
#include "native_frame_record.h"
#include "gfx_rgds_gles.h"
#include "rgds_batch_census_log.h"
#include "banana_platform.h"
#include "rgds_settings.h"
#include "port_minimap.h"
#include "port_interp.h"
extern unsigned int gfx_port_frame_index;
extern uint32_t gPortInterpMatched,gPortInterpVtx;
extern uint16_t PortZBuf_Read(int x,int y);

uintptr_t gSegments[16];
volatile unsigned char gPortProf;
uint64_t gspS2DEX2d_fifoTextStart[1];
PortMinimap gPortMinimap;
PortFloorMap gPortFloorMap;
int gPortMinimapOnBottom=1,gPortHudKeys=-1,gPortHudNavi,gPortHudTop=1;
const unsigned char *gPortHudIconSeg;
unsigned gPortHudSerial;
volatile int gPortTouchOcarina,gPortTouchBoots,gPortTouchPage=-1,gPortFloorReq=-1;
volatile int gPortTouchAssignC=-1,gPortTouchAssignSlot=-1,gPortTouchEquip=-1;
void Port_GetHudInfo(PortHudInfo *h){memset(h,0,sizeof *h);h->keys=-1;}
const unsigned char *Port_GetItemIcon(int id){(void)id;return NULL;}
static unsigned ready;
void PortGfx_FrameReady(void){ready++;}
static void require(int yes,const char *why){
    if(!yes){fprintf(stderr,"FAIL donor renderer: %s (%s)\n",why,rgds_gles_error());exit(1);}
}
static Gfx red_green[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetCycleType(G_CYC_FILL),
    gsDPSetFillColor(0xf801f801),
    gsDPFillRectangle(0,0,319,119),
    gsDPSetFillColor(0x07c107c1),
    gsDPFillRectangle(0,120,319,239),
    gsSPEndDisplayList(),
};
static Gfx blue_clip[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,160,240),
    gsDPSetCycleType(G_CYC_FILL),
    gsDPSetFillColor(0x003f003f),
    gsDPFillRectangle(0,0,319,239),
    gsSPEndDisplayList(),
};
/* Use the actual donor libultra matrix conversion implementation. The
 * pointer to the segment lives in a full-width host table; no native
 * pointer is squeezed into a 32-bit Gfx operand. */
extern void guMtxF2L(float mf[4][4],Mtx *m);
extern void guMtxL2F(float mf[4][4],Mtx *m);
static struct MatrixFixture {
    Mtx projection,model;
    Vp viewport;
    Vtx vertices[3];
} geo;
#define SEG6(field) (0x06000000u+(unsigned int)offsetof(struct MatrixFixture,field))
static Gfx geometry[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetCycleType(G_CYC_1CYCLE),
    gsDPSetRenderMode(G_RM_OPA_SURF,G_RM_OPA_SURF2),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetCombineMode(G_CC_SHADE,G_CC_SHADE),
    gsSPViewport(SEG6(viewport)),
    gsSPMatrix(SEG6(projection),G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH),
    gsDPNoOp(), /* actor/skin group push populated with donor macro */
    gsSPMatrix(SEG6(model),G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPVertex(SEG6(vertices),3,0),
    gsSP1Triangle(0,1,2,0),
    gsDPNoOp(), /* group pop */
    gsSPEndDisplayList(),
};
static void setup_geometry(void){
    float projection[4][4]={{0.125f,0,0,0},{0,0.125f,0,0},{0,0,1,0},{0,0,0,1}};
    float model[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{-2.5f,0.25f,0,1}};
    float roundtrip[4][4];
    guMtxF2L(projection,&geo.projection);
    guMtxF2L(model,&geo.model);
    guMtxL2F(roundtrip,&geo.model);
    for(int i=0;i<4;i++)for(int j=0;j<4;j++)
        require(fabsf(roundtrip[i][j]-model[i][j])<=1.0f/65536.0f,"signed fixed-point Mtx round trip");
    geo.viewport.vp.vscale[0]=640;geo.viewport.vp.vscale[1]=480;
    geo.viewport.vp.vtrans[0]=640;geo.viewport.vp.vtrans[1]=480;
    const short xy[3][2]={{-2,-2},{2,-2},{0,2}};
    for(int i=0;i<3;i++){
        geo.vertices[i].v.ob[0]=xy[i][0];geo.vertices[i].v.ob[1]=xy[i][1];
        geo.vertices[i].v.cn[0]=255;geo.vertices[i].v.cn[1]=255;geo.vertices[i].v.cn[3]=255;
    }
    gSegments[6]=(uintptr_t)&geo;
    gPortInterpPush(&geometry[8],0x123456u,PORT_INTERP_VERTS);
    gPortInterpPop(&geometry[12]);
}
static void pixel(int x,int y,int r,int g,int b){
    uint8_t v[4]={0};
    require(rgds_gles_read_top(x,y,v),"readback");
    if(abs((int)v[0]-r)>3||abs((int)v[1]-g)>3||abs((int)v[2]-b)>3){
        fprintf(stderr,"pixel (%d,%d): got %u,%u,%u want %d,%d,%d\n",x,y,v[0],v[1],v[2],r,g,b);
        exit(1);
    }
}

static void test_replay_frustum(void){
    Gfx with_cull[sizeof geometry/sizeof geometry[0]+1];
    memcpy(with_cull,geometry,11*sizeof(Gfx)); /* through G_VTX */
    /* F3DEX2's vertex-index operands are doubled; the donor header's macro
     * takes the legacy encoding in F3DEX2 builds. */
    with_cull[11].words.w0=(uint32_t)(uint8_t)G_CULLDL<<24;
    with_cull[11].words.w1=2*2;
    memcpy(with_cull+12,geometry+11,sizeof geometry-11*sizeof(Gfx));
    float visible[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{-2.5f,0.25f,0,1}};
    float outside[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{20.0f,0.25f,0,1}};
    const short x[]={-2,2,0};
    for(int i=0;i<3;i++)geo.vertices[i].v.ob[0]=x[i];
    for(int use_cull=0;use_cull<2;use_cull++){
        Gfx *dl=use_cull?with_cull:geometry;
        guMtxF2L(visible,&geo.model);
        require(gfx_rgds_record_frame(dl),"record visible world geometry");
        require(rgds_platform_draw_pose(3)&&rgds_platform_present_pose(),"present visible world geometry");
        guMtxF2L(outside,&geo.model);
        require(gfx_rgds_record_frame(dl),"retain geometry needed by an interpolated pose");
        for(unsigned pose=1;pose<=3;pose++){
            require(rgds_platform_draw_pose(pose),"draw world geometry replay");
            pixel(260,120,pose==1?255:0,pose==1?255:0,0);
            require(rgds_platform_present_pose(),"present world geometry replay");
        }
    }
    puts("PASS: world geometry needed only by an interpolated pose survives triangle and display-list frustum culling");
}

/* P1.10: the real donor tag/record/replay path must snap a wrapped
 * mote, while continuous motion before and after it still interpolates.
 * This uses generated geometry, not retail dust texture or scene data. */
static void test_dust_mote_discontinuity(void){
    Gfx dl[sizeof geometry/sizeof geometry[0]];
    memcpy(dl,geometry,sizeof dl);
    Mtx saved=geo.model;
    float left[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{-3.0f,0.25f,0,1}};
    float right[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{3.0f,0.25f,0,1}};
    const uint32_t id=0xD0570005u; /* same child-ID range as patch 0124 */
    gPortInterpPush(&dl[8],id,0);
    guMtxF2L(left,&geo.model);
    require(gfx_rgds_record_frame(dl),"dust mote initial record");
    require(rgds_platform_draw_pose(3)&&rgds_platform_present_pose(),"dust mote initial pose");
    pixel(100,120,255,255,0);

    /* Wrapped position: no stale old or traversing geometry in any pose. */
    guMtxF2L(right,&geo.model);
    gPortInterpPush(&dl[8],id,PORT_INTERP_SKIP);
    require(gfx_rgds_record_frame(dl),"dust mote wrap record");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"dust mote wrap draw");
        pixel(100,120,0,0,0);
        pixel(140,120,0,0,0);
        pixel(180,120,0,0,0);
        pixel(220,120,255,255,0);
        require(rgds_platform_present_pose(),"dust mote wrap present");
    }

    /* SKIP is per update; its canonical matrix must still be recorded. */
    gPortInterpPush(&dl[8],id,0);
    guMtxF2L(left,&geo.model);
    require(gfx_rgds_record_frame(dl),"dust mote resume interpolation");
    const int centers[3]={180,140,100};
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"dust mote continuous draw");
        pixel(centers[pose-1],120,255,255,0);
        pixel(220,120,0,0,0);
        require(rgds_platform_present_pose(),"dust mote continuous present");
    }
    geo.model=saved;
    puts("PASS: dust mote discontinuity snaps all three poses; next logic tick resumes matching");
}

/* P1.10.3: partial canonical guard-band clipping must not permanently
 * remove a visible portion of the same cloud triangle in an earlier
 * replay pose. Generated geometry; use the real SDK CLD state. */
static Gfx mote_clip_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_AD_DISABLE|G_CD_DISABLE|G_TP_PERSP,
                     G_RM_ZB_CLD_SURF|G_RM_ZB_CLD_SURF2),
    gsSPLoadGeometryMode(G_ZBUFFER|G_SHADE|G_SHADING_SMOOTH),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,255,0,0,128),
    gsSPViewport(SEG6(viewport)),
    gsSPMatrix(SEG6(projection),G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPClipRatio(FRUSTRATIO_1),
    gsDPNoOp(),
    gsSPMatrix(SEG6(model),G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPVertex(SEG6(vertices),3,0),
    gsSP1Triangle(0,1,2,0),
    gsDPNoOp(),
    gsSPClipRatio(FRUSTRATIO_2),
    gsSPEndDisplayList(),
};
static void test_mote_partial_guardband(void){
    struct MatrixFixture saved=geo;
    const short xy[3][2]={{-2,-5},{11,-5},{-2,5}};
    float model[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{-9,0,0,1}};
    static uint8_t canonical[320*240*4],direct[320*240*4];
    /* ClipRatio expands to four G_MOVEWORD packets. Locate the two
     * placeholder NOOPs rather than relying on macro expansion length. */
    unsigned tags=0;
    for(unsigned i=0;i<sizeof mote_clip_dl/sizeof *mote_clip_dl;i++)
        if((mote_clip_dl[i].words.w0>>24)==(uint8_t)G_NOOP){
            if(!tags)gPortInterpPush(&mote_clip_dl[i],0xD0570040u,0);
            else gPortInterpPop(&mote_clip_dl[i]);
            tags++;
        }
    require(tags==2,"cloud fixture tag count");
    for(int i=0;i<3;i++){
        geo.vertices[i].v.ob[0]=xy[i][0];geo.vertices[i].v.ob[1]=xy[i][1];
        geo.vertices[i].v.ob[2]=0;
        memset(geo.vertices[i].v.cn,255,4);
    }
    guMtxF2L(model,&geo.model);
    require(gfx_rgds_record_frame(mote_clip_dl),"cloud history record");
    require(rgds_platform_draw_pose(3)&&rgds_platform_present_pose(),"cloud history present");
    model[3][0]=0;guMtxF2L(model,&geo.model);
    require(gfx_rgds_record_frame(mote_clip_dl),"cloud partial guard-band record");
    const int visible[3]={216,272,304};
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"cloud partial guard-band pose");
        pixel(visible[pose-1],60,128,0,0);
        if(pose==3)require(rgds_gles_debug_capture_top(canonical,sizeof canonical),"cloud canonical image");
        require(rgds_platform_present_pose(),"cloud partial guard-band present");
    }
    gfx_start_frame();gfx_run(mote_clip_dl);gfx_end_frame();
    require(rgds_gles_debug_capture_top(direct,sizeof direct),"cloud immediate image");
    /* RGB equality; framebuffer alpha is not the RDP memory coverage. */
    for(unsigned i=0;i<320*240;i++)
        require(!memcmp(canonical+4*i,direct+4*i,3),"cloud canonical RGB unchanged");
    geo=saved;
    puts("PASS: real donor partial guard-band cloud replay restores visible strip and preserves canonical RGB");
}

/* Asymmetric real GBI texture rectangles, compiled as actual native u64/u32
 * arrays. Colors differ every texel so a word reversal cannot pass. */
static uint64_t texture64[8];
uint32_t gHylianMan1BeardedEarTex[16] __attribute__((aligned(8)));
static uint64_t texture_copy[8];
typedef struct {void *romStart,*romEnd,*native;} VromMapEntry;
typedef struct {uintptr_t start,end;unsigned changed;} VromRange;
VromMapEntry gVromMap[]={{(void*)0x100,(void*)0x140,gHylianMan1BeardedEarTex}};
unsigned int gVromMapCount=1;
const VromRange gRgdsVromRanges[]={{0x100,0x140,0}},gRgdsRetiredVrom[]={{0,0,0}};
const unsigned int gRgdsRetiredVromCount=0;
extern int PortRgds_CopyMappedVrom(void*,uintptr_t,uint32_t);
static const uint16_t colors[]={0xf801,0x07c1,0x003f,0xffc1,0xf83f,0x07ff,0xffff,0x0001};
#define DRAW_TEX(seg,x,y) \
    gsDPLoadTextureBlock(seg,G_IM_FMT_RGBA,G_IM_SIZ_16b,8,4,0,G_TX_CLAMP,G_TX_CLAMP,0,0,G_TX_NOLOD,G_TX_NOLOD), \
    gsSPTextureRectangle((x)<<2,(y)<<2,((x)+128)<<2,((y)+64)<<2,0,0,0,64,64)
static Gfx texture_dl[]={
    /* RGBA32 output isolates decoder/sampler correctness from RGB555 write. */
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetCycleType(G_CYC_1CYCLE),
    gsDPSetRenderMode(G_RM_OPA_SURF,G_RM_OPA_SURF2),
    gsDPSetTextureFilter(G_TF_POINT),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    DRAW_TEX(0x05000000,16,16),
    DRAW_TEX(0x07000000,176,16),
    DRAW_TEX(0x08000000,96,112),
    gsSPEndDisplayList(),
};
static void setup_textures(void){
    for(int y=0;y<4;y++)for(int x=0;x<8;x++){
        unsigned i=(y*8+x)*2;
        uint16_t c=colors[(x+2*y)%8];
        ((uint8_t*)texture64)[i^7]=c>>8;
        ((uint8_t*)texture64)[(i+1)^7]=c;
        ((uint8_t*)gHylianMan1BeardedEarTex)[i^3]=c>>8;
        ((uint8_t*)gHylianMan1BeardedEarTex)[(i+1)^3]=c;
    }
    require(PortRgds_CopyMappedVrom(texture_copy,0x100,64)==1,"real mapped VROM copy");
    require(PortRgds_TextureSwizzle(texture64)==7&&
            PortRgds_TextureSwizzle(gHylianMan1BeardedEarTex)==3&&
            PortRgds_TextureSwizzle(texture_copy)==3,"native texture word order incl. DMA");
    gSegments[5]=(uintptr_t)texture64;
    gSegments[7]=(uintptr_t)gHylianMan1BeardedEarTex;
    gSegments[8]=(uintptr_t)texture_copy;
}
static void check_textures(void){
    const int xs[]={16,176,96},ys[]={16,16,112};
    for(int t=0;t<3;t++)for(int y=0;y<4;y++)for(int x=0;x<8;x++){
        uint16_t c=colors[(x+2*y)%8];
        pixel(xs[t]+x*16+8,239-(ys[t]+y*16+8),
              ((c>>11)&31)*255/31,((c>>6)&31)*255/31,((c>>1)&31)*255/31);
    }
}
static void save_composed(unsigned pose){
    /* Read the actual composed default framebuffer, not a drawn mockup. */
    enum {W=640,H=960};
    static uint8_t bottom[320*240*4],rgba[W*H*4];
    const uint8_t quad[4][3]={{0,255,255},{255,0,255},{255,128,0},{128,0,255}};
    for(int y=0;y<240;y++)for(int x=0;x<320;x++){
        uint8_t *q=bottom+(y*320+x)*4;
        memcpy(q,quad[(y>=120)*2+(x>=160)],3);q[3]=255;
    }
    require(rgds_gles_bottom(bottom)&&rgds_gles_compose(W,H),"real stacked composition");
    typedef void (*ReadPixels)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    ReadPixels read=(ReadPixels)SDL_GL_GetProcAddress("glReadPixels");
    require(read!=NULL,"GLES readback procedure");
    if(pose==0||pose==3){
        require(!rgds_gles_debug_capture_stacked(W,H,rgba,sizeof rgba-1),"reject invalid stack capture span");
        require(rgds_gles_debug_capture_stacked(W,H,rgba,sizeof rgba),"production canonical stack capture");
    }else{
        require(!rgds_gles_debug_capture_stacked(W,H,rgba,sizeof rgba),"reject intermediate canonical stack capture");
        read(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    }
    for(int k=0;k<4;k++){
        int x=(k%2)*320+160,y=H-1-(480+(k/2)*240+120);
        require(!memcmp(rgba+(y*W+x)*4,quad[k],3),"actual lower quadrant at correct stack position");
    }
    const int xs[]={16,176,96},ys[]={16,16,112};
    for(int t=0;t<3;t++)for(int y=0;y<4;y++)for(int x=0;x<8;x++){
        uint16_t c=colors[(x+2*y)%8];int X=2*(xs[t]+x*16+8),Y=H-1-2*(ys[t]+y*16+8);
        uint8_t *q=rgba+(Y*W+X)*4;
        require(abs(q[0]-((c>>11)&31)*255/31)<=3&&abs(q[1]-((c>>6)&31)*255/31)<=3&&
            abs(q[2]-((c>>1)&31)*255/31)<=3,"composed upper texture orientation");
    }
    const char *dir=getenv("RGDS_VISUAL_REPORT_DIR");
    if(dir){
        char path[512];require(snprintf(path,sizeof path,"%s/pose-%u.ppm",dir,pose)<(int)sizeof path,"capture path");
        FILE *f=fopen(path,"wb");require(f!=NULL,"open visual artifact");
        fprintf(f,"P6\n%d %d\n255\n",W,H);
        for(int y=H-1;y>=0;y--)for(int x=0;x<W;x++)
            require(fwrite(rgba+(y*W+x)*4,1,3,f)==3,"write capture");
        require(fclose(f)==0,"close capture");
    }
}

/* The real console logo's I8 192x2 strips, 0x180-byte source steps,
 * second TMEM tile, UV shifts, two-cycle combine and render mode.
 * All texels below are generated, not Nintendo assets. */
static uint64_t logo_strips[16*192*2/8],logo_tile1[32*32/8];
#define LOGO_STRIP(i) \
    gsDPLoadTextureBlock(0x09000000u+0x180u*(i),G_IM_FMT_I,G_IM_SIZ_8b,192,2,0, \
        G_TX_NOMIRROR|G_TX_WRAP,G_TX_NOMIRROR|G_TX_WRAP,G_TX_NOMASK,G_TX_NOMASK,G_TX_NOLOD,G_TX_NOLOD), \
    gsDPSetTileSize(1,13,(32-(i)*4)&127,0,0), \
    gsSPTextureRectangle(97<<2,(94+2*(i))<<2,289<<2,(96+2*(i))<<2,G_TX_RENDERTILE,0,0,1<<10,1<<10)
static Gfx logo_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    /* Actual title's Gfx_SetupDL_39 disables alpha dither.
     * Set it explicitly; the prior fixture inherited unrelated state. */
    gsDPSetOtherMode(G_CYC_2CYCLE|G_AD_DISABLE|G_CD_MAGICSQ|G_TC_FILT|G_TF_BILERP|G_TP_NONE,
        G_AC_THRESHOLD|G_RM_PASS|G_RM_CLD_SURF2),
    gsDPSetBlendColor(0,0,0,0),
    gsDPSetCombineLERP(TEXEL1,PRIMITIVE,ENV_ALPHA,TEXEL0,0,0,0,TEXEL0,PRIMITIVE,ENVIRONMENT,COMBINED,ENVIRONMENT,COMBINED,0,PRIMITIVE,0),
    gsDPSetPrimColor(0,0,170,255,255,255),
    gsDPSetEnvColor(0,0,255,128),
    gsDPLoadMultiBlock(0x0a000000,0x100,1,G_IM_FMT_I,G_IM_SIZ_8b,32,32,0,
        G_TX_NOMIRROR|G_TX_WRAP,G_TX_NOMIRROR|G_TX_WRAP,5,5,2,11),
    LOGO_STRIP(0),LOGO_STRIP(1),LOGO_STRIP(2),LOGO_STRIP(3),
    LOGO_STRIP(4),LOGO_STRIP(5),LOGO_STRIP(6),LOGO_STRIP(7),
    LOGO_STRIP(8),LOGO_STRIP(9),LOGO_STRIP(10),LOGO_STRIP(11),
    LOGO_STRIP(12),LOGO_STRIP(13),LOGO_STRIP(14),LOGO_STRIP(15),
    gsSPEndDisplayList(),
};
extern void gfx_texture_cache_invalidate_range(const void*,uint32_t);
static int logo_intensity(int x,int y){return 32+((x/8)*7+y*5)%180;}
static void setup_logo(int tile1){
    for(int y=0;y<32;y++)for(int x=0;x<192;x++)
        ((uint8_t*)logo_strips)[(y*192+x)^7]=(uint8_t)logo_intensity(x,y);
    memset(logo_tile1,tile1,sizeof logo_tile1);
    gfx_texture_cache_invalidate_range(logo_tile1,sizeof logo_tile1);
    gSegments[9]=(uintptr_t)logo_strips;gSegments[10]=(uintptr_t)logo_tile1;
}
static int clamp8(float v){return (int)lroundf(fmaxf(0,fminf(255,v)));}
/* Independent byte-domain oracle for the actual console-logo mux.
 * Do not reuse the production shader's floating-point implementation. */
static int logo_s9(int n){unsigned b=(unsigned)n&511u;return b>=256?(int)b-512:(int)b;}
static int logo_abd(int n){return logo_s9(n-128)+128;}
static int logo_cc(int a,int b,int c,int d){
    int n=(logo_abd(a)-logo_abd(b))*logo_s9(c)+128;
    return (n>=0?n/256:-((-n+255)/256))+logo_abd(d);
}
static int logo_final(int n){n=logo_abd(n);return n<0?0:n>255?255:n;}
static void check_logo(int tile1){
    const int xs[]={4,36,100,156,188};
    for(int y=0;y<32;y++)for(unsigned j=0;j<sizeof xs/sizeof xs[0];j++){
        int x=xs[j],i=logo_intensity(x,y);
        /* RGB cycle 0: (tile1 - prim) * env.a + tile0.
         * RGB cycle 1: (prim - env) * combined + env.
         * Alpha cycles: tile0.a, then combined.a * prim.a. I8 has
         * intensity in alpha as well as RGB. CLD_SURF2 blends over black. */
        int r,g,a;
        if(RGDS_P195_CC9_ENABLED){
            r=logo_final(logo_cc(170,0,logo_cc(tile1,170,128,i),0));
            g=logo_final(logo_cc(255,0,logo_cc(tile1,255,128,i),0));
            a=logo_final(logo_cc(i,0,255,0));
        }else{
            r=clamp8(fmaxf(0,fminf(255,i+(tile1-170)*128.f/255.f))*170.f/255.f);
            g=clamp8(fmaxf(0,fminf(255,i+(tile1-255)*128.f/255.f)));
            a=i;
        }
        int w=a==255?32:a>>3;
        /* FORCE_BL uses the five-bit weight. RGB8 GLES may round one
         * unit up from the RDP's truncation. Blue is not simply i. */
        pixel(97+x,239-(94+y),(r*w)>>5,(g*w)>>5,(255*w)>>5);
    }
    pixel(96,239-94,0,0,0);
    pixel(97,239-126,0,0,0);
}

/* Same start address and 8x4 destination; source stride differs.
 * A cache hit for the second LOADTILE would use the first one's rows. */
static uint64_t strided[8];
#define STRIDED_TEX(width,x) \
    gsDPSetTextureImage(G_IM_FMT_I,G_IM_SIZ_8b,width,0x0b000000), \
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_8b,1,0,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPLoadTile(G_TX_LOADTILE,0,0,7<<2,3<<2), \
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_8b,1,0,G_TX_RENDERTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPSetTileSize(G_TX_RENDERTILE,0,0,7<<2,3<<2), \
    gsSPTextureRectangle((x)<<2,16<<2,((x)+8)<<2,20<<2,G_TX_RENDERTILE,0,0,1<<10,1<<10)
static Gfx stride_dl[]={
    /* RGBA32 output isolates decoder/sampler correctness from RGB555 write. */
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetCycleType(G_CYC_1CYCLE),
    gsDPSetRenderMode(G_RM_OPA_SURF,G_RM_OPA_SURF2),
    gsDPSetTextureFilter(G_TF_POINT),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    STRIDED_TEX(8,16),STRIDED_TEX(16,32),
    gsSPEndDisplayList(),
};
static void check_stride(int changed){
    for(int y=0;y<4;y++)for(int x=0;x<8;x++){
        int a=y*8+x,b=y*16+x;
        int v=(changed&&a>=16&&a<24)?220:30+a*3;
        int w=(changed&&b>=16&&b<24)?220:30+b*3;
        pixel(16+x,239-(16+y),v,v,v);
        pixel(32+x,239-(16+y),w,w,w);
    }
}
static void test_logo_and_stride(void){
    setup_logo(255);
    gfx_start_frame();gfx_run(logo_dl);gfx_end_frame();
    check_logo(255);
    require(gfx_rgds_record_frame(logo_dl),"record console-logo I8 strips");
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw console-logo strip pose");
        check_logo(255);
        require(rgds_platform_present_pose(),"present console-logo strip pose");
    }
    setup_logo(0); /* same address, changed second TMEM tile */
    require(gfx_rgds_record_frame(logo_dl),"record updated second logo tile");
    require(rgds_platform_draw_pose(3),"draw updated second logo tile");
    check_logo(0);
    require(rgds_platform_present_pose(),"present updated second logo tile");

    for(int i=0;i<64;i++)((uint8_t*)strided)[i^7]=(uint8_t)(30+i*3);
    gSegments[11]=(uintptr_t)strided;
    require(gfx_rgds_record_frame(stride_dl),"record shared address, different source stride");
    require(rgds_platform_draw_pose(3),"draw source-stride regression");
    check_stride(0);
    require(rgds_platform_present_pose(),"present source-stride regression");
    memset((uint8_t*)strided+16,220,8);
    gfx_texture_cache_invalidate_range((uint8_t*)strided+16,8);
    require(gfx_rgds_record_frame(stride_dl),"record partial overwrite of cached source");
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw partial overwrite pose");
        check_stride(1);
        require(rgds_platform_present_pose(),"present partial overwrite pose");
    }
    puts("PASS: real logo-shaped I8 two-cycle strips; LOADTILE source-stride and partial-write texture-cache regression");
}



/* RDP RGBA32 line is in 64-bit words per bank (RG/BA), not the
 * pitch of interleaved RGBA8. Test both a tight full-width image and a
 * subrect with the same start address and a different source stride.
 * A padded I8 row and a normal RGBA32 LOADBLOCK are controls. */
static uint64_t padded_rgba[32],padded_i8[8];
#define PADDED_TILE(fmt,siz,pitch,src,width,x) \
    gsDPSetTextureImage(fmt,siz,width,src), \
    gsDPSetTile(fmt,siz,pitch,0,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPLoadTile(G_TX_LOADTILE,0,0,4<<2,2<<2), \
    gsDPSetTile(fmt,siz,pitch,0,G_TX_RENDERTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPSetTileSize(G_TX_RENDERTILE,0,0,4<<2,2<<2), \
    gsSPTextureRectangle((x)<<2,24<<2,((x)+5)<<2,27<<2,G_TX_RENDERTILE,0,0,1<<10,1<<10)
static Gfx padded_tiles[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    PADDED_TILE(G_IM_FMT_RGBA,G_IM_SIZ_32b,2,0x0b000000,5,16),
    PADDED_TILE(G_IM_FMT_RGBA,G_IM_SIZ_32b,2,0x0b000000,9,32),
    PADDED_TILE(G_IM_FMT_I,G_IM_SIZ_8b,1,0x0c000000,5,48),
    gsDPLoadTextureBlock(0x0b000000,G_IM_FMT_RGBA,G_IM_SIZ_32b,8,3,0,
        G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    gsSPTextureRectangle(64<<2,24<<2,72<<2,27<<2,G_TX_RENDERTILE,0,0,1<<10,1<<10),
    gsSPEndDisplayList()
};
static void check_padded_rgba(int x,int y,unsigned i,int changed){
    if(changed&&(i==10||i==11))pixel(x,y,231,17,99);
    else pixel(x,y,17+3*i,201-2*i,30+5*i);
}
static void check_padded_tiles(int changed){
    for(int y=0;y<3;y++){
        int sy=239-(24+y);
        for(int x=0;x<5;x++){
            check_padded_rgba(16+x,sy,5*y+x,changed);
            check_padded_rgba(32+x,sy,9*y+x,changed);
            int v=20+5*(5*y+x);
            pixel(48+x,sy,v,v,v);
        }
        for(int x=0;x<8;x++)check_padded_rgba(64+x,sy,8*y+x,changed);
    }
}
static void test_padded_loadtile(void){
    uint8_t *p=(uint8_t*)padded_rgba;
    for(unsigned i=0;i<64;i++){
        p[(4*i+0)^7]=17+3*i;p[(4*i+1)^7]=201-2*i;
        p[(4*i+2)^7]=30+5*i;p[(4*i+3)^7]=255;
    }
    for(unsigned i=0;i<64;i++)((uint8_t*)padded_i8)[i^7]=20+5*i;
    gSegments[11]=(uintptr_t)padded_rgba;gSegments[12]=(uintptr_t)padded_i8;
    gfx_start_frame();gfx_run(padded_tiles);gfx_end_frame();
    check_padded_tiles(0);
    for(unsigned update=0;update<2;update++){
        if(update){
            for(unsigned i=10;i<=11;i++){
                p[(4*i+0)^7]=231;p[(4*i+1)^7]=17;p[(4*i+2)^7]=99;
            }
            gfx_texture_cache_invalidate_range(p+40,8);
        }
        require(gfx_rgds_record_frame(padded_tiles),"record real GBI padded LOADTILE");
        for(unsigned pose=1;pose<=3;pose++){
            require(rgds_platform_draw_pose(pose),"draw padded LOADTILE replay");
            check_padded_tiles(update);
            require(rgds_platform_present_pose(),"present padded LOADTILE replay");
        }
    }
    puts("PASS: padded RGBA32 two-bank pitch, full-width and strided LOADTILE, padded I8 and unchanged RGBA32 LOADBLOCK, partial DMA invalidation, direct and replay");
}


/* Three distinct nonzero physical addresses used in one display list.
 * LOADBLOCK DXT=2048 for 8-byte rows, so the odd render row reverses
 * its two 4-byte halves. Partial overwrite is a one-row load with
 * DXT=0: the old view must see that row with the odd-row read swap,
 * while the new base sees it unswapped. All source bytes are synthetic. */
static uint64_t overlap_a[4],overlap_b[2],overlap_c[1];
#define OVERLAP_LOAD(src,base,words,dxt) \
    gsDPSetTextureImage(G_IM_FMT_I,G_IM_SIZ_16b,1,src), \
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_16b,0,base,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPLoadBlock(G_TX_LOADTILE,0,0,(words)*4-1,dxt)
#define OVERLAP_DRAW(base,height,x) \
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_8b,1,base,0,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPSetTileSize(0,0,0,7<<2,((height)-1)<<2), \
    gsSPTextureRectangle((x)<<2,80<<2,((x)+8)<<2,(80+(height))<<2,0,0,0,1<<10,1<<10)
static Gfx overlapping_blocks[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    OVERLAP_LOAD(0x09000000,16,4,2048),
    OVERLAP_DRAW(16,4,16),
    OVERLAP_LOAD(0x0a000000,24,2,2048),
    OVERLAP_DRAW(16,4,32),
    OVERLAP_DRAW(24,2,48),
    OVERLAP_LOAD(0x0b000000,17,1,0),
    OVERLAP_DRAW(16,4,64),
    OVERLAP_DRAW(17,1,80),
    OVERLAP_DRAW(16,4,144), /* same proven composite view: cache hit */
    OVERLAP_DRAW(24,2,96),
    OVERLAP_DRAW(18,2,112),
    OVERLAP_LOAD(0x09000000,16,4,2048),
    OVERLAP_DRAW(16,4,128),
    gsSPEndDisplayList()
};
static void check_overlapping_blocks(void){
    for(int x=0;x<8;x++){
        for(int y=0;y<4;y++){
            int sy=239-(80+y),v=20+8*y+x;
            pixel(16+x,sy,v,v,v);pixel(32+x,sy,v,v,v);
            pixel(128+x,sy,v,v,v);
            int patched=y==1?180+(x^4):v;
            pixel(64+x,sy,patched,patched,patched);
            pixel(144+x,sy,patched,patched,patched);
        }
        for(int y=0;y<2;y++){
            int sy=239-(80+y),b=100+8*y+x,a=36+8*y+x;
            pixel(48+x,sy,b,b,b);pixel(96+x,sy,b,b,b);
            pixel(112+x,sy,a,a,a);
        }
        pixel(80+x,159,180+x,180+x,180+x);
    }
}
static void test_overlapping_blocks(void){
    for(unsigned i=0;i<32;i++)((uint8_t*)overlap_a)[i^7]=20+i;
    for(unsigned i=0;i<16;i++)((uint8_t*)overlap_b)[i^7]=100+i;
    for(unsigned i=0;i<8;i++)((uint8_t*)overlap_c)[i^7]=180+i;
    gSegments[9]=(uintptr_t)overlap_a;
    gSegments[10]=(uintptr_t)overlap_b;
    gSegments[11]=(uintptr_t)overlap_c;
    struct RgdsRenderStats before=rgds_gles_stats();
    gfx_start_frame();gfx_run(overlapping_blocks);gfx_end_frame();
    check_overlapping_blocks();
    struct RgdsRenderStats after=rgds_gles_stats();
    require(after.work.texture_shadow_hits>before.work.texture_shadow_hits,"real composite I8 cache hit");
    require(RGDS_P2_DEFER_TMEM_GATHER?
        after.work.texture_shadow_bytes_avoided>=before.work.texture_shadow_bytes_avoided+32:
        after.work.texture_shadow_bytes_avoided==before.work.texture_shadow_bytes_avoided,
        "I8 materialization skipped only on proven cache hit");
    require(gfx_rgds_record_frame(overlapping_blocks),"record overlapping TMEM words");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw physical TMEM replay");
        check_overlapping_blocks();
        require(rgds_platform_present_pose(),"present physical TMEM replay");
    }
    puts("PASS: real GBI distinct nonzero TMEM addresses, partial overwrite, odd-row word swap, interior alias, restore and all three poses");
}


/* Mixed physical writes: a narrow two-row LOADTILE starts at the last
 * word of TMEM, wraps, and must preserve the other four bytes of each
 * old word. Source is a nonzero 4x2 subrect of an 8-wide image. */
static uint64_t tile_overlap_src[3],tile_overlap_patch[2],bank_overlap_src[4],bank_overlap_patch[1];
#define LOAD_I8_TILE(src,base,width,l,t,r,b,pitch) \
    gsDPSetTextureImage(G_IM_FMT_I,G_IM_SIZ_8b,width,src), \
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_8b,pitch,base,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPLoadTile(G_TX_LOADTILE,(l)<<2,(t)<<2,(r)<<2,(b)<<2)
#define BANK_DRAW(base,x) \
    gsDPSetTile(G_IM_FMT_RGBA,G_IM_SIZ_32b,1,base,0,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPSetTileSize(0,0,0,3<<2,1<<2), \
    gsSPTextureRectangle((x)<<2,90<<2,((x)+4)<<2,92<<2,0,0,0,1<<10,1<<10)
static Gfx overlapping_tiles[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    OVERLAP_LOAD(0x09000000,511,2,2048),
    OVERLAP_DRAW(511,2,16),
    LOAD_I8_TILE(0x0a000000,511,8,2,0,5,1,1),
    OVERLAP_DRAW(511,2,32),
    OVERLAP_DRAW(0,1,48),
    OVERLAP_LOAD(0x09000000,511,2,2048),
    OVERLAP_DRAW(511,2,64),
    gsDPSetTextureImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,4,0x0b000000),
    gsDPSetTile(G_IM_FMT_RGBA,G_IM_SIZ_32b,1,40,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0),
    gsDPLoadTile(G_TX_LOADTILE,0,0,3<<2,1<<2),
    BANK_DRAW(40,16),
    /* A normal 8-bit LOADTILE overwrites only the BA bank of row 1.
     * The RG bank is untouched. The same bytes also have an I8 view. */
    LOAD_I8_TILE(0x0c000000,297,8,0,0,7,0,1),
    BANK_DRAW(40,32),
    OVERLAP_DRAW(297,1,80),
    BANK_DRAW(40,64), /* same physical RG/BA view, no TMEM write */
    gsDPSetTextureImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,4,0x0b000000),
    gsDPSetTile(G_IM_FMT_RGBA,G_IM_SIZ_32b,1,40,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0),
    gsDPLoadTile(G_TX_LOADTILE,0,0,3<<2,1<<2),
    BANK_DRAW(40,48),
    gsSPEndDisplayList()
};
static void check_overlapping_tiles(void){
    for(int y=0;y<2;y++)for(int x=0;x<8;x++){
        int v=20+y*8+x,sy=239-(80+y);
        pixel(16+x,sy,v,v,v);pixel(64+x,sy,v,v,v);
        int patched=x<4?100+y*8+2+x:v;
        pixel(32+x,sy,patched,patched,patched);
    }
    for(int x=0;x<8;x++){
        int sx=x^4,v=sx<4?110+sx:28+sx;
        pixel(48+x,159,v,v,v);
        v=(x&1)?255:180+x/2;
        pixel(80+x,159,v,v,v);
    }
    for(int y=0;y<2;y++)for(int x=0;x<4;x++){
        int i=y*4+x,sy=239-(90+y);
        int r=30+3*i,g=80+2*i,b=120+i;
        pixel(16+x,sy,r,g,b);pixel(48+x,sy,r,g,b);
        pixel(32+x,sy,r,g,y?180+(x^2):b);
        pixel(64+x,sy,r,g,y?180+(x^2):b);
    }
}
static void test_overlapping_tiles(void){
    for(unsigned i=0;i<24;i++)((uint8_t*)tile_overlap_src)[i^7]=20+i;
    for(unsigned i=0;i<16;i++)((uint8_t*)tile_overlap_patch)[i^7]=100+i;
    for(unsigned i=0;i<8;i++){
        uint8_t *p=(uint8_t*)bank_overlap_src;
        p[(4*i)^7]=30+3*i;p[(4*i+1)^7]=80+2*i;
        p[(4*i+2)^7]=120+i;p[(4*i+3)^7]=255;
    }
    for(unsigned i=0;i<8;i++)
        ((uint8_t*)bank_overlap_patch)[i^7]=(i&1)?255:180+i/2;
    gSegments[9]=(uintptr_t)tile_overlap_src;
    gSegments[10]=(uintptr_t)tile_overlap_patch;
    gSegments[11]=(uintptr_t)bank_overlap_src;
    gSegments[12]=(uintptr_t)bank_overlap_patch;
    struct RgdsRenderStats before=rgds_gles_stats();
    gfx_start_frame();gfx_run(overlapping_tiles);gfx_end_frame();
    check_overlapping_tiles();
    struct RgdsRenderStats after=rgds_gles_stats();
    require(after.work.texture_shadow_hits>before.work.texture_shadow_hits,"real composite RGBA32 cache hit");
    require(RGDS_P2_DEFER_TMEM_GATHER?
        after.work.texture_shadow_bytes_avoided>=before.work.texture_shadow_bytes_avoided+32:
        after.work.texture_shadow_bytes_avoided==before.work.texture_shadow_bytes_avoided,
        "RGBA32 materialization skipped only on proven cache hit");
    require(gfx_rgds_record_frame(overlapping_tiles),"record mixed LOADTILE/LOADBLOCK and bank overlap");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw mixed TMEM replay");
        check_overlapping_tiles();
        require(rgds_platform_present_pose(),"present mixed TMEM replay");
    }
    puts("PASS: real GBI LOADTILE partial word, strided subrect, 4 KiB wrap, RGBA32 independent bank overwrite and restore, direct and all three poses");
}


/* RGBA32 LOADBLOCK uses DXT per pair of texels, not per bank word.
 * Force the shadow path with an unrelated load before the first view.
 * A single-texel overwrite at the odd row's physical base changes
 * logical x=2, and the independent base-65 view sees physical order. */
static uint64_t rgba_block_a[4],rgba_block_b[1],rgba_block_other[2];
#define LOAD_RGBA_BLOCK(src,base,count,dxt) \
    gsDPSetTextureImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,1,src), \
    gsDPSetTile(G_IM_FMT_RGBA,G_IM_SIZ_32b,0,base,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPLoadBlock(G_TX_LOADTILE,0,0,(count)-1,dxt)
#define DRAW_RGBA_ROW(base,h,x) \
    gsDPSetTile(G_IM_FMT_RGBA,G_IM_SIZ_32b,1,base,0,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPSetTileSize(0,0,0,3<<2,((h)-1)<<2), \
    gsSPTextureRectangle((x)<<2,90<<2,((x)+4)<<2,(90+(h))<<2,0,0,0,1<<10,1<<10)
static Gfx overlapping_rgba_blocks[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    LOAD_RGBA_BLOCK(0x09000000,64,8,1024),
    OVERLAP_LOAD(0x0b000000,90,1,0),
    DRAW_RGBA_ROW(64,2,16),
    LOAD_RGBA_BLOCK(0x0a000000,65,1,0),
    DRAW_RGBA_ROW(64,2,32),
    DRAW_RGBA_ROW(65,1,48),
    /* LOADTILE shares exactly the same bank storage. */
    gsDPSetTextureImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,1,0x0a000000),
    gsDPSetTile(G_IM_FMT_RGBA,G_IM_SIZ_32b,1,64,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0),
    gsDPLoadTile(G_TX_LOADTILE,0,0,0,0),
    DRAW_RGBA_ROW(64,2,64),
    LOAD_RGBA_BLOCK(0x09000000,64,8,1024),
    DRAW_RGBA_ROW(64,2,80),
    /* A 3-byte I8 LOADBLOCK tail is zero-extended to one word in
     * Miyoo. The untouched word of the preceding load survives. */
    OVERLAP_LOAD(0x0b000000,110,2,2048),
    gsDPSetTextureImage(G_IM_FMT_I,G_IM_SIZ_8b,1,0x0a000000),
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_8b,0,111,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0),
    gsDPLoadBlock(G_TX_LOADTILE,0,0,2,0),
    OVERLAP_DRAW(110,2,16),
    OVERLAP_DRAW(111,1,32),
    gsSPEndDisplayList()
};
static void check_rgba_block_pixel(int x,int sy,int i){
    if(i<0)pixel(x,sy,231,17,99);
    else pixel(x,sy,40+3*i,90+2*i,130+i);
}
static void check_overlapping_rgba_blocks(void){
    for(int y=0;y<2;y++)for(int x=0;x<4;x++){
        int i=4*y+x,sy=239-(90+y);
        check_rgba_block_pixel(16+x,sy,i);
        check_rgba_block_pixel(32+x,sy,y==1&&x==2?-1:i);
        check_rgba_block_pixel(64+x,sy,(y==1&&x==2)||(y==0&&x==0)?-1:i);
        check_rgba_block_pixel(80+x,sy,i);
    }
    for(int x=0;x<4;x++)
        check_rgba_block_pixel(48+x,149,x==0?-1:4+(x^2));
    for(int x=0;x<8;x++){
        int v=25+x;
        pixel(16+x,159,v,v,v);
        int q=x^4;
        int tail[8]={231,17,99,0,0,0,0,0};
        v=tail[q];pixel(16+x,158,v,v,v);
        v=tail[x];pixel(32+x,159,v,v,v);
    }
}
static void test_overlapping_rgba_blocks(void){
    for(unsigned i=0;i<8;i++){
        uint8_t *p=(uint8_t*)rgba_block_a;
        p[(4*i)^7]=40+3*i;p[(4*i+1)^7]=90+2*i;
        p[(4*i+2)^7]=130+i;p[(4*i+3)^7]=255;
    }
    uint8_t *p=(uint8_t*)rgba_block_b;
    p[0^7]=231;p[1^7]=17;p[2^7]=99;p[3^7]=255;
    for(unsigned i=0;i<16;i++)((uint8_t*)rgba_block_other)[i^7]=25+i;
    gSegments[9]=(uintptr_t)rgba_block_a;
    gSegments[10]=(uintptr_t)rgba_block_b;
    gSegments[11]=(uintptr_t)rgba_block_other;
    gfx_start_frame();gfx_run(overlapping_rgba_blocks);gfx_end_frame();
    check_overlapping_rgba_blocks();
    require(gfx_rgds_record_frame(overlapping_rgba_blocks),"record RGBA32 LOADBLOCK bank overlap");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw RGBA32 LOADBLOCK replay");
        check_overlapping_rgba_blocks();
        require(rgds_platform_present_pose(),"present RGBA32 LOADBLOCK replay");
    }
    puts("PASS: real GBI RGBA32 LOADBLOCK DXT pairs, single texel bank overwrite, physical alias, mixed LOADTILE, non-32b tail and restore, direct and all three poses");
}


/* Homogeneous loads can still differ from their source view.
 * DXT=0 never swaps an odd row, but the render tile always undoes
 * that swap. Reinterpreting RGBA32 as I8 exposes the separate RG/BA
 * banks, even when the first bank has the same base and owner. */
static uint64_t phase_i8[2],phase_rgba[4];
static Gfx tmem_layout_alias[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    OVERLAP_LOAD(0x09000000,16,2,0),
    OVERLAP_DRAW(16,2,16),
    OVERLAP_LOAD(0x09000000,16,2,2048),
    OVERLAP_DRAW(16,2,32),
    LOAD_RGBA_BLOCK(0x0a000000,64,8,0),
    DRAW_RGBA_ROW(64,2,48),
    OVERLAP_DRAW(64,1,64),
    OVERLAP_DRAW(320,1,80),
    LOAD_RGBA_BLOCK(0x0a000000,64,8,1024),
    DRAW_RGBA_ROW(64,2,96),
    gsSPEndDisplayList()
};
static void check_tmem_layout_alias(void){
    for(int x=0;x<8;x++){
        int v=20+x;
        pixel(16+x,159,v,v,v);pixel(32+x,159,v,v,v);
        v=28+(x^4);pixel(16+x,158,v,v,v);
        v=28+x;pixel(32+x,158,v,v,v);
        v=(x&1)?90+2*(x/2):40+3*(x/2);
        pixel(64+x,159,v,v,v);
        v=(x&1)?255:130+x/2;pixel(80+x,159,v,v,v);
    }
    for(int x=0;x<4;x++)for(int y=0;y<2;y++){
        int i=y?4+(x^2):x;
        pixel(48+x,149-y,40+3*i,90+2*i,130+i);
        i=y*4+x;pixel(96+x,149-y,40+3*i,90+2*i,130+i);
    }
}
static void test_tmem_layout_alias(void){
    for(unsigned i=0;i<16;i++)((uint8_t*)phase_i8)[i^7]=20+i;
    for(unsigned i=0;i<8;i++){
        uint8_t *p=(uint8_t*)phase_rgba;
        p[(4*i)^7]=40+3*i;p[(4*i+1)^7]=90+2*i;
        p[(4*i+2)^7]=130+i;p[(4*i+3)^7]=255;
    }
    gSegments[9]=(uintptr_t)phase_i8;gSegments[10]=(uintptr_t)phase_rgba;
    gfx_start_frame();gfx_run(tmem_layout_alias);gfx_end_frame();check_tmem_layout_alias();
    require(gfx_rgds_record_frame(tmem_layout_alias),"record homogeneous TMEM layout aliases");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw homogeneous TMEM alias replay");check_tmem_layout_alias();
        require(rgds_platform_present_pose(),"present homogeneous TMEM alias replay");
    }
    puts("PASS: homogeneous LOADBLOCK DXT/render pitch mismatch, RGBA32 bank reinterpretation and restore, immediate and replay");
}

/* Exercise the donor pause path's actual RGBA5551 texture representation
 * and COPY-mode display-list commands. Capture data is generated on GLES. */
static uint64_t pause_image[320*240/4];
static Gfx pause_restore[600];
static void test_pause_capture(void){
    uint64_t count=rgds_gles_stats().color_readbacks;
    memset(pause_image,0x5a,sizeof pause_image);
    require(gfx_rgds_record_frame(red_green),"record pause background");
    require(rgds_platform_draw_pose(1),"draw intermediate before capture");
    require(!rgds_gles_capture_top5551(pause_image,sizeof pause_image),"reject intermediate color capture");
    require(pause_image[0]==UINT64_C(0x5a5a5a5a5a5a5a5a)&&rgds_gles_stats().color_readbacks==count,"intermediate did not write or read");
    require(rgds_platform_present_pose(),"present intermediate before capture");
    require(rgds_platform_draw_pose(3),"draw canonical pause background");
    require(!rgds_gles_capture_top5551(pause_image,sizeof pause_image-2),"reject invalid capture span");
    require(rgds_gles_capture_top5551(pause_image,sizeof pause_image),"capture canonical top to native RGBA5551");
    require(rgds_platform_present_pose(),"present canonical pause background");
    require(rgds_gles_stats().color_readbacks==count+1,"exactly one explicit color readback");
    require(((uint16_t*)pause_image)[3]==0xf801&&((uint16_t*)pause_image)[(239*320)^3]==0x07c1,"native capture word order and y origin");
    /* Same strips and COPY-cycle rectangle slopes as PreRender_CopyImage. */
    gSegments[12]=(uintptr_t)pause_image;
    Gfx *q=pause_restore;
    gDPSetColorImage(q++,G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000);
    gDPSetScissor(q++,G_SC_NON_INTERLACE,0,0,320,240);
    gDPSetCycleType(q++,G_CYC_COPY);
    gDPSetRenderMode(q++,G_RM_NOOP,G_RM_NOOP2);
    gDPSetTextureFilter(q++,G_TF_POINT);
    for(int y=0;y<240;y+=6){
        gDPLoadTextureTile(q++,0x0c000000,G_IM_FMT_RGBA,G_IM_SIZ_16b,320,240,0,y,319,y+5,0,
                          G_TX_WRAP,G_TX_WRAP,G_TX_NOMASK,G_TX_NOMASK,G_TX_NOLOD,G_TX_NOLOD);
        gSPTextureRectangle(q++,0,y<<2,319<<2,(y+5)<<2,G_TX_RENDERTILE,0,y<<5,4<<10,1<<10);
    }
    gSPEndDisplayList(q++);
    require(q<=pause_restore+600,"bounded restore command buffer");
    require(gfx_rgds_record_frame(pause_restore),"record real COPY-cycle restore strips");
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw restored pause background");
        pixel(0,239,255,0,0);pixel(319,120,255,0,0);
        pixel(0,119,0,255,0);pixel(319,0,0,255,0);
        require(rgds_platform_present_pose(),"present restored pause background");
    }
    require(rgds_gles_stats().color_readbacks==count+1,"restore does not read color back");
    puts("PASS: canonical pause color capture, native RGBA5551, real donor COPY restore; no intermediate or per-frame readback");
}



/* COPY alpha bit is independent of BLENDCOLOR. Draw an RGBA5551
 * texture with alternating alpha over a blue destination, then turn
 * compare off. In each generation, test exact first/last texel. */
static uint64_t copy_alpha_tex[2];
#define COPY_ALPHA_RECT(x) gsSPTextureRectangle((x)<<2,16<<2,((x)+7)<<2,16<<2,0,0,0,4<<10,1<<10)
static Gfx copy_alpha_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetOtherMode(G_CYC_FILL,G_RM_NOOP|G_RM_NOOP2),
    gsDPSetFillColor(0x003f003f),gsDPFillRectangle(0,0,319,239),
    gsDPSetOtherMode(G_CYC_COPY|G_TF_POINT|G_TP_NONE,G_RM_NOOP|G_RM_NOOP2|G_AC_THRESHOLD),
    gsDPSetBlendColor(0,0,0,255),
    gsDPLoadTextureBlock(0x09000000,G_IM_FMT_RGBA,G_IM_SIZ_16b,8,1,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    COPY_ALPHA_RECT(8),gsDPSetBlendColor(0,0,0,0),COPY_ALPHA_RECT(24),
    gsDPSetAlphaCompare(G_AC_NONE),COPY_ALPHA_RECT(40),
    gsSPEndDisplayList()
};
static void check_copy_alpha(void){
    for(int x=0;x<8;x++){
        int pass=x&1;
        pixel(8+x,223,pass?255:0,0,pass?0:255);
        pixel(24+x,223,pass?255:0,0,pass?0:255);
        pixel(40+x,223,255,0,0);
    }
}
static void test_copy_alpha(void){
    for(int x=0;x<8;x++)((uint16_t*)copy_alpha_tex)[x^3]=(uint16_t)(0xf800|(x&1));
    gSegments[9]=(uintptr_t)copy_alpha_tex;
    gfx_start_frame();gfx_run(copy_alpha_dl);gfx_end_frame();check_copy_alpha();
    require(gfx_rgds_record_frame(copy_alpha_dl),"record RGBA5551 COPY alpha-bit gate");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw COPY alpha-bit gate");check_copy_alpha();
        require(rgds_platform_present_pose(),"present COPY alpha-bit gate");
    }
    puts("PASS: real GBI RGBA5551 COPY alpha-bit rejection preserves destination, ignores blend threshold and survives replay");
}


/* TransitionTile_InitGraphics uses 32x32 quads, 33x33 LOADTILE
 * windows into the captured screen, and half texture scale. Model
 * two adjacent original-style quads, using a generated image and
 * the same native-address cache invalidation as banana_game_loop.
 * The upstream tile transition is unused in retail OoT; this is a
 * bounded synthetic test of its actual GBI sequence, not gameplay. */
static struct {
    Mtx projection,model;
    Vp viewport;
    Vtx vertices[6];
} trans_geo;
#define TSEG(field) (0x06000000u+(uint32_t)offsetof(__typeof__(trans_geo),field))
static Gfx trans_tile_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPTexture(0x8000,0x8000,0,G_TX_RENDERTILE,G_ON),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_AD_DISABLE|G_CD_MAGICSQ|G_TC_FILT|G_TF_BILERP|G_TP_PERSP|G_CYC_1CYCLE,
        G_AC_NONE|G_ZS_PIXEL|G_RM_AA_OPA_SURF|G_RM_AA_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGB,G_CC_DECALRGB),
    gsSPViewport(TSEG(viewport)),
    gsSPMatrix(TSEG(projection),G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPMatrix(TSEG(model),G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPVertex(TSEG(vertices),6,0),
    gsDPLoadTextureTile(0x0c000000,G_IM_FMT_RGBA,G_IM_SIZ_16b,320,240,32,96,64,128,0,
        G_TX_WRAP,G_TX_WRAP,0,0,0,0),
    gsSP1Quadrangle(0,1,4,3,0),
    gsDPLoadTextureTile(0x0c000000,G_IM_FMT_RGBA,G_IM_SIZ_16b,320,240,64,96,96,128,0,
        G_TX_WRAP,G_TX_WRAP,0,0,0,0),
    gsSP1Quadrangle(1,2,5,4,0),
    gsSPEndDisplayList()
};
static void check_trans_tiles(int generation){
    for(int y=100;y<=124;y+=24)for(int x=40;x<=80;x+=40)
        pixel(x,239-y,generation?0:y<120?255:0,generation?0:y>=120?255:0,generation?255:0);
    pixel(24,139,0,0,0);pixel(104,139,0,0,0);
}
static void test_transition_capture_generations(void){
    memset(&trans_geo,0,sizeof trans_geo);
    float p[4][4]={{2.f/320.f,0,0,0},{0,-2.f/240.f,0,0},{0,0,0,0},{-1,1,0,1}};
    float m[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    guMtxF2L(p,&trans_geo.projection);guMtxF2L(m,&trans_geo.model);
    trans_geo.viewport.vp.vscale[0]=640;trans_geo.viewport.vp.vscale[1]=480;
    trans_geo.viewport.vp.vtrans[0]=640;trans_geo.viewport.vp.vtrans[1]=480;
    for(int i=0;i<6;i++){
        int x=32+32*(i%3),y=96+32*(i/3);
        trans_geo.vertices[i].v.ob[0]=x;trans_geo.vertices[i].v.ob[1]=y;
        trans_geo.vertices[i].v.tc[0]=x<<6;trans_geo.vertices[i].v.tc[1]=y<<6;
        memset(trans_geo.vertices[i].v.cn,255,4);
    }
    uintptr_t prev=gSegments[6];gSegments[6]=(uintptr_t)&trans_geo;
    gSegments[12]=(uintptr_t)pause_image;
    require(rgds_gles_prepare_resolution(1,480,360),"prepare higher upper target for capture isolation");
    uint64_t reads=rgds_gles_stats().color_readbacks;
    for(int generation=0;generation<2;generation++){
        /* Real capture after canonical rendering. For the second
         * generation use a higher upper target if available; the
         * game buffer must still be 320x240, without presentation UI. */
        rgds_gles_select_resolution(generation?1:0);
        require(gfx_rgds_record_frame(generation?blue_clip:red_green),"record transition capture source");
        require(rgds_platform_draw_pose(3),"draw transition capture source");
        require(rgds_gles_capture_top5551(pause_image,sizeof pause_image),"capture transition source");
        require(rgds_platform_present_pose(),"present transition capture source");
        PortRgds_ForgetTextureRange(pause_image,sizeof pause_image);
        gfx_texture_cache_invalidate_range(pause_image,sizeof pause_image);
        rgds_gles_select_resolution(0);
        require(gfx_rgds_record_frame(trans_tile_dl),"record transition quads with reused capture address");
        for(unsigned pose=1;pose<=3;pose++){
            require(rgds_platform_draw_pose(pose),"draw transition tile capture generation");
            check_trans_tiles(generation);
            require(rgds_platform_present_pose(),"present transition tile capture generation");
        }
    }
    gSegments[6]=prev;
    require(rgds_gles_stats().color_readbacks==reads+2,"transition exactly one read per explicit capture, not per pose");
    puts("PASS: transition-style real GBI 33x33 LOADTILE and adjacent quads; refreshed same-address canonical capture, all poses");
}

static uint64_t preview_image[64*112/4];
static Gfx preview_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetCycleType(G_CYC_FILL),gsDPSetFillColor(0x003f003f),
    gsDPFillRectangle(0,0,319,239),
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,64,0x0d000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,64,112),
    gsDPSetFillColor(0xf801f801),gsDPFillRectangle(0,0,63,55),
    gsDPSetFillColor(0x07c107c1),gsDPFillRectangle(0,56,63,111),
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetFillColor(0xffc1ffc1),gsDPFillRectangle(160,0,319,119),
    gsSPEndDisplayList(),
};
static Gfx preview_texture_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetCycleType(G_CYC_1CYCLE),gsDPSetRenderMode(G_RM_OPA_SURF,G_RM_OPA_SURF2),
    gsDPSetTextureFilter(G_TF_POINT),gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPLoadTextureBlock(0x0d000000,G_IM_FMT_RGBA,G_IM_SIZ_16b,64,4,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    gsSPTextureRectangle(0,0,64<<2,4<<2,0,0,0,1<<10,1<<10),
    gsDPLoadTextureBlock(0x0d001c00,G_IM_FMT_RGBA,G_IM_SIZ_16b,64,4,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    gsSPTextureRectangle(0,4<<2,64<<2,8<<2,0,0,0,1<<10,1<<10),
    gsSPEndDisplayList(),
};
static void test_preview(void){
    memset(preview_image,0x5a,sizeof preview_image);
    gSegments[13]=(uintptr_t)preview_image;
    uint64_t count=rgds_gles_stats().preview_readbacks;
    require(!rgds_gles_request_preview(preview_image,64,113),"reject wrong preview dimensions");
    require(rgds_gles_request_preview(preview_image,64,112),"register equipment preview");
    require(gfx_rgds_record_frame(preview_dl),"record screen/preview/screen target changes");
    require(rgds_platform_draw_pose(1),"intermediate screen, no preview side effects");
    pixel(20,200,0,0,255);pixel(200,200,255,255,0);
    require(rgds_platform_present_pose(),"present intermediate screen");
    size_t bytes=0;
    require(!rgds_gles_take_preview(&bytes)&&!bytes&&preview_image[0]==UINT64_C(0x5a5a5a5a5a5a5a5a),"intermediate preview is not written");
    require(rgds_platform_draw_pose(3),"canonical screen and preview");
    pixel(20,200,0,0,255);pixel(200,200,255,255,0);
    require(rgds_platform_present_pose(),"present canonical screen");
    require(rgds_gles_take_preview(&bytes)==preview_image&&bytes==sizeof preview_image,"consume canonical preview once");
    require(!rgds_gles_take_preview(&bytes)&&!rgds_gles_preview_pending(),"preview completion is not reused");
    require(((uint16_t*)preview_image)[3]==0xf801&&((uint16_t*)preview_image)[(111*64)^3]==0x07c1,"preview FBO RGBA5551 and origin");
    require(rgds_gles_stats().preview_readbacks==count+1,"one preview readback");
    PortRgds_ForgetTextureRange(preview_image,sizeof preview_image);
    gfx_texture_cache_invalidate_range(preview_image,sizeof preview_image);
    require(gfx_rgds_record_frame(preview_texture_dl),"sample completed preview next update");
    require(rgds_platform_draw_pose(3),"draw completed preview texture");
    pixel(20,238,255,0,0);pixel(20,234,0,255,0);
    require(rgds_platform_present_pose(),"present completed preview texture");
    puts("PASS: isolated equipment preview target, canonical-only readback, next-update donor texture sampling");
}


/* Original donor baseline JPEG decoder + real S2DEX2 background commands.
 * A four-quadrant, generated 320x240 JPEG makes row/strip/origin errors visible. */
extern int PortJpeg_DecodeRoomImageInPlace(void*);
static uint64_t room_image[320*240/4],bad_room[320*240/4];
static uObjBg room_bg;
static Gfx room_copy[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPLoadUcodeEx(0x08000000,0,0x800),
    gsDPSetCycleType(G_CYC_COPY),
    gsDPSetRenderMode(G_RM_NOOP,G_RM_NOOP2),
    gsSPBgRectCopy(0x0e000000),
    gsSPLoadUcodeEx(0,0,0x800),
    gsSPEndDisplayList(),
};
static Gfx room_scaled[]={
    /* RGBA32 output isolates decoder/sampler correctness from RGB555 write. */
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPLoadUcodeEx(0x08000000,0,0x800),
    gsDPSetCycleType(G_CYC_1CYCLE),
    gsDPSetRenderMode(G_RM_OPA_SURF,G_RM_OPA_SURF2),
    gsDPSetTextureFilter(G_TF_POINT),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsSPBgRect1Cyc(0x0e000000),
    gsSPLoadUcodeEx(0,0,0x800),
    gsSPEndDisplayList(),
};
static int room_gray(int x,int y){
    int v=y<112?(x<160?68:132):(x<160?196:228);
    return (v>>3)*255/31;
}
static void check_room(int dx,int dy){
    const int xs[]={0,17,159,160,319};
    for(int y=0;y<240;y++){
        for(unsigned j=0;j<sizeof xs/sizeof xs[0];j++){
            int x=xs[j],sx=x-dx,sy=y-dy;
            int v=(sx>=0&&sx<320&&sy>=0&&sy<240)?room_gray(sx,sy):0;
            pixel(x,239-y,v,v,v);
        }
    }
}
static void test_room_background(void){
    const char *path=getenv("RGDS_TEST_ROOM_JPEG");
    require(path!=NULL,"generated room JPEG path");
    FILE *fp=fopen(path,"rb");require(fp!=NULL,"open generated room JPEG");
    uint8_t jpg[8192];size_t n=fread(jpg,1,sizeof jpg,fp);
    require(n>4&&n<sizeof jpg&&feof(fp)&&fclose(fp)==0,"bounded JPEG fixture");
    for(size_t i=0;i<n;i++)((uint8_t*)room_image)[i^7]=jpg[i];
    memcpy(bad_room,room_image,sizeof room_image);
    ((uint8_t*)bad_room)[4^7]=0;((uint8_t*)bad_room)[5^7]=1;
    require(PortJpeg_DecodeRoomImageInPlace(bad_room)<0,"reject malformed segment length");
    require(((uint8_t*)bad_room)[0^7]==255&&((uint8_t*)bad_room)[1^7]==216,"failed JPEG does not overwrite source");
    /* Interrupt the scan after multiple MCUs have been decoded. */
    size_t scan=2;
    while(scan+4<n && jpg[scan+1]!=0xda)
        scan+=2+256u*jpg[scan+2]+jpg[scan+3];
    require(scan+4<n,"locate room scan");
    scan+=2+256u*jpg[scan+2]+jpg[scan+3];
    require(scan+16<n,"room entropy stream");
    size_t cut=(scan+n)/2;
    memcpy(bad_room,room_image,sizeof room_image);
    ((uint8_t*)bad_room)[cut^7]=255;
    ((uint8_t*)bad_room)[(cut+1)^7]=217;
    require(PortJpeg_DecodeRoomImageInPlace(bad_room)<0,"reject premature end of scan");
    ((uint8_t*)bad_room)[cut^7]=jpg[cut];
    ((uint8_t*)bad_room)[(cut+1)^7]=jpg[cut+1];
    require(!memcmp(bad_room,room_image,sizeof room_image),"partial decode leaves all guest bytes intact");
    require(PortJpeg_DecodeRoomImageInPlace(room_image)==1,"decode native room baseline JPEG");
    require(PortJpeg_DecodeRoomImageInPlace(room_image)==0,"second visit does not decode RGBA5551");
    require(sizeof(room_bg)==40&&offsetof(uObjBg_t,imagePtr)==16,"S2DEX descriptor ABI");
    memset(&room_bg,0,sizeof room_bg);
    room_bg.b.imageW=room_bg.b.frameW=320<<2;
    room_bg.b.imageH=room_bg.b.frameH=240<<2;
    room_bg.b.imageFmt=G_IM_FMT_RGBA;room_bg.b.imageSiz=G_IM_SIZ_16b;
    room_bg.b.imageLoad=G_BGLT_LOADTILE;room_bg.b.imagePtr=0x0f000000u;
    gSegments[8]=(uintptr_t)gspS2DEX2d_fifoTextStart;
    gSegments[14]=(uintptr_t)&room_bg;gSegments[15]=(uintptr_t)room_image;
    require(gfx_rgds_record_frame(room_copy),"S2DEX BG_COPY");
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw decoded background strips");
        check_room(0,0);
        require(rgds_platform_present_pose(),"present decoded background");
    }
    /* Same scale=1 path used by Room_DrawBackground2D, with quake offset. */
    room_bg.s.scaleW=room_bg.s.scaleH=1<<10;
    room_bg.s.frameX=3<<2;room_bg.s.frameY=2<<2;
    require(gfx_rgds_record_frame(room_scaled),"S2DEX BG_1CYC with quake offset");
    require(rgds_platform_draw_pose(3),"draw offset S2DEX background");
    check_room(3,2);
    require(rgds_platform_present_pose(),"present offset background");
    require(gfx_rgds_record_frame(red_green),"return to F3DEX2 after S2DEX");
    require(rgds_platform_draw_pose(3),"draw next F3DEX2 frame");
    pixel(20,200,255,0,0);pixel(20,40,0,255,0);
    require(rgds_platform_present_pose(),"present F3DEX2 after background");
    puts("PASS: donor JPEG decode, bounded malformed segment rejection, S2DEX2 BG_COPY/BG_1CYC, strip boundaries and microcode return");
}


/* The lens uses a 64x64 I8 mask with both axes MIRROR|CLAMP. Use
 * asymmetric generated data to test the native donor upload and cache key. */
static uint64_t mirror_mask[64*64/8];
static Gfx mirror_dl[]={
    /* RGBA32 output isolates decoder/sampler correctness from RGB555 write. */
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetCycleType(G_CYC_1CYCLE),
    gsDPSetRenderMode(G_RM_OPA_SURF,G_RM_OPA_SURF2),
    gsDPSetTextureFilter(G_TF_POINT),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPLoadTextureBlock(0x07000000,G_IM_FMT_I,G_IM_SIZ_8b,64,64,0,
        G_TX_MIRROR|G_TX_CLAMP,G_TX_MIRROR|G_TX_CLAMP,6,6,0,0),
    gsSPTextureRectangle(0,0,64<<2,64<<2,0,0,0,1<<10,1<<10),
    gsDPSetTileSize(0,0,0,127<<2,127<<2),
    gsSPTextureRectangle(80<<2,0,240<<2,160<<2,0,0,0,1<<10,1<<10),
    gsDPSetTileSize(0,0,0,63<<2,63<<2),
    gsSPTextureRectangle(250<<2,0,314<<2,64<<2,0,0,0,1<<10,1<<10),
    gsSPEndDisplayList(),
};
static int mirror_gray(int x,int y){return 32+(x>=32?64:0)+(y>=32?128:0);}
static int mirrored(int v){if(v>=128)v=127;return v<64?v:127-v;}
static void test_mirror_clamp(void){
    for(int y=0;y<64;y++)for(int x=0;x<64;x++)
        ((uint8_t*)mirror_mask)[(y*64+x)^7]=(uint8_t)mirror_gray(x,y);
    gSegments[7]=(uintptr_t)mirror_mask;
    require(gfx_rgds_record_frame(mirror_dl),"one and two mirror periods from same I8 source");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw mirror+clamp pose");
        const int xy[]={4,40,70,100,127,140,159};
        for(unsigned iy=0;iy<sizeof xy/sizeof xy[0];iy++)for(unsigned ix=0;ix<sizeof xy/sizeof xy[0];ix++){
            int x=xy[ix],y=xy[iy],v=mirror_gray(mirrored(x),mirrored(y));
            pixel(80+x,239-y,v,v,v);
            if(x<64&&y<64){
                v=mirror_gray(x,y);
                pixel(x,239-y,v,v,v);
                pixel(250+x,239-y,v,v,v);
            }
        }
        require(rgds_platform_present_pose(),"present mirror+clamp pose");
    }
    puts("PASS: native I8 MIRROR+CLAMP both axes, one/two-period cache identity and clamped outer edges");
}



/* SETTILE mask changes the period independently of the loaded source.
 * Exercise the actual donor GBI parser, texture cache, coordinate
 * shifts (right 1 and left 1), and independent S/T repeat/mirror. */
static uint64_t mask_i8[8];
#define MASK_RECT(x,cs,ct,ms,mt,ss,st) \
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_8b,1,0,G_TX_RENDERTILE,0,ct,mt,st,cs,ms,ss), \
    gsDPSetTileSize(G_TX_RENDERTILE,0,0,7<<2,7<<2), \
    gsSPTextureRectangle((x)<<2,40<<2,((x)+16)<<2,48<<2,0,0,0,1<<10,1<<10)
static Gfx mask_periods[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPLoadTextureBlock(0x0b000000,G_IM_FMT_I,G_IM_SIZ_8b,8,8,0,
        G_TX_WRAP,G_TX_WRAP,3,3,0,0),
    MASK_RECT(16,G_TX_WRAP,G_TX_WRAP,3,3,0,0),
    MASK_RECT(40,G_TX_WRAP,G_TX_WRAP,2,1,0,0),
    MASK_RECT(64,G_TX_MIRROR,G_TX_MIRROR,2,2,0,0),
    MASK_RECT(88,G_TX_WRAP,G_TX_WRAP,2,2,1,15),
    MASK_RECT(112,G_TX_WRAP,G_TX_WRAP,0,0,0,0),
    MASK_RECT(136,G_TX_WRAP,G_TX_WRAP,3,3,0,0),
    gsSPEndDisplayList()
};
static int ref_mask_coord(int i,unsigned mask,int mirror){
    if(!mask)return i<0?0:i>7?7:i;
    if(mirror&&(i&(1<<mask)))i=~i;
    return i&((1<<mask)-1);
}
static void check_mask_periods(void){
    const int xs[]={16,40,64,88,112,136};
    const unsigned sm[]={3,2,2,2,0,3},tm[]={3,1,2,2,0,3};
    for(unsigned k=0;k<6;k++)for(int y=0;y<8;y++)for(int x=0;x<16;x++){
        int sx=ref_mask_coord(k==3?x/2:x,sm[k],k==2);
        int sy=ref_mask_coord(k==3?2*y+1:y,tm[k],k==2);
        int v=16+sx*3+sy*23;
        pixel(xs[k]+x,239-(40+y),v,v,v);
    }
}
static void test_mask_periods(void){
    for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++)
        ((uint8_t*)mask_i8)[(y*8+x)^7]=16+x*3+y*23;
    gSegments[11]=(uintptr_t)mask_i8;
    gfx_start_frame();gfx_run(mask_periods);gfx_end_frame();
    check_mask_periods();
    require(gfx_rgds_record_frame(mask_periods),"record independent mask periods and signed shifts");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw real GBI mask-period replay");
        check_mask_periods();
        require(rgds_platform_present_pose(),"present mask-period replay");
    }
    puts("PASS: GBI independent mask periods, mirror, zero-mask clamp, shifts 1/15, cache return and all three poses");
}

/* Both real Actor_DrawLensActors modes. The source is an invented mask,
 * with the donor's 0 inner / 74 outer intensity and exact GBI tile/UV
 * shape, not original Nintendo assets. Actor geometry is a green quad
 * behind the primitive-Z=0 mask, so wrong depth writes cannot pass. */
static uint64_t lens_mask[64*64/8];
static struct { Mtx projection,model; Vp vp; Vtx vertices[4]; } lens_geo;
#define LSEG(field) (0x06000000u+(uint32_t)offsetof(__typeof__(lens_geo),field))
#define LENS_BEGIN \
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000), \
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240), \
    gsSPClearGeometryMode(0xffffffffu), \
    gsDPSetBlendColor(0,0,0,8), /* original z_rcp.c setup register */ \
    gsDPSetOtherMode(G_CYC_FILL,G_RM_NOOP|G_RM_NOOP2), \
    gsDPSetFillColor(0x003f003f),gsDPFillRectangle(0,0,319,239)
#define LENS_TEX \
    gsDPLoadTextureBlock(0x07000000,G_IM_FMT_I,G_IM_SIZ_8b,64,64,0, \
        G_TX_MIRROR|G_TX_CLAMP,G_TX_MIRROR|G_TX_CLAMP,6,6,0,0), \
    gsDPSetTileSize(0,96<<2,56<<2,223<<2,183<<2), \
    gsSPTextureRectangle(0,0,320<<2,240<<2,0,70<<5,50<<5,576,597), \
    gsDPPipeSync()
#define LENS_MODE_H (G_AD_DISABLE|G_CD_MAGICSQ|G_CK_NONE|G_TC_FILT|G_TF_BILERP|G_TT_NONE|G_TL_TILE|G_TD_CLAMP|G_TP_NONE|G_CYC_1CYCLE|G_PM_NPRIMITIVE)
#define LENS_RED_MASK \
    gsDPSetOtherMode(LENS_MODE_H,G_AC_THRESHOLD|G_ZS_PRIM|Z_UPD|G_RM_CLD_SURF|G_RM_CLD_SURF2), \
    gsDPSetCombineMode(G_CC_MODULATEIA_PRIM,G_CC_MODULATEIA_PRIM), \
    gsDPSetPrimColor(0,0,255,0,0,255),gsDPSetPrimDepth(0,0),LENS_TEX
#define LENS_INVERSE_MASK \
    gsDPSetOtherMode(LENS_MODE_H,G_AC_THRESHOLD|G_ZS_PRIM|Z_UPD|IM_RD|CVG_DST_SAVE|ZMODE_OPA|FORCE_BL| \
        GBL_c1((uint32_t)G_BL_CLR_BL,G_BL_0,G_BL_CLR_MEM,G_BL_1MA)|GBL_c2((uint32_t)G_BL_CLR_BL,G_BL_0,G_BL_CLR_MEM,G_BL_1MA)), \
    gsDPSetCombineLERP(PRIMITIVE,TEXEL0,PRIM_LOD_FRAC,0,PRIMITIVE,TEXEL0,PRIM_LOD_FRAC,0, \
        PRIMITIVE,TEXEL0,PRIM_LOD_FRAC,0,PRIMITIVE,TEXEL0,PRIM_LOD_FRAC,0), \
    gsDPSetPrimColor(0,255,74,74,74,74),gsDPSetPrimDepth(0,0),LENS_TEX
#define LENS_ACTOR \
    gsDPSetOtherMode(G_CYC_1CYCLE,G_RM_AA_ZB_OPA_SURF|G_RM_AA_ZB_OPA_SURF2), \
    gsSPLoadGeometryMode(G_ZBUFFER|G_SHADE),gsDPSetCombineMode(G_CC_SHADE,G_CC_SHADE), \
    gsSPViewport(LSEG(vp)), \
    gsSPMatrix(LSEG(projection),G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH), \
    gsSPMatrix(LSEG(model),G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH), \
    gsSPVertex(LSEG(vertices),4,0),gsSP2Triangles(0,1,2,0,0,2,3,0)
static Gfx lens_unmasked[]={LENS_BEGIN,LENS_ACTOR,gsSPEndDisplayList()};
static Gfx lens_red_only[]={LENS_BEGIN,LENS_RED_MASK,gsSPEndDisplayList()};
/* Actual register writes, not backend uniforms. Zero is inclusive;
 * 75 rejects both 0 and 74. All draws have the same mask material. */
static Gfx lens_red_zero[]={LENS_BEGIN,gsDPSetBlendColor(0,0,0,0),LENS_RED_MASK,gsSPEndDisplayList()};
static Gfx lens_red_high[]={LENS_BEGIN,gsDPSetBlendColor(0,0,0,75),LENS_RED_MASK,gsSPEndDisplayList()};
static Gfx lens_inverse_only[]={LENS_BEGIN,LENS_INVERSE_MASK,gsSPEndDisplayList()};
static Gfx lens_show[]={LENS_BEGIN,LENS_RED_MASK,LENS_ACTOR,gsSPEndDisplayList()};
static Gfx lens_hide[]={LENS_BEGIN,LENS_INVERSE_MASK,LENS_ACTOR,gsSPEndDisplayList()};
/* The final HIDE_ACTORS tint does not update Z in Actor_DrawLensActors. */
static Gfx lens_hide_full[]={LENS_BEGIN,LENS_INVERSE_MASK,LENS_ACTOR,
    gsDPSetOtherMode(LENS_MODE_H,G_AC_THRESHOLD|G_ZS_PRIM|G_RM_CLD_SURF|G_RM_CLD_SURF2),
    gsDPSetCombineMode(G_CC_MODULATEIA_PRIM,G_CC_MODULATEIA_PRIM),
    gsDPSetPrimColor(0,0,255,0,0,255),LENS_TEX,gsSPEndDisplayList()};
static void setup_lens(void){
    for(int y=0;y<64;y++)for(int x=0;x<64;x++){
        int dx=63-x,dy=63-y;
        ((uint8_t*)lens_mask)[(64*y+x)^7]=(uint8_t)(dx*dx+dy*dy<=40*40?0:74);
    }
    float unit[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    float scale[4][4]={{.125f,0,0,0},{0,.125f,0,0},{0,0,1,0},{0,0,0,1}};
    guMtxF2L(unit,&lens_geo.model);guMtxF2L(scale,&lens_geo.projection);
    lens_geo.vp.vp.vscale[0]=640;lens_geo.vp.vp.vscale[1]=480;
    lens_geo.vp.vp.vtrans[0]=640;lens_geo.vp.vp.vtrans[1]=480;
    const int xy[4][2]={{-8,-8},{8,-8},{8,8},{-8,8}};
    for(int i=0;i<4;i++){
        lens_geo.vertices[i].v.ob[0]=xy[i][0];lens_geo.vertices[i].v.ob[1]=xy[i][1];
        lens_geo.vertices[i].v.cn[1]=lens_geo.vertices[i].v.cn[3]=255;
    }
    gSegments[6]=(uintptr_t)&lens_geo;gSegments[7]=(uintptr_t)lens_mask;
}
static void check_lens(unsigned mode){
    if(mode==0){
        pixel(160,120,0,255,0);
        pixel(10,10,21,0,181);pixel(310,10,21,0,181);
        pixel(10,230,21,0,181);pixel(310,230,21,0,181);
    }else{
        pixel(160,120,0,0,255);
        int r=mode==2?21:0,g=mode==2?181:255;
        pixel(10,10,r,g,0);pixel(310,10,r,g,0);
        pixel(10,230,r,g,0);pixel(310,230,r,g,0);
    }
}
static void test_lens(void){
    setup_lens();
    /* Isolate geometry and mask writes before testing their composition.
     * These checks report the actual canonical D24 attachment, not a
     * guessed change to the color oracle. */
    gfx_start_frame();gfx_run(lens_unmasked);gfx_end_frame();
    fprintf(stderr,"[lens] unmasked actor\n");
    pixel(150,120,0,255,0);pixel(160,120,0,255,0);
    pixel(10,10,0,255,0);pixel(310,230,0,255,0);
    Gfx *limits[]={lens_red_zero,lens_red_high};
    for(unsigned i=0;i<2;i++){
        for(unsigned recorded=0;recorded<2;recorded++){
            if(recorded){
                require(gfx_rgds_record_frame(limits[i]),"record actual blend-color register");
                for(unsigned pose=1;pose<=3;pose++){
                    require(rgds_platform_draw_pose(pose),"draw alpha-reference replay");
                    require(rgds_platform_present_pose(),"present alpha-reference replay");
                }
            }else{
                gfx_start_frame();gfx_run(limits[i]);gfx_end_frame();
            }
            Port3ds_RequestDepth();
            int w=0,h=0;const uint32_t *z=Port3ds_GetDepth(&w,&h);
            require(z&&w==320&&h==240,"read threshold-specific canonical depth");
            uint32_t center=z[120*w+160],corner=z[10*w+10];
            require(i==0?(center<0x100&&corner<0x100):(center>0xf00000&&corner>0xf00000),
                "G_SETBLENDCOLOR zero/elevated thresholds affect depth, including replay");
        }
    }
    /* Restore the real game's setup value before either ordinary lens case. */
    Gfx *only[]={lens_red_only,lens_inverse_only};
    for(unsigned i=0;i<2;i++){
        gfx_start_frame();gfx_run(only[i]);gfx_end_frame();
        Port3ds_RequestDepth();
        int w=0,h=0;const uint32_t *z=Port3ds_GetDepth(&w,&h);
        require(z&&w==320&&h==240,"read actual lens canonical depth");
        uint32_t center=z[120*w+160],corner=z[10*w+10];
        fprintf(stderr,"[lens] mask=%u center D24=%06x corner D24=%06x\n",i,center,corner);
        require(i==0?(center>0xf00000&&corner<0x100):(center<0x100&&corner>0xf00000),
            "lens mask writes only intended half of depth target");
        pixel(160,120,0,0,255);
        if(i==0)pixel(10,10,21,0,181);
        else pixel(10,10,0,0,255);
    }
    Gfx *dl[]={lens_show,lens_hide,lens_hide_full};
    for(unsigned mode=0;mode<3;mode++){
        fprintf(stderr,"[lens] combined mode=%u direct\n",mode);
        gfx_start_frame();gfx_run(dl[mode]);gfx_end_frame();
        check_lens(mode);
        require(gfx_rgds_record_frame(dl[mode]),"record real lens depth/color commands");
        for(unsigned pose=1;pose<=3;pose++){
            require(rgds_platform_draw_pose(pose),"draw lens replay");
            check_lens(mode);
            require(rgds_platform_present_pose(),"present lens replay");
        }
    }
    puts("PASS: both donor Lens of Truth mask modes, preserved destination, actor depth occlusion and final tint in direct/replay");
}

/* This deliberately calls the backend API directly, bypassing the
 * interpreter's rendering_state cache. Run it LAST: mutating depth,
 * blend or shader state behind the donor's back invalidates all later
 * donor draws. The production path never mixes these two owners. */
static void test_cpu_depth_last(void){
    /* Use the actual donor z-buffer reader, with asymmetric geometry to
     * detect any mistaken 3DS rotation/pillarbox or GLES origin mapping. */
    struct GfxRenderingAPI *a=&gfx_rgds_gles_api;
    a->set_depth_test(true);a->set_depth_mask(true);a->start_frame();
    uint64_t key=((uint64_t)CCS_SHADE<<12)|((uint64_t)CCS_1<<28)|((uint64_t)CCS_COMB<<44)|((uint64_t)CCS_COMBA<<60);
    require(a->create_and_load_new_shader(key,0)!=NULL,"depth fixture shader");
    float v[39]={-.4f,.2f,-.5f,1,0,0,0,0,1,0,0,1,0,
                  .4f,.2f,-.5f,1,0,0,0,0,1,0,0,1,0,
                  0,.8f,-.5f,1,0,0,0,0,1,0,0,1,0};
    a->draw_triangles(v,39,1);
    require(rgds_gles_finish_top(),"asymmetric depth frame");
    require(rgds_gles_compose(320,480),"compose before CPU depth read");
    uint64_t reads=rgds_gles_stats().depth_readbacks;
    uint16_t near=PortZBuf_Read(160,60),far=PortZBuf_Read(160,180);
    require(near>=0x0ff4&&near<=0x0ffc&&far==0xfffc,"native depth orientation and N64 z encoding");
    require(PortZBuf_Read(160,60)==near&&rgds_gles_stats().depth_readbacks==reads+1,"one snapshot shared by all canonical queries");
    puts("PASS: native CPU depth reader from GLES canonical D24 target; no intermediate snapshots");
}

/* Same palette bytes, same CI source and same tile state. Only TLUT
 * interpretation changes. Exercise both SETOTHERMODE encodings and a
 * return to the original cache entry. No retail assets. */
static uint64_t tlut_test_palette[64],tlut_test_ci4[2],tlut_test_ci8[2];
#define TLUT_RECT(x) gsSPTextureRectangle((x)<<2,16<<2,((x)+24)<<2,32<<2,G_TX_RENDERTILE,0,0,1<<10,1<<10)
#define TLUT_MODE (G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE|G_TT_IA16)
#define TLUT_RM (G_RM_OPA_SURF|G_RM_OPA_SURF2)
static Gfx tlut_modes[]={
    /* RGBA32 output isolates decoder/sampler correctness from RGB555 write. */
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE|G_TT_RGBA16,TLUT_RM),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPLoadTLUT_pal256(0x09000000),
    gsDPLoadTextureBlock_4b(0x0a000000,G_IM_FMT_CI,16,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    TLUT_RECT(8),gsDPSetTextureLUT(G_TT_IA16),TLUT_RECT(40),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE|G_TT_RGBA16,TLUT_RM),TLUT_RECT(72),
    gsDPLoadTextureBlock(0x0b000000,G_IM_FMT_CI,G_IM_SIZ_8b,8,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    TLUT_RECT(104),gsDPSetOtherMode(TLUT_MODE,TLUT_RM),TLUT_RECT(136),
    gsDPSetTextureLUT(G_TT_RGBA16),TLUT_RECT(168),gsSPEndDisplayList()
};
static void check_tlut_modes(void){
    pixel(12,220,131,24,255);pixel(44,220,128,128,128);pixel(76,220,131,24,255);
    pixel(108,220,131,24,255);pixel(140,220,128,128,128);pixel(172,220,131,24,255);
}
static void test_tlut_modes(void){
    for(unsigned i=0;i<256;i++)tlut_test_palette[i/4]=UINT64_C(0x80ff80ff80ff80ff);
    memset(tlut_test_ci4,0,sizeof tlut_test_ci4);memset(tlut_test_ci8,0,sizeof tlut_test_ci8);
    gSegments[9]=(uintptr_t)tlut_test_palette;gSegments[10]=(uintptr_t)tlut_test_ci4;gSegments[11]=(uintptr_t)tlut_test_ci8;
    gfx_start_frame();gfx_run(tlut_modes);gfx_end_frame();check_tlut_modes();
    require(gfx_rgds_record_frame(tlut_modes),"record CI TLUT type switches");
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw CI TLUT replay");check_tlut_modes();
        require(rgds_platform_present_pose(),"present CI TLUT replay");
    }
    puts("PASS: real GBI CI4/CI8 RGBA16/IA16 mode and cache identity, direct and all three poses");
}



/* Deterministic collision of the donor's FNV32 palette prefilter,
 * including the final |1. The first entries are distinct opaque
 * RGBA5551 colors. The same collision extends to 256 entries with
 * zeros appended. Load a nonzero CI4 bank, overwrite that bank
 * while keeping the exact same texel address, then restore A.
 * Repeat with CI8 and the full palette. */
static uint64_t collision_pal[2][64],collision_ci4[2],collision_ci8[2];
static const uint16_t collision_colors[2][3]={{44263,17581,28475},{32195,25855,44157}};
#define COLLISION_RECT(x) gsSPTextureRectangle((x)<<2,60<<2,((x)+8)<<2,62<<2,0,0,0,1<<10,1<<10)
static Gfx palette_collisions[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE|G_TT_RGBA16,TLUT_RM),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPLoadTLUT_pal16(7,0x09000000),
    gsDPLoadTextureBlock_4b(0x0b000000,G_IM_FMT_CI,16,2,7,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    COLLISION_RECT(16),
    gsDPLoadTLUT_pal16(7,0x0a000000),COLLISION_RECT(32),
    gsDPLoadTLUT_pal16(7,0x09000000),COLLISION_RECT(48),
    gsDPLoadTLUT_pal256(0x09000000),
    gsDPLoadTextureBlock(0x0c000000,G_IM_FMT_CI,G_IM_SIZ_8b,8,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    COLLISION_RECT(64),
    gsDPLoadTLUT_pal256(0x0a000000),COLLISION_RECT(80),
    gsDPLoadTLUT_pal256(0x09000000),COLLISION_RECT(96),
    gsSPEndDisplayList()
};
/* FID-05: match the production CI decoder's standard 5->8 bit replication
 * oracle (port/rgds_texture_key.h) instead of a separate rounding formula. */
static unsigned expand_collision5(unsigned v){return (v<<3)|(v>>2);}
static void check_palette_collisions(void){
    for(unsigned k=0;k<6;k++){
        uint16_t c=collision_colors[k%3==1][0];
        int r=expand_collision5(c>>11),g=expand_collision5((c>>6)&31),b=expand_collision5((c>>1)&31);
        for(int y=0;y<2;y++)for(int x=0;x<8;x++)
            pixel(16+16*k+x,239-(60+y),r,g,b);
    }
}
static void test_palette_collisions(void){
    memset(collision_pal,0,sizeof collision_pal);
    for(unsigned k=0;k<2;k++){
        uint8_t *p=(uint8_t*)collision_pal[k];
        for(unsigned i=0;i<3;i++){
            uint16_t c=collision_colors[k][i];
            p[(2*i)^7]=c>>8;p[(2*i+1)^7]=c;
        }
        uint32_t h=2166136261u;
        for(unsigned i=0;i<256;i++){
            h=(h^(i<3?collision_colors[k][i]:0))*16777619u;
            if(i==15)require((h|1u)==0x688d317bu,"real CI4 FNV32 collision");
        }
        require((h|1u)==0xf562a6fbu,"real CI8 FNV32 collision");
    }
    memset(collision_ci4,0,sizeof collision_ci4);memset(collision_ci8,0,sizeof collision_ci8);
    gSegments[9]=(uintptr_t)collision_pal[0];gSegments[10]=(uintptr_t)collision_pal[1];
    gSegments[11]=(uintptr_t)collision_ci4;gSegments[12]=(uintptr_t)collision_ci8;
    gfx_start_frame();gfx_run(palette_collisions);gfx_end_frame();
    check_palette_collisions();
    require(gfx_rgds_record_frame(palette_collisions),"record colliding CI4/CI8 palettes");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw colliding palette replay");
        check_palette_collisions();
        require(rgds_platform_present_pose(),"present colliding palette replay");
    }
    puts("PASS: exact CI4 bank 7 and CI8 palette identity despite FNV32 collisions, direct and replay");
}


/* Palette memory is ordinary TMEM. A TLUT write must be visible to
 * a non-CI tile, and an ordinary write to the first lane must change
 * CI decoding without reloading the index texture. Restore the palette
 * and verify replay retains all three generations. */
static uint64_t alias_pal[4],alias_ci[2],alias_word[1];
#define ALIAS_CI_DRAW(x) \
    gsDPSetTile(G_IM_FMT_CI,G_IM_SIZ_4b,1,0,0,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPSetTileSize(0,0,0,15<<2,1<<2), \
    COLLISION_RECT(x)
static Gfx tlut_alias[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TF_POINT|G_CD_DISABLE|G_TT_RGBA16,TLUT_RM),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPLoadTLUT_pal16(0,0x09000000),
    gsDPLoadTextureBlock_4b(0x0a000000,G_IM_FMT_CI,16,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    ALIAS_CI_DRAW(16),
    OVERLAP_DRAW(256,1,16),
    OVERLAP_LOAD(0x0b000000,256,1,0),
    ALIAS_CI_DRAW(32),
    OVERLAP_DRAW(256,1,32),
    gsDPLoadTLUT_pal16(0,0x09000000),
    ALIAS_CI_DRAW(48),
    OVERLAP_DRAW(256,1,48),
    gsSPEndDisplayList()
};
static void check_tlut_alias(void){
    for(int x=0;x<8;x++){
        pixel(16+x,179,255,0,0);pixel(32+x,179,0,255,0);pixel(48+x,179,255,0,0);
        int red=(x&1)?1:248;
        int green=(x&1)?193:7;
        pixel(16+x,159,red,red,red);pixel(32+x,159,green,green,green);
        pixel(48+x,159,red,red,red);
    }
}
static void test_tlut_alias(void){
    memset(alias_pal,0,sizeof alias_pal);memset(alias_ci,0,sizeof alias_ci);
    ((uint8_t*)alias_pal)[0^7]=0xf8;((uint8_t*)alias_pal)[1^7]=1;
    for(unsigned i=0;i<8;i++)((uint8_t*)alias_word)[i^7]=(i&1)?0xc1:7;
    gSegments[9]=(uintptr_t)alias_pal;gSegments[10]=(uintptr_t)alias_ci;gSegments[11]=(uintptr_t)alias_word;
    gfx_start_frame();gfx_run(tlut_alias);gfx_end_frame();check_tlut_alias();
    require(gfx_rgds_record_frame(tlut_alias),"record TLUT/TMEM alias");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw TLUT/TMEM alias replay");check_tlut_alias();
        require(rgds_platform_present_pose(),"present TLUT/TMEM alias replay");
    }
    puts("PASS: TLUT physical word replication, upper TMEM writes invalidate CI palette, restore and immutable replay");
}


/* Real G_SETCOMBINE: the first cycle produces -64, the second uses
 * that value as B. The old per-cycle clamp produces 64 rather than
 * 96. No textures, dither or blending obscure the arithmetic. */
static Gfx cc9_negative[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_2CYCLE|G_CD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetPrimColor(0,0,128,128,128,255),
    gsDPSetEnvColor(128,128,128,255),
    gsDPSetCombineLERP(0,PRIMITIVE,ENVIRONMENT,0,0,0,0,1,
                      PRIMITIVE,COMBINED,ENVIRONMENT,0,0,0,0,1),
    gsDPFillRectangle(8,16,32,32),
    gsSPEndDisplayList()
};
static void test_cc9_negative(void){
    int expected=RGDS_P195_CC9_ENABLED?96:64;
    gfx_start_frame();gfx_run(cc9_negative);gfx_end_frame();
    pixel(16,215,expected,expected,expected);
    require(gfx_rgds_record_frame(cc9_negative),"record signed combiner");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw signed combiner replay");
        pixel(16,215,expected,expected,expected);
        require(rgds_platform_present_pose(),"present signed combiner replay");
    }
    puts("PASS: real GBI signed intermediate color in second cycle, direct and three replay poses");
}


/* The first combiner cycle provides texture alpha and the second uses
 * a constant, deliberately opposite. Toggle threshold off/on with the
 * same mux: the shader-key cache must reintroduce the texture read. */
static uint64_t cycle0_ia[2];
#define C0_RECT(x) gsSPTextureRectangle((x)<<2,16<<2,((x)+8)<<2,18<<2,0,0,0,1<<10,1<<10)
#define C0_H (G_CYC_2CYCLE|G_AD_DISABLE|G_CD_DISABLE|G_TF_POINT|G_TP_NONE)
#define C0_L (G_RM_OPA_SURF|G_RM_OPA_SURF2)
static Gfx cycle0_threshold[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(C0_H,C0_L),
    gsDPSetCombineLERP(0,0,0,PRIMITIVE,0,0,0,TEXEL0,0,0,0,PRIMITIVE,0,0,0,ENVIRONMENT),
    gsDPSetPrimColor(0,0,255,0,0,255),
    gsDPSetEnvColor(0,0,0,0),
    gsDPLoadTextureBlock(0x09000000,G_IM_FMT_IA,G_IM_SIZ_8b,8,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    gsDPSetBlendColor(0,0,0,128),
    C0_RECT(8),gsDPSetAlphaCompare(G_AC_THRESHOLD),C0_RECT(24),
    gsDPSetEnvColor(0,0,0,255),C0_RECT(40),
    gsDPSetAlphaCompare(G_AC_NONE),C0_RECT(56),
    gsDPSetAlphaCompare(G_AC_THRESHOLD),C0_RECT(72),
    gsSPEndDisplayList()
};
static void check_cycle0_threshold(void){
    for(int i=0;i<5;i++){
        int left=RGDS_P195_CC9_ENABLED?(i==0||i==3):(i==0||i>=2);
        int right=RGDS_P195_CC9_ENABLED?1:(i==0||i>=2);
        pixel(8+16*i+1,223,left?255:0,0,0);
        pixel(8+16*i+6,223,right?255:0,0,0);
    }
}
static void test_cycle0_threshold(void){
    for(unsigned i=0;i<16;i++)((uint8_t*)cycle0_ia)[i^7]=(i%8<4)?0xf0:0xff;
    gSegments[9]=(uintptr_t)cycle0_ia;
    gfx_start_frame();gfx_run(cycle0_threshold);gfx_end_frame();check_cycle0_threshold();
    require(gfx_rgds_record_frame(cycle0_threshold),"record first-cycle alpha test");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw first-cycle alpha test");check_cycle0_threshold();
        require(rgds_platform_present_pose(),"present first-cycle alpha test");
    }
    puts("PASS: real GBI two-cycle threshold uses live cycle-0 texture alpha; state/key switches and all poses");
}


/* A first-cycle primitive threshold can reject before a live color
 * texture is sampled. Actual F3DEX2 commands and synthetic IA8, not
 * an assertion about how frequently the scene uses this material. */
static Gfx deferred_alpha_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(C0_H,C0_L|G_AC_THRESHOLD),
    gsDPSetCombineLERP(0,0,0,TEXEL0,0,0,0,PRIMITIVE,0,0,0,COMBINED,0,0,0,ENVIRONMENT),
    gsDPSetEnvColor(0,0,0,255),
    gsDPLoadTextureBlock(0x09000000,G_IM_FMT_IA,G_IM_SIZ_8b,8,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    gsDPSetBlendColor(0,0,0,128),
    gsDPSetPrimColor(0,0,255,255,255,127),C0_RECT(8),
    gsDPSetPrimColor(0,0,255,255,255,128),C0_RECT(24),
    gsSPEndDisplayList()
};
static void check_deferred_alpha(void){
    pixel(9,223,0,0,0);pixel(14,223,0,0,0);
    pixel(25,223,255,255,255);pixel(30,223,255,255,255);
}
static void save_deferred_alpha(unsigned pose){
    const char *dir=getenv("RGDS_VISUAL_REPORT_DIR");if(!dir)return;
    static uint8_t rgba[320*240*4];
    require(rgds_gles_debug_capture_top(rgba,sizeof rgba),"capture entire deferred-alpha canonical RGBA");
    Port3ds_RequestDepth();int dw=0,dh=0;
    const uint32_t *z=Port3ds_GetDepth(&dw,&dh);
    require(z&&dw==320&&dh==240,"capture entire deferred-alpha canonical D24");
    char path[512];
    int n=snprintf(path,sizeof path,"%s/p235-alpha-%u.rgba",dir,pose);
    require(n>0&&n<(int)sizeof path,"RGBA path");
    FILE *fp=fopen(path,"wb");require(fp!=NULL,"RGBA open");
    require(fwrite(rgba,1,sizeof rgba,fp)==sizeof rgba&&fclose(fp)==0,"RGBA write");
    n=snprintf(path,sizeof path,"%s/p235-alpha-%u.d24",dir,pose);
    require(n>0&&n<(int)sizeof path,"D24 path");
    fp=fopen(path,"wb");require(fp!=NULL,"D24 open");
    require(fwrite(z,sizeof *z,320*240,fp)==320*240&&fclose(fp)==0,"D24 write");
}
static void test_deferred_alpha(void){
    for(unsigned i=0;i<16;i++)((uint8_t*)cycle0_ia)[i^7]=(i%8<4)?0xf0:0xff;
    gSegments[9]=(uintptr_t)cycle0_ia;
    gfx_start_frame();gfx_run(deferred_alpha_dl);gfx_end_frame();check_deferred_alpha();save_deferred_alpha(0);
    require(gfx_rgds_record_frame(deferred_alpha_dl),"record later-only color sample");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw later-only color sample");check_deferred_alpha();
        if(pose==3)save_deferred_alpha(pose);
        require(rgds_platform_present_pose(),"present later-only color sample");
    }
    puts("PASS: actual GBI first-cycle primitive threshold, later-only texture, exact acceptance at 128, all poses");
}


/* A real G_TRI1 with unequal clip W and a texture ramp. Toggle
 * G_TP_NONE/PERSP across disjoint scissor halves of the same triangle.
 * The top apex carries S=8 and W=4; the bottom has S=0 and W=1.
 * Pixel centers near screen center distinguish S~4 from S~1.6. */
static struct MatrixFixture affine_geo;
static uint64_t affine_tex[2];
static Gfx affine_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_AD_DISABLE|G_CD_DISABLE|G_TF_POINT|G_TP_NONE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsSPTexture(0xffff,0xffff,0,0,G_ON),
    gsDPLoadTextureBlock(0x09000000,G_IM_FMT_I,G_IM_SIZ_8b,8,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    gsSPViewport(SEG6(viewport)),
    gsSPMatrix(SEG6(projection),G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPMatrix(SEG6(model),G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPVertex(SEG6(vertices),3,0),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,160,240),gsSP1Triangle(0,1,2,0),
    gsDPSetTexturePersp(G_TP_PERSP),
    gsDPSetScissor(G_SC_NON_INTERLACE,160,0,320,240),gsSP1Triangle(0,1,2,0),
    gsSPEndDisplayList()
};
static void test_affine_geometry(void){
    memset(&affine_geo,0,sizeof affine_geo);
    float proj[4][4]={{.125f,0,0,0},{0,.125f,0,0},{0,0,0,1},{0,0,0,1}};
    float model[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    guMtxF2L(proj,&affine_geo.projection);guMtxF2L(model,&affine_geo.model);
    affine_geo.viewport.vp.vscale[0]=640;affine_geo.viewport.vp.vscale[1]=480;
    affine_geo.viewport.vp.vtrans[0]=640;affine_geo.viewport.vp.vtrans[1]=480;
    const short xyz[3][3]={{-6,-6,0},{6,-6,0},{0,24,3}};
    for(int i=0;i<3;i++){
        for(int j=0;j<3;j++)affine_geo.vertices[i].v.ob[j]=xyz[i][j];
        affine_geo.vertices[i].v.tc[0]=i==2?8*32:0;
        memset(affine_geo.vertices[i].v.cn,255,4);
    }
    for(unsigned i=0;i<16;i++)((uint8_t*)affine_tex)[i^7]=(i%8<3)?20:220;
    uintptr_t prev=gSegments[6];
    gSegments[6]=(uintptr_t)&affine_geo;gSegments[9]=(uintptr_t)affine_tex;
    gfx_start_frame();gfx_run(affine_dl);gfx_end_frame();
    pixel(140,120,220,220,220);pixel(180,120,20,20,20);
    require(gfx_rgds_record_frame(affine_dl),"record affine textured triangle");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw affine textured triangle");
        pixel(140,120,220,220,220);pixel(180,120,20,20,20);
        require(rgds_platform_present_pose(),"present affine textured triangle");
    }
    gSegments[6]=prev;
    puts("PASS: actual donor G_TP_NONE/PERSP on unequal-W geometry, state switch, immediate and replay");
}


/* Forced complementary blend, no AA or coverage flags, no alpha
 * dither. A=7 -> 0/32; A=15 -> 1/32. RGB8 avoids RGB555 ambiguity. */
#define B5_RECT(x) gsDPFillRectangle((x),40,(x)+8,48)
#define B5_H (G_CYC_1CYCLE|G_AD_DISABLE|G_CD_DISABLE)
static Gfx forced_blend5[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(B5_H,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,0,0,255,255),gsDPFillRectangle(8,40,48,48),
    gsDPSetOtherMode(B5_H,FORCE_BL|IM_RD|GBL_c1(G_BL_CLR_IN,G_BL_A_IN,G_BL_CLR_MEM,G_BL_1MA)),
    gsDPSetPrimColor(0,0,255,0,0,7),B5_RECT(8),
    gsDPSetPrimColor(0,0,255,0,0,15),B5_RECT(24),
    gsDPSetPrimColor(0,0,255,0,0,255),B5_RECT(40),
    gsSPEndDisplayList()
};
static void check_forced_blend5(void){
    pixel(10,195,0,0,255);pixel(26,195,8,0,247);pixel(42,195,255,0,0);
}
static void test_forced_blend5(void){
    gfx_start_frame();gfx_run(forced_blend5);gfx_end_frame();check_forced_blend5();
    require(gfx_rgds_record_frame(forced_blend5),"record forced RDP blend weights");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw forced RDP blend weights");check_forced_blend5();
        require(rgds_platform_present_pose(),"present forced RDP blend weights");
    }
    puts("PASS: real GBI forced blender five-bit weights and full input-alpha bypass, all poses");
}


/* Real GBI filter switch at half-texel origin. 1:1 rectangles still
 * require filtering at fractional coordinates. */
static uint64_t midtex[2];
#define MID_RECT(x) gsSPTextureRectangle((x)<<2,16<<2,((x)+1)<<2,17<<2,0,16,16,1<<10,1<<10)
static Gfx midtex_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TC_FILT|G_TF_AVERAGE|G_CD_DISABLE|G_AD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPLoadTextureBlock(0x09000000,G_IM_FMT_I,G_IM_SIZ_8b,8,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    MID_RECT(8),gsDPSetTextureFilter(G_TF_BILERP),MID_RECT(24),
    gsDPSetTextureFilter(G_TF_AVERAGE),MID_RECT(40),
    gsSPEndDisplayList()
};
/* A zero-level clamp LOD uses fraction 255, independent of W.
 * This tests LOD_FRACTION, not PRIM_LOD_FRAC. */
static Gfx lod0_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_TL_TILE|G_TD_CLAMP|G_CD_DISABLE|G_AD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetPrimColor(0,0,128,64,32,255),
    gsDPSetCombineLERP(PRIMITIVE,0,LOD_FRACTION,0,0,0,0,1,PRIMITIVE,0,LOD_FRACTION,0,0,0,0,1),
    gsSPTexture(0xffff,0xffff,0,0,G_ON),
    gsDPFillRectangle(8,32,24,48),gsSPEndDisplayList()
};
static void test_midtex_lod0(void){
    memset(midtex,0,sizeof midtex);
    ((uint8_t*)midtex)[9^7]=240;gSegments[9]=(uintptr_t)midtex;
    Gfx *lists[]={midtex_dl,lod0_dl};
    for(unsigned l=0;l<2;l++){
        gfx_start_frame();gfx_run(lists[l]);gfx_end_frame();
        if(l==0){
            /* The host samples the pixel center, hence S/T = 1.0 at
             * a half origin plus half step; use constant derivatives
             * below for the actual exact midpoint oracle. */
            pixel(8,223,240,240,240);pixel(24,223,240,240,240);pixel(40,223,240,240,240);
        }else pixel(12,199,128,64,32);
        require(gfx_rgds_record_frame(lists[l]),"record mid-texel or LOD0");
        for(unsigned pose=1;pose<=3;pose++){
            require(rgds_platform_draw_pose(pose),"draw mid-texel or LOD0");
            if(l==0){pixel(8,223,240,240,240);pixel(24,223,240,240,240);pixel(40,223,240,240,240);}
            else pixel(12,199,128,64,32);
            require(rgds_platform_present_pose(),"present mid-texel or LOD0");
        }
    }
    /* Exact midpoint and filter switches with zero texture derivatives;
     * the 1:1 path above exercises the fractional-origin guard. */
    Gfx constant_dl[sizeof midtex_dl/sizeof midtex_dl[0]];
    memcpy(constant_dl,midtex_dl,sizeof midtex_dl);
    for(unsigned i=0;i<sizeof constant_dl/sizeof constant_dl[0];i++)
        if((uint8_t)(constant_dl[i].words.w0>>24)==(uint8_t)G_TEXRECT)constant_dl[i+2].words.w1=0;
    gfx_start_frame();gfx_run(constant_dl);gfx_end_frame();
    pixel(8,223,60,60,60);pixel(24,223,0,0,0);pixel(40,223,60,60,60);
    require(gfx_rgds_record_frame(constant_dl),"record exact center filter switch");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw exact center filter switch");
        pixel(8,223,60,60,60);pixel(24,223,0,0,0);pixel(40,223,60,60,60);
        require(rgds_platform_present_pose(),"present exact center filter switch");
    }
    puts("PASS: real GBI average/bilerp midpoint switch, fractional 1:1 rectangle and zero-level clamp LOD fraction, all poses");
}


/* Actual GBI alpha-dither pattern changes, unchanged primitive alpha.
 * Threshold 128 and alpha 125: only ordered coefficient >=3 passes. */
#define AD_H (G_CYC_1CYCLE|G_CD_MAGICSQ)
#define AD_L (G_RM_OPA_SURF|G_RM_OPA_SURF2|G_AC_THRESHOLD)
static Gfx ordered_alpha[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(AD_H|G_AD_PATTERN,AD_L),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,255,0,0,125),gsDPSetBlendColor(0,0,0,128),
    gsDPFillRectangle(8,16,16,24),
    gsDPSetAlphaDither(G_AD_NOTPATTERN),gsDPFillRectangle(24,16,32,24),
    gsDPSetColorDither(G_CD_BAYER),gsDPSetAlphaDither(G_AD_PATTERN),gsDPFillRectangle(40,16,48,24),
    gsDPSetAlphaDither(G_AD_DISABLE),gsDPFillRectangle(56,16,64,24),
    gsSPEndDisplayList()
};
static void check_ordered_alpha(void){
    const unsigned magic[]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    const unsigned bayer[]={0,4,1,5,4,0,5,1,3,7,2,6,7,3,6,2};
    for(int y=0;y<4;y++)for(int x=0;x<4;x++){
        unsigned a=magic[4*y+x],b=bayer[4*y+x];
        pixel(8+x,223-y,a>=3?255:0,0,0);
        pixel(24+x,223-y,7-a>=3?255:0,0,0);
        pixel(40+x,223-y,b>=3?255:0,0,0);
        pixel(56+x,223-y,0,0,0);
    }
}
static void test_ordered_alpha(void){
    gfx_start_frame();gfx_run(ordered_alpha);gfx_end_frame();check_ordered_alpha();
    require(gfx_rgds_record_frame(ordered_alpha),"record ordered alpha coefficients");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw ordered alpha coefficients");check_ordered_alpha();
        require(rgds_platform_present_pose(),"present ordered alpha coefficients");
    }
    puts("PASS: real GBI alpha dither pattern/inverse/matrix/disable before compare, all poses");
}


/* BgMizuWater_Draw scrolls two independent 32x32 tiles and supplies
 * prim alpha 102/env alpha 128. Reproduce that command/state pattern
 * on generated I8 textures with known channels, no game asset data.
 * This isolates scrolling, texture dependencies, ordered dither and
 * translucent blend; it is not a screenshot of the Water Temple. */
static uint64_t water0[128],water1[128];
#define WATER_SCROLL(a,b,c,d) \
    gsDPSetTileSize(0,a,b,(a)+124,(b)+124), \
    gsDPSetTileSize(1,c,d,(c)+124,(d)+124)
#define WATER_RECT(x) gsSPTextureRectangle((x)<<2,32<<2,((x)+32)<<2,64<<2,0,0,0,1<<10,1<<10)
static Gfx water_scroll_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_AD_DISABLE|G_CD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,0,0,255,255),gsDPFillRectangle(0,0,320,240),
    gsDPSetOtherMode(G_CYC_2CYCLE|G_AD_NOTPATTERN|G_CD_MAGICSQ|G_TC_FILT|G_TF_POINT|G_TP_NONE,
        G_AC_NONE|G_RM_PASS|G_RM_CLD_SURF2),
    gsDPSetPrimColor(0,0,255,255,255,102),gsDPSetEnvColor(255,255,255,128),
    gsDPSetCombineLERP(TEXEL1,TEXEL0,ENV_ALPHA,TEXEL0,0,0,0,PRIMITIVE,0,0,0,COMBINED,0,0,0,COMBINED),
    gsDPLoadTextureBlock(0x09000000,G_IM_FMT_I,G_IM_SIZ_8b,32,32,0,G_TX_WRAP,G_TX_WRAP,5,5,0,0),
    gsDPLoadMultiBlock(0x0a000000,0x100,1,G_IM_FMT_I,G_IM_SIZ_8b,32,32,0,G_TX_WRAP,G_TX_WRAP,5,5,0,0),
    WATER_SCROLL(0,0,0,0),WATER_RECT(16),
    WATER_SCROLL(2044,4,0,2044),WATER_RECT(64),
    WATER_SCROLL(4,2044,2044,4),WATER_RECT(112),
    WATER_SCROLL(0,0,0,0),WATER_RECT(160),
    gsSPEndDisplayList()
};
static void check_water_scroll(void){
    static const unsigned magic[]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    const int offx[]={0,-1,1,0},offy[]={0,-1,1,0};
    for(int k=0;k<4;k++)for(int y=0;y<32;y++)for(int x=0;x<32;x++){
        int xx=16+48*k+x,yy=32+y;
        int v0=24+4*((x-offx[k])&31),v1=64+4*((y-offy[k])&31);
        int v=(v0+v1)/2;
        int a=102+7-magic[(yy&3)*4+(xx&3)];
        int w=a>>3;
        pixel(xx,239-yy,v*w>>5,v*w>>5,(v*w+255*(32-w))>>5);
    }
}
static void test_water_scroll(void){
    for(unsigned y=0;y<32;y++)for(unsigned x=0;x<32;x++){
        ((uint8_t*)water0)[(y*32+x)^7]=(uint8_t)(24+4*x);
        ((uint8_t*)water1)[(y*32+x)^7]=(uint8_t)(64+4*y);
    }
    gSegments[9]=(uintptr_t)water0;gSegments[10]=(uintptr_t)water1;
    gfx_start_frame();gfx_run(water_scroll_dl);gfx_end_frame();check_water_scroll();
    require(gfx_rgds_record_frame(water_scroll_dl),"record water-like two tile scroll");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw water-like two tile scroll");check_water_scroll();
        require(rgds_platform_present_pose(),"present water-like two tile scroll");
    }
    puts("PASS: water-like two 32x32 independently scrolling tiles, wrap, CC9, ordered alpha and RDP5 source-over, all poses");
}


/* P1.10.2: public SETUPDL_20 state with generated I4 data, not the
 * ROM-generated gKokiriDustMoteMaterialDL. Rectangles isolate the alpha
 * pipeline (depth ordering is tested separately). Both thresholds are
 * explicit and every row covers the full 4x4 inverted magic pattern. */
static uint64_t mote_i4[4][2];
static const unsigned mote_nibbles[]={0,1,8,15};
static const unsigned mote_alphas[]={0,8,20,40,80,140,220,255};
static Gfx mote_alpha_dl[512];
static void check_mote_alpha(void){
    static const unsigned magic[]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    for(unsigned k=0;k<2;k++)for(unsigned i=0;i<4;i++)for(unsigned j=0;j<8;j++){
        unsigned t=mote_nibbles[i]*17,ref=k?128:8;
        for(unsigned dy=2;dy<6;dy++)for(unsigned dx=2;dx<6;dx++){
            unsigned x=16+16*j+dx,y=16+16*(i+4*k)+dy;
            unsigned a=(t*mote_alphas[j]+128)/256+7-magic[(y&3)*4+(x&3)];
            if(a>255)a=255;
            unsigned w=a<ref?0:a==255?32:a/8;
            unsigned r=(t*255+128)/256,b=(t*155+128)/256;
            pixel(x,239-y,(r*w+16)/32,(r*w+16)/32,(b*w+16)/32);
        }
    }
}
static void test_mote_alpha_setup20(void){
    Gfx *q=mote_alpha_dl;
    uintptr_t saved=gSegments[9];
    for(unsigned i=0;i<4;i++)
        for(unsigned row=0;row<2;row++)
            mote_i4[i][row]=UINT64_C(0x1111111111111111)*mote_nibbles[i];
    gSegments[9]=(uintptr_t)mote_i4;
    gDPSetColorImage(q++,G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000);
    gDPSetScissor(q++,G_SC_NON_INTERLACE,0,0,320,240);
    gDPPipeSync(q++);
    gSPTexture(q++,0xffff,0xffff,0,G_TX_RENDERTILE,G_ON);
    gDPSetCombineMode(q++,G_CC_MODULATEIA_PRIM,G_CC_MODULATEIA_PRIM);
    gDPSetOtherMode(q++,G_AD_NOTPATTERN|G_CD_MAGICSQ|G_CK_NONE|G_TC_FILT|G_TF_BILERP|G_TT_NONE|G_TL_TILE|
        G_TD_CLAMP|G_TP_PERSP|G_CYC_1CYCLE|G_PM_NPRIMITIVE,
        G_AC_THRESHOLD|G_ZS_PIXEL|G_RM_ZB_CLD_SURF|G_RM_ZB_CLD_SURF2);
    gSPLoadGeometryMode(q++,G_ZBUFFER|G_SHADE|G_SHADING_SMOOTH);
    for(unsigned k=0;k<2;k++){
        gDPSetBlendColor(q++,0,0,0,k?128:8);
        for(unsigned i=0;i<4;i++){
            gDPLoadTextureBlock_4b(q++,0x09000000u+i*16,G_IM_FMT_I,16,2,0,
                G_TX_CLAMP,G_TX_CLAMP,0,0,0,0);
            for(unsigned j=0;j<8;j++){
                unsigned x=16+16*j,y=16+16*(i+4*k);
                gDPSetPrimColor(q++,0,0,255,255,155,mote_alphas[j]);
                gSPTextureRectangle(q++,x<<2,y<<2,(x+8)<<2,(y+8)<<2,0,0,0,64,64);
            }
        }
    }
    gSPEndDisplayList(q++);
    require(q<=mote_alpha_dl+sizeof mote_alpha_dl/sizeof *mote_alpha_dl,"mote alpha fixture list capacity");
    gfx_start_frame();gfx_run(mote_alpha_dl);gfx_end_frame();check_mote_alpha();
    require(gfx_rgds_record_frame(mote_alpha_dl),"record SETUPDL_20 synthetic I4");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw SETUPDL_20 synthetic I4");check_mote_alpha();
        require(rgds_platform_present_pose(),"present SETUPDL_20 synthetic I4");
    }
    gSegments[9]=saved;
    puts("PASS: public SETUPDL_20 synthetic I4, CC9, inverse alpha pattern, threshold and CLD forced blend, three poses");
}

/* P1.9.5.9 mixed-state atlas. One real GBI walk starts with the
 * water-like two-cycle display list, then switches alpha dither,
 * signed combiner, forced blender, TLUT aliases, COPY and Z state
 * without clearing between regions. The independent expected image
 * is computed from the generated inputs, not a saved renderer image.
 * All coordinates in this oracle are top-down N64 pixels. */
#define ATLAS_CI(x) \
    gsDPSetTile(G_IM_FMT_CI,G_IM_SIZ_4b,1,0,0,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0), \
    gsDPSetTileSize(0,0,0,15<<2,1<<2), \
    gsSPTextureRectangle((x)<<2,160<<2,((x)+32)<<2,176<<2,0,0,0,1<<10,1<<10)
#define ATLAS_SOLID (G_CYC_1CYCLE|G_AD_DISABLE|G_CD_DISABLE|G_TC_FILT|G_TF_POINT|G_TP_NONE)
static Gfx atlas_tail[]={
    gsDPSetOtherMode(AD_H|G_AD_PATTERN,AD_L),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,255,0,0,125),gsDPSetBlendColor(0,0,0,128),
    gsDPFillRectangle(16,80,80,96),
    gsDPSetAlphaDither(G_AD_NOTPATTERN),gsDPFillRectangle(96,80,160,96),
    gsDPSetColorDither(G_CD_BAYER),gsDPSetAlphaDither(G_AD_PATTERN),gsDPFillRectangle(176,80,240,96),
    gsDPSetOtherMode(G_CYC_2CYCLE|G_CD_DISABLE|G_AD_DISABLE,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetPrimColor(0,0,128,128,128,255),gsDPSetEnvColor(128,128,128,255),
    gsDPSetCombineLERP(0,PRIMITIVE,ENVIRONMENT,0,0,0,0,1,
                      PRIMITIVE,COMBINED,ENVIRONMENT,0,0,0,0,1),
    gsDPFillRectangle(16,112,80,128),
    gsDPSetOtherMode(ATLAS_SOLID,FORCE_BL|IM_RD|GBL_c1(G_BL_CLR_IN,G_BL_A_IN,G_BL_CLR_MEM,G_BL_1MA)),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,255,0,0,15),gsDPFillRectangle(96,112,160,128),
    gsDPSetOtherMode(ATLAS_SOLID|G_TT_RGBA16,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPLoadTLUT_pal16(0,0x0c000000),
    gsDPLoadTextureBlock_4b(0x0d000000,G_IM_FMT_CI,16,2,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0),
    ATLAS_CI(16),OVERLAP_LOAD(0x0e000000,256,1,0),ATLAS_CI(96),
    gsDPLoadTLUT_pal16(0,0x0c000000),ATLAS_CI(176),
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetOtherMode(G_CYC_COPY|G_AD_DISABLE|G_CD_DISABLE|G_TF_POINT|G_TP_NONE,G_RM_NOOP|G_RM_NOOP2|G_AC_THRESHOLD),
    gsDPSetBlendColor(0,0,0,255),
    gsDPLoadTextureBlock(0x0b000000,G_IM_FMT_RGBA,G_IM_SIZ_16b,8,1,0,G_TX_WRAP,G_TX_CLAMP,3,0,0,0),
    gsSPTextureRectangle(176<<2,112<<2,239<<2,127<<2,0,0,0,4<<10,1<<10),
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetOtherMode(ATLAS_SOLID,G_ZS_PRIM|Z_UPD|G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetPrimDepth(0x2000,0),gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,0,255,0,255),gsDPFillRectangle(16,192,80,224),
    gsDPSetOtherMode(ATLAS_SOLID,G_ZS_PRIM|Z_CMP|G_RM_ZB_OPA_DECAL|G_RM_ZB_OPA_DECAL2),
    gsDPSetPrimColor(0,0,255,255,0,255),
    gsDPFillRectangle(32,192,96,224),
    gsDPSetPrimColor(0,0,255,0,0,255),
    gsDPSetPrimDepth(0x1000,0),gsDPFillRectangle(16,192,32,224),
    gsDPSetPrimDepth(0x3000,0),gsDPFillRectangle(48,192,64,224),
    gsDPSetOtherMode(ATLAS_SOLID,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetScissor(G_SC_NON_INTERLACE,104,192,136,224),
    gsDPSetPrimColor(0,0,255,0,255,255),gsDPFillRectangle(96,184,144,232),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPEndDisplayList()
};
static int atlas_inside(int x,int y,int x0,int y0,int x1,int y1){return x>=x0&&x<x1&&y>=y0&&y<y1;}
static void atlas_oracle(int x,int y,uint8_t out[3]){
    const unsigned magic[]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    const unsigned bayer[]={0,4,1,5,4,0,5,1,3,7,2,6,7,3,6,2};
    const int ox[]={0,-1,1,0},oy[]={0,-1,1,0};
    unsigned a=magic[(y&3)*4+(x&3)],b=bayer[(y&3)*4+(x&3)];
    out[0]=out[1]=0;out[2]=255;
    for(int k=0;k<4;k++)if(atlas_inside(x,y,16+48*k,32,48+48*k,64)){
        int v0=24+4*((x-16-48*k-ox[k])&31),v1=64+4*((y-32-oy[k])&31);
        int v=(v0+v1)/2,w=(102+7-a)>>3;
        out[0]=out[1]=v*w>>5;out[2]=(v*w+255*(32-w))>>5;
    }
    if((atlas_inside(x,y,16,80,80,96)&&a>=3)||
       (atlas_inside(x,y,96,80,160,96)&&7-a>=3)||
       (atlas_inside(x,y,176,80,240,96)&&b>=3)||
       (atlas_inside(x,y,176,112,240,128)&&(x&1))){
        out[0]=255;out[1]=out[2]=0;
    }
    if(atlas_inside(x,y,16,112,80,128))out[0]=out[1]=out[2]=96;
    if(atlas_inside(x,y,96,112,160,128)){out[0]=7;out[1]=0;out[2]=247;}
    if(atlas_inside(x,y,16,160,48,176)||atlas_inside(x,y,176,160,208,176)){
        out[0]=255;out[1]=out[2]=0;
    }
    if(atlas_inside(x,y,96,160,128,176)||atlas_inside(x,y,16,192,32,224)){
        out[0]=out[2]=0;out[1]=255;
    }
    if(atlas_inside(x,y,32,192,80,224)){out[0]=out[1]=255;out[2]=0;}
    if(atlas_inside(x,y,104,192,136,224)){out[0]=out[2]=255;out[1]=0;}
}
static void atlas_ppm(const char *name,const uint8_t *rgb,unsigned stride){
    const char *dir=getenv("RGDS_VISUAL_REPORT_DIR");if(!dir)return;
    char path[512];require(snprintf(path,sizeof path,"%s/%s.ppm",dir,name)<(int)sizeof path,"atlas path");
    FILE *f=fopen(path,"wb");require(f!=NULL,"open atlas artifact");
    fprintf(f,"P6\n320 240\n255\n");
    for(int y=239;y>=0;y--)for(int x=0;x<320;x++)
        require(fwrite(rgb+stride*(y*320+x),1,3,f)==3,"write atlas artifact");
    require(fclose(f)==0,"close atlas artifact");
}

static void atlas_composition(int preset,const uint8_t *canonical,int effect){
    enum {W=640,H=960};
    static uint8_t lower[320*240*4],stack[W*H*4];
    for(unsigned y=0;y<240;y++)for(unsigned x=0;x<320;x++){
        uint8_t *p=lower+4*(y*320+x);
        p[0]=(uint8_t)(3*x+y);p[1]=(uint8_t)(5*y+x);p[2]=(uint8_t)(x^y);p[3]=255;
    }
    rgds_gles_set_presentation_filter(effect?1:0,effect?70:0);
    rgds_gles_set_menu_visible(effect);
    require(rgds_gles_bottom(lower)&&rgds_gles_compose(W,H),"compose full atlas and independent lower pattern");
    typedef void (*Read)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
    Read read=(Read)SDL_GL_GetProcAddress("glReadPixels");
    require(read!=NULL,"read actual composed atlas");
    read(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,stack);
    for(int y=0;y<480;y++)for(int x=0;x<W;x++){
        const uint8_t *p=stack+4*(y*W+x);
        const uint8_t *q=lower+4*((239-y/2)*320+x/2);
        require(!memcmp(p,q,3),"all composed lower pixels exactly unchanged");
    }
    if(!effect&&!preset){
        for(int y=0;y<480;y++)for(int x=0;x<W;x++){
            const uint8_t *p=stack+4*((480+y)*W+x);
            const uint8_t *q=canonical+4*((y/2)*320+x/2);
            require(!memcmp(p,q,3),"all composed native upper pixels equal canonical RGB");
        }
    }else if(!effect){
        const int xy[][2]={{280,10},{40,120},{24,168},{104,168},{48,216},{120,210}};
        for(unsigned i=0;i<sizeof xy/sizeof xy[0];i++){
            int x=xy[i][0],y=239-xy[i][1];
            const uint8_t *p=stack+4*((480+2*y+1)*W+2*x+1);
            const uint8_t *q=canonical+4*(y*320+x);
            require(!memcmp(p,q,3),"upper presentation target stable interior samples");
        }
    }else{
        const uint8_t *p=stack+4*((480+2*(239-10)+1)*W+2*280+1);
        require(p[2]<255,"upper-only filter/menu dim actually changed presentation");
    }
    rgds_gles_set_menu_visible(0);
    rgds_gles_set_presentation_filter(0,0);
}

static void test_p195_visual_atlas(void){
    enum {N=320*240};
    static uint8_t direct[N*4],current[N*4],expected[N*3],difference[N*3];
    static uint32_t depth_ref[N];
    const int sizes[4][2]={{320,240},{480,360},{640,480},{1024,768}};
    Gfx dl[sizeof water_scroll_dl/sizeof(Gfx)+sizeof atlas_tail/sizeof(Gfx)-1];
    memcpy(dl,water_scroll_dl,sizeof water_scroll_dl-sizeof(Gfx));
    memcpy(dl+sizeof water_scroll_dl/sizeof(Gfx)-1,atlas_tail,sizeof atlas_tail);
    gSegments[9]=(uintptr_t)water0;gSegments[10]=(uintptr_t)water1;
    gSegments[11]=(uintptr_t)copy_alpha_tex;
    gSegments[12]=(uintptr_t)alias_pal;gSegments[13]=(uintptr_t)alias_ci;gSegments[14]=(uintptr_t)alias_word;
    rgds_gles_select_resolution(0);
    rgds_gles_set_vanishing_paths(0);
    gfx_start_frame();gfx_run(dl);gfx_end_frame();
    require(rgds_gles_debug_capture_top(direct,sizeof direct),"mixed atlas immediate full canonical image");
    unsigned mismatches=0,max_error=0,bands[5][4]={{0}};
    for(int y=0;y<240;y++)for(int x=0;x<320;x++){
        unsigned i=(239-y)*320+x;
        atlas_oracle(x,y,expected+3*i);
        unsigned emax=0;
        for(unsigned c=0;c<3;c++){
            unsigned e=abs((int)direct[4*i+c]-(int)expected[3*i+c]);
            if(e>max_error)max_error=e;
            if(e>emax)emax=e;
            difference[3*i+c]=(uint8_t)(e>31?255:8*e);
        }
        if(emax>3){
            unsigned band=y<80?0:y<112?1:y<160?2:y<192?3:4,col=x/80;
            if(!bands[band][col]++)fprintf(stderr,"atlas oracle band=%u col=%u x=%d y=%d got %u,%u,%u expected %u,%u,%u\n",band,col,x,y,direct[4*i],direct[4*i+1],direct[4*i+2],expected[3*i],expected[3*i+1],expected[3*i+2]);
            mismatches++;
        }
    }
    atlas_ppm("p195-atlas-expected",expected,3);
    atlas_ppm("p195-atlas-immediate",direct,4);
    atlas_ppm("p195-atlas-difference-x8",difference,3);
    printf("P195_ATLAS {\"pixels\":%u,\"oracle_mismatches_over_3\":%u,\"max_channel_error\":%u}\n",N,mismatches,max_error);
    for(unsigned b=0;b<5;b++)fprintf(stderr,"[atlas bands] %u: %u %u %u %u\n",b,bands[b][0],bands[b][1],bands[b][2],bands[b][3]);
    require(!mismatches,"full mixed-state atlas independent RGB oracle");
    Port3ds_RequestDepth();
    const uint32_t *z=Port3ds_GetDepth(NULL,NULL);
    require(z!=NULL,"mixed atlas immediate depth");
    memcpy(depth_ref,z,sizeof depth_ref);
    for(int y=0;y<240;y++)for(int x=0;x<320;x++){
        uint32_t z=depth_ref[(239-y)*320+x];
        int inside=atlas_inside(x,y,16,192,80,224);
        require(inside?(z>=0x3ffffeu&&z<=0x400002u):z==0xffffffu,
            "mixed atlas primitive Z register and clear-depth mask oracle");
    }
    require(gfx_rgds_record_frame(dl),"mixed atlas single GBI walk");
    struct RgdsRenderStats before=rgds_gles_stats();
    for(int preset=0;preset<4;preset++){
        require(rgds_gles_prepare_resolution(preset,sizes[preset][0],sizes[preset][1]),"mixed atlas prepare upper");
        rgds_gles_select_resolution(preset);
        for(unsigned pose=1;pose<=3;pose++){
            require(rgds_platform_draw_pose(pose),"mixed atlas draw pose");
            if(pose!=3){
                require(!rgds_gles_debug_capture_top(current,sizeof current),"no intermediate published color");
                Port3ds_RequestDepth();require(!Port3ds_GetDepth(NULL,NULL),"no intermediate published depth");
                if(!preset){
                    /* Read canonical-sized intermediate texture without
                     * enabling the game-facing capture API. */
                    for(int y=0;y<240;y+=8)for(int x=0;x<320;x+=8){
                        uint8_t px[4];require(rgds_gles_read_top(x,y,px),"atlas intermediate pixel");
                        require(!memcmp(px,direct+4*(y*320+x),3),"atlas intermediate equals immediate");
                    }
                }
            }else{
                require(rgds_gles_debug_capture_top(current,sizeof current),"mixed atlas canonical full image");
                require(!memcmp(direct,current,sizeof direct),"exact whole-image immediate/replay equality at each upper preset");
                Port3ds_RequestDepth();z=Port3ds_GetDepth(NULL,NULL);
                require(z&&!memcmp(z,depth_ref,sizeof depth_ref),"exact whole-depth equality at each upper preset");
                if(!preset)atlas_ppm("p195-atlas-replay",current,4);
            }
            atlas_composition(preset,direct,0);
            if(pose==3&&preset==3)atlas_composition(preset,direct,1);
            require(rgds_platform_present_pose(),"mixed atlas present pose");
        }
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    require(after.replay_pose_draws-before.replay_pose_draws==12&&after.replay_upload_bytes==before.replay_upload_bytes,"single immutable atlas upload for all twelve poses");
    require(after.depth_readbacks-before.depth_readbacks==4&&after.color_readbacks==before.color_readbacks,"only explicit canonical depth read, no gameplay color copy");
    rgds_gles_select_resolution(0);
    puts("PASS: P1.9.5.9 mixed real GBI whole-frame RGB/D24 oracle, exact canonical equality, four upper presets, twelve poses");
    puts("PASS: P1.9.5.9 all 307200 lower pixels in each of twelve composed poses and upper-only filter/menu dim");
}


/* RDP Z source is independent of the RSP G_ZBUFFER bit. Check
 * actual uneven-W geometry, with primitive depth overriding both
 * canonical and alternate clip positions. On the same primitive,
 * Z_CMP-off must pass even with a larger constant Z; turning Z
 * source back to PIXEL must restore interpolated geometry depth. */
static struct MatrixFixture prim_geo;
static Gfx prim_geo_dl[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsSPClearGeometryMode(0xffffffffu),gsSPSetGeometryMode(G_ZBUFFER|G_SHADE),
    gsDPSetOtherMode(ATLAS_SOLID,G_ZS_PRIM|Z_UPD|G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,0,255,0,255),gsDPSetPrimDepth(0x2000,0),
    gsSPViewport(SEG6(viewport)),
    gsSPMatrix(SEG6(projection),G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH),
    gsDPNoOp(),
    gsSPMatrix(SEG6(model),G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPVertex(SEG6(vertices),3,0),gsSP1Triangle(0,1,2,0),
    gsDPSetOtherMode(ATLAS_SOLID,G_ZS_PRIM|Z_CMP|G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetPrimDepth(0x6000,0),gsDPSetPrimColor(0,0,255,0,0,255),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,160,240),gsSP1Triangle(0,1,2,0),
    gsDPSetOtherMode(ATLAS_SOLID,G_ZS_PRIM|G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetPrimColor(0,0,255,255,0,255),
    gsDPSetScissor(G_SC_NON_INTERLACE,160,0,320,240),gsSP1Triangle(0,1,2,0),
    gsDPSetOtherMode(ATLAS_SOLID,G_ZS_PIXEL|Z_UPD|G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetPrimColor(0,0,0,0,255,255),
    gsDPSetScissor(G_SC_NON_INTERLACE,140,0,160,240),gsSP1Triangle(0,1,2,0),
    gsDPNoOp(),gsSPEndDisplayList()
};
static void check_prim_geometry(int canonical){
    pixel(130,120,0,255,0);pixel(150,120,0,0,255);pixel(180,120,255,255,0);
    if(canonical){
        Port3ds_RequestDepth();const uint32_t *z=Port3ds_GetDepth(NULL,NULL);
        require(z&&z[120*320+130]>=0x3ffffeu&&z[120*320+130]<=0x400002u&&
            z[120*320+180]>=0x3ffffeu&&z[120*320+180]<=0x400002u&&
            z[120*320+150]>=0x7ffffeu&&z[120*320+150]<=0x800002u,"primitive Z stays constant, pixel Z source restored");
    }
}
static void test_prim_geometry(void){
    memset(&prim_geo,0,sizeof prim_geo);
    float p[4][4]={{.125f,0,0,0},{0,.125f,0,0},{0,0,0,1},{0,0,0,1}};
    float m[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    guMtxF2L(p,&prim_geo.projection);guMtxF2L(m,&prim_geo.model);
    prim_geo.viewport.vp.vscale[0]=640;prim_geo.viewport.vp.vscale[1]=480;
    prim_geo.viewport.vp.vtrans[0]=640;prim_geo.viewport.vp.vtrans[1]=480;
    const short xyz[3][3]={{-6,-6,0},{6,-6,0},{0,12,1}};
    for(int i=0;i<3;i++){
        for(int j=0;j<3;j++)prim_geo.vertices[i].v.ob[j]=xyz[i][j];
        memset(prim_geo.vertices[i].v.cn,255,4);
    }
    gPortInterpPush(&prim_geo_dl[10],0x1959u,PORT_INTERP_VERTS);
    gPortInterpPop(&prim_geo_dl[sizeof prim_geo_dl/sizeof(Gfx)-2]);
    uintptr_t prev=gSegments[6];gSegments[6]=(uintptr_t)&prim_geo;
    gfx_start_frame();gfx_run(prim_geo_dl);gfx_end_frame();check_prim_geometry(1);
    require(gfx_rgds_record_frame(prim_geo_dl),"record original uneven-W primitive Z");
    require(rgds_platform_draw_pose(3),"draw original primitive Z");check_prim_geometry(1);
    require(rgds_platform_present_pose(),"present original primitive Z");
    /* Projected shape stays fixed while source W changes from 2 to 4. */
    prim_geo.vertices[2].v.ob[1]=24;prim_geo.vertices[2].v.ob[2]=3;
    uint32_t matched=gPortInterpMatched,skinned=gPortInterpVtx;
    require(gfx_rgds_record_frame(prim_geo_dl),"record changed W with primitive Z");
    require(gPortInterpMatched>matched&&gPortInterpVtx>=skinned+3,"real donor alternate vertex positions matched");
    for(unsigned pose=1;pose<=3;pose++){
        require(rgds_platform_draw_pose(pose),"draw primitive Z changed-W pose");check_prim_geometry(pose==3);
        require(rgds_platform_present_pose(),"present primitive Z pose");
    }
    gSegments[6]=prev;
    puts("PASS: P1.9.5.9 primitive/pixel Z source switches and independent Z_CMP, real unequal-W interpolated geometry");
}

/* Actual RSP fog multiplier/offset and the two original fog blender
 * alpha sources. Distinct adjacent scissor regions in one record. */
static Gfx fog_modes[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetOtherMode(G_CYC_2CYCLE|G_CD_DISABLE|G_AD_DISABLE,G_RM_FOG_SHADE_A|G_RM_OPA_SURF2),
    gsSPClearGeometryMode(0xffffffffu),gsSPSetGeometryMode(G_FOG|G_SHADE),
    gsSPFogFactor(128,0),gsDPSetFogColor(0,0,255,192),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),
    gsDPSetPrimColor(0,0,255,0,0,255),
    gsSPViewport(SEG6(viewport)),
    gsSPMatrix(SEG6(projection),G_MTX_PROJECTION|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPMatrix(SEG6(model),G_MTX_MODELVIEW|G_MTX_LOAD|G_MTX_NOPUSH),
    gsSPVertex(SEG6(vertices),3,0),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,160,240),gsSP1Triangle(0,1,2,0),
    gsDPSetRenderMode(G_RM_FOG_PRIM_A,G_RM_OPA_SURF2),
    gsDPSetScissor(G_SC_NON_INTERLACE,160,0,320,240),gsSP1Triangle(0,1,2,0),
    gsSPEndDisplayList()
};
static void check_fog_modes(void){pixel(130,110,191,0,64);pixel(190,110,63,0,192);}
static void test_fog_modes(void){
    float projection[4][4]={{.125f,0,0,0},{0,.125f,0,0},{0,0,.5f,0},{0,0,0,1}};
    float model[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    const short xy[3][2]={{-5,-5},{5,-5},{0,5}};
    guMtxF2L(projection,&geo.projection);guMtxF2L(model,&geo.model);
    for(int i=0;i<3;i++){
        geo.vertices[i].v.ob[0]=xy[i][0];geo.vertices[i].v.ob[1]=xy[i][1];geo.vertices[i].v.ob[2]=1;
        geo.vertices[i].v.cn[3]=0; /* fog must come from RSP, not this alpha */
    }
    gSegments[6]=(uintptr_t)&geo;
    gfx_start_frame();gfx_run(fog_modes);gfx_end_frame();check_fog_modes();
    require(gfx_rgds_record_frame(fog_modes),"record real fog GBI modes");
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw fog pose");check_fog_modes();
        require(rgds_platform_present_pose(),"present fog pose");
    }
    /* Same real GBI, now fog shade = 125, ordered inverse pattern.
     * At 128 the five-bit weight steps from 15 to 16. Register
     * fog stays 192 (weight 24) regardless of the shade dither. */
    Gfx ordered[sizeof fog_modes/sizeof fog_modes[0]];
    memcpy(ordered,fog_modes,sizeof ordered);
    gDPSetOtherMode(&ordered[1],G_CYC_2CYCLE|G_CD_MAGICSQ|G_AD_NOTPATTERN,G_RM_FOG_SHADE_A|G_RM_OPA_SURF2);
    gSPFogFactor(&ordered[4],250,0);
    gfx_start_frame();gfx_run(ordered);gfx_end_frame();
    const unsigned magic[]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    for(unsigned pose=0;pose<=3;pose++){
        if(pose==1)require(gfx_rgds_record_frame(ordered),"record ordered shade fog");
        if(pose)require(rgds_platform_draw_pose(pose),"draw ordered shade fog");
        for(int y=108;y<112;y++)for(int x=128;x<132;x++){
            unsigned w=(125+7-magic[((239-y)&3)*4+(x&3)])>>3;
            pixel(x,y,255*(32-w)>>5,0,255*w>>5);
            pixel(x+64,y,63,0,191);
        }
        if(pose)require(rgds_platform_present_pose(),"present ordered shade fog");
    }
    puts("PASS: real G_MW_FOG, G_FOG, fog register and shade/primitive alpha blender selection, ordered shade dither");
}

/* RGB dither switches with no color/texture change: replay must keep
 * each draw's mode, not the final RDP state. 100 -> 99 or 107 in RGB555. */
#define DITHER_RECT(x) gsDPFillRectangle((x),16,(x)+8,24)
static Gfx dither_modes[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_16b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_CD_MAGICSQ,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_PRIMITIVE,G_CC_PRIMITIVE),gsDPSetPrimColor(0,0,100,100,100,255),
    DITHER_RECT(8),gsDPSetColorDither(G_CD_BAYER),DITHER_RECT(24),
    gsDPSetOtherMode(G_CYC_2CYCLE|G_CD_NOISE,G_RM_OPA_SURF|G_RM_OPA_SURF2),DITHER_RECT(40),
    gsDPSetColorDither(G_CD_DISABLE),DITHER_RECT(56),
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetColorDither(G_CD_MAGICSQ),DITHER_RECT(72),
    gsSPEndDisplayList()
};
static void check_dither(uint8_t noise[64][4]){
    const unsigned magic[16]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    const unsigned bayer[16]={0,4,1,5,4,0,5,1,3,7,2,6,7,3,6,2};
    unsigned low=0,high=0,independent=0;
    for(int y=0;y<8;y++)for(int x=0;x<8;x++){
        int i=(y%4)*4+x%4;
        int m=magic[i]<4?107:99,b=bayer[i]<4?107:99;
        pixel(8+x,239-(16+y),m,m,m);pixel(24+x,239-(16+y),b,b,b);
        pixel(56+x,239-(16+y),99,99,99);pixel(72+x,239-(16+y),100,100,100);
        uint8_t *p=noise[y*8+x];
        require(rgds_gles_read_top(40+x,239-(16+y),p),"noise dither pixel");
        for(int c=0;c<3;c++){
            require(p[c]==99||p[c]==107,"noise has valid 5-bit levels");
            low+=p[c]==99;high+=p[c]==107;
        }
        independent+=p[0]!=p[1]||p[1]!=p[2];
    }
    require(low&&high&&independent,"noise varies spatially and by channel");
}
static void test_dither(void){
    uint8_t direct[64][4],recorded[64][4],current[64][4];
    gfx_start_frame();gfx_run(dither_modes);gfx_end_frame();check_dither(direct);
    require(gfx_rgds_record_frame(dither_modes),"record RDP RGB dither modes");
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw dither pose");check_dither(current);
        if(k==1){memcpy(recorded,current,sizeof recorded);require(memcmp(direct,current,sizeof direct)!=0,"noise changes per logic record");}
        else require(!memcmp(recorded,current,sizeof recorded),"noise stable across poses of one update");
        /* An arbitrary lower-panel RGBA8 value must not be quantized. */
        static uint8_t lower[320*240*4];
        for(size_t j=0;j<sizeof lower;j+=4){lower[j]=100;lower[j+1]=113;lower[j+2]=147;lower[j+3]=255;}
        require(rgds_gles_bottom(lower)&&rgds_gles_compose(640,960),"compose dither test");
        typedef void (*ReadPixels)(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*);
        ReadPixels read=(ReadPixels)SDL_GL_GetProcAddress("glReadPixels");uint8_t p[4];
        require(read!=NULL,"GLES readback procedure");read(320,240,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
        require(p[0]==100&&p[1]==113&&p[2]==147,"lower panel unchanged by RDP dither");
        require(rgds_platform_present_pose(),"present dither pose");
    }
    puts("PASS: RDP magic/Bayer/noise/disable at native pixels, RGBA32 and lower screen bypass");
}


/* Repeated actual GBI cache rollover, beyond the donor's 512-entry pool. */
static uint64_t churn_tex[1536][4];
static Gfx churn_dl[16*12+32];
static void test_cache_churn(void){
    gSegments[9]=(uintptr_t)churn_tex;
    unsigned before=gfx_port_frame_index;
    for(unsigned t=0;t<1536;t++){
        uint8_t color=(uint8_t)(32+t%192);
        memset(churn_tex[t],color,sizeof churn_tex[t]);
    }
    for(unsigned tick=0;tick<96;tick++){
        Gfx *q=churn_dl;
        gDPSetColorImage(q++,G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000);
        gDPSetScissor(q++,G_SC_NON_INTERLACE,0,0,320,240);
        gDPSetOtherMode(q++,G_CYC_1CYCLE|G_CD_DISABLE|G_TF_POINT,G_RM_OPA_SURF|G_RM_OPA_SURF2);
        gDPSetCombineMode(q++,G_CC_DECALRGBA,G_CC_DECALRGBA);
        for(unsigned j=0;j<16;j++){
            unsigned n=tick*16+j;
            gDPLoadTextureBlock(q++,0x09000000u+n*sizeof(churn_tex[0]),G_IM_FMT_I,G_IM_SIZ_8b,8,4,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0);
            gSPTextureRectangle(q++,(8+j*16)<<2,16<<2,(16+j*16)<<2,24<<2,G_TX_RENDERTILE,0,0,1<<10,1<<10);
        }
        gSPEndDisplayList(q++);
        require(q<=churn_dl+sizeof churn_dl/sizeof churn_dl[0],"churn command storage");
        require(gfx_rgds_record_frame(churn_dl),"cache rollover record");
        for(unsigned pose=1;pose<=3;pose++){
            require(rgds_platform_draw_pose(pose),"cache rollover draw");
            for(unsigned j=0;j<16;j++){int c=32+(tick*16+j)%192;pixel(10+j*16,220,c,c,c);}
            require(rgds_platform_present_pose(),"cache rollover present");
        }
    }
    require(gfx_port_frame_index-before==96,"one donor walk per cache churn update");
    puts("PASS: 1536 distinct real GBI textures, repeated 512-slot rollover, 288 verified poses");
}
static uint64_t malformed_source[2048];
static Gfx malformed_texture[]={
    gsDPSetColorImage(G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000),
    gsDPSetScissor(G_SC_NON_INTERLACE,0,0,320,240),
    gsDPSetOtherMode(G_CYC_1CYCLE|G_CD_DISABLE|G_TF_POINT,G_RM_OPA_SURF|G_RM_OPA_SURF2),
    gsDPSetCombineMode(G_CC_DECALRGBA,G_CC_DECALRGBA),
    gsDPSetTextureImage(G_IM_FMT_I,G_IM_SIZ_8b,128,0x09000000),
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_8b,0,0,G_TX_LOADTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0),
    gsDPLoadTile(G_TX_LOADTILE,0,0,127<<2,127<<2),
    gsDPSetTile(G_IM_FMT_I,G_IM_SIZ_4b,8,0,G_TX_RENDERTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0),
    gsDPSetTileSize(G_TX_RENDERTILE,0,0,127<<2,255<<2),
    gsSPTextureRectangle(8<<2,16<<2,24<<2,32<<2,G_TX_RENDERTILE,0,0,1<<10,1<<10),
    gsSPEndDisplayList()
};
static void test_bad_texture(const char *mode){
    gSegments[9]=(uintptr_t)malformed_source;
    if(!strcmp(mode,"zero-line")){
        Gfx *tile=&malformed_texture[7];
        gDPSetTile(tile,G_IM_FMT_I,G_IM_SIZ_4b,0,0,G_TX_RENDERTILE,0,G_TX_CLAMP,0,0,G_TX_CLAMP,0,0);
    }
    require(!gfx_rgds_record_frame(malformed_texture),"invalid texture rejects record");
    require(strstr(rgds_gles_error(),"invalid donor texture")!=NULL,"explicit decoder bounds diagnostic");
    require(!rgds_gles_draw_recorded(3),"invalid record cannot present");
    printf("PASS: malformed %s texture rejected before decoder writes\n",mode);
}


/* P1.6: host-only deterministic renderer A/B. Instrument the donor API
 * boundary without adding counters or latency to the game binary. */
static struct GfxRenderingAPI p16_original;
static struct {uint64_t uploads,bytes,selects,shaders,lookups;} p16_count;
static void p16_upload(uint8_t *p,int w,int h){
    p16_count.uploads++;p16_count.bytes+=(uint64_t)w*h*4u;
    p16_original.upload_texture(p,w,h);
}
static void p16_select(int tile,uint32_t id){
    p16_count.selects++;p16_original.select_texture(tile,id);
}
static struct ShaderProgram *p16_shader(uint64_t key,uint32_t flags){
    p16_count.shaders++;return p16_original.create_and_load_new_shader(key,flags);
}
static struct ShaderProgram *p16_lookup(uint64_t key,uint32_t flags){
    p16_count.lookups++;return p16_original.lookup_shader(key,flags);
}
static double p16_wall(void){
    return (double)SDL_GetPerformanceCounter()*1000.0/(double)SDL_GetPerformanceFrequency();
}
static double p16_cpu(void){
    struct timespec t;
    require(clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t)==0,"process CPU clock");
    return (double)t.tv_sec*1000.0+t.tv_nsec/1e6;
}
static int p16_cmp(const void *a,const void *b){
    double x=*(const double*)a,y=*(const double*)b;
    return (x>y)-(x<y);
}
static double p16_pct(double *a,unsigned n,unsigned percentile){
    qsort(a,n,sizeof *a,p16_cmp);
    return a[(n*percentile+99u)/100u-1u];
}
static void p16_churn(unsigned tick){
    Gfx *q=churn_dl;
    gDPSetColorImage(q++,G_IM_FMT_RGBA,G_IM_SIZ_32b,320,0x10000000);
    gDPSetScissor(q++,G_SC_NON_INTERLACE,0,0,320,240);
    gDPSetOtherMode(q++,G_CYC_1CYCLE|G_CD_DISABLE|G_TF_POINT,G_RM_OPA_SURF|G_RM_OPA_SURF2);
    gDPSetCombineMode(q++,G_CC_DECALRGBA,G_CC_DECALRGBA);
    for(unsigned j=0;j<16;j++){
        unsigned n=tick*16+j;
        gDPLoadTextureBlock(q++,0x09000000u+n*sizeof(churn_tex[0]),G_IM_FMT_I,G_IM_SIZ_8b,8,4,0,G_TX_CLAMP,G_TX_CLAMP,0,0,0,0);
        gSPTextureRectangle(q++,(8+j*16)<<2,16<<2,(16+j*16)<<2,24<<2,G_TX_RENDERTILE,0,0,1<<10,1<<10);
    }
    gSPEndDisplayList(q++);
    require(q<=churn_dl+sizeof churn_dl/sizeof churn_dl[0],"benchmark command bounds");
}
static void p16_tick(Gfx *dl,double *record_ms,double *pose_ms){
    double start=p16_wall();
    unsigned walk=gfx_port_frame_index;
    struct RgdsRenderStats before=rgds_gles_stats();
    require(gfx_rgds_record_frame(dl),"P1.6 record");
    struct RgdsRenderStats recorded=rgds_gles_stats();
    *record_ms=p16_wall()-start;
    require(gfx_port_frame_index==walk+1&&recorded.replay_records==before.replay_records+1&&
        recorded.replay_upload_bytes>before.replay_upload_bytes&&recorded.draws==before.draws,
        "P1.6 one GBI walk and one record upload");
    uint64_t uploads=p16_count.uploads,shaders=p16_count.shaders;
    for(unsigned pose=1;pose<=3;pose++){
        start=p16_wall();
        require(rgds_platform_draw_pose(pose)&&rgds_platform_present_pose(),"P1.6 distinct draw and swap");
        pose_ms[pose-1]=p16_wall()-start;
    }
    struct RgdsRenderStats after=rgds_gles_stats();
    require(gfx_port_frame_index==walk+1&&after.replay_pose_draws==recorded.replay_pose_draws+3&&
        after.replay_upload_bytes==recorded.replay_upload_bytes&&after.top_frames==recorded.top_frames+3&&
        after.compositions==recorded.compositions+3&&p16_count.uploads==uploads&&p16_count.shaders==shaders,
        "P1.6 no per-pose GBI walk, geometry/texture upload or shader creation");
    require(after.depth_readbacks==before.depth_readbacks&&after.color_readbacks==before.color_readbacks&&
        after.preview_readbacks==before.preview_readbacks,"P1.6 no incidental readback");
}
static void test_p16_benchmark(const char *mode){
    enum {N=32,WARM=8};
    int churn=!strcmp(mode,"churn"),filter=!strcmp(mode,"filter");
    require(churn||filter||!strcmp(mode,"point"),"P1.6 known benchmark mode");
    static uint8_t lower[320*240*4];
    for(size_t i=0;i<sizeof lower;i+=4){lower[i]=23;lower[i+1]=91;lower[i+2]=157;lower[i+3]=255;}
    require(rgds_gles_bottom(lower),"P1.6 active lower panel");
    setup_textures();
    if(filter){gDPSetTextureFilter(&texture_dl[4],G_TF_BILERP);}
    if(churn){
        gSegments[9]=(uintptr_t)churn_tex;
        for(unsigned t=0;t<1536;t++)memset(churn_tex[t],(uint8_t)(32+t%192),sizeof churn_tex[t]);
        p16_churn(0);
    }
    Gfx *dl=churn?churn_dl:texture_dl;
    /* SDL desktop path, no physical panel pacing. Report requested
     * host swaps, never a device FPS. The timed path does not read pixels. */
    int swap_zero=SDL_GL_SetSwapInterval(0)==0;
    p16_original=gfx_rgds_gles_api;
    gfx_rgds_gles_api.upload_texture=p16_upload;
    gfx_rgds_gles_api.select_texture=p16_select;
    gfx_rgds_gles_api.create_and_load_new_shader=p16_shader;
    gfx_rgds_gles_api.lookup_shader=p16_lookup;
    double rec[N],poses[N*3],ticks[N],tmp[3],r;
    for(unsigned i=0;i<WARM;i++)p16_tick(dl,&r,tmp);
    typedef void (*Finish)(void);
    Finish finish=(Finish)SDL_GL_GetProcAddress("glFinish");
    require(finish!=NULL,"benchmark drain function");finish();
    if(!churn&&!filter)check_textures();
    struct RgdsRenderStats before=rgds_gles_stats();
    uint64_t swaps=rgds_platform_swap_requests();
    memset(&p16_count,0,sizeof p16_count);
    double cpu=p16_cpu(),wall=p16_wall();
    for(unsigned i=0;i<N;i++){
        double start=p16_wall();
        if(churn)p16_churn(i+1);
        p16_tick(dl,rec+i,poses+3*i);
        ticks[i]=p16_wall()-start;
    }
    finish(); /* final drain included in total wall, not a per-pose fence */
    wall=p16_wall()-wall;cpu=p16_cpu()-cpu;
    struct RgdsRenderStats after=rgds_gles_stats();
    require(after.replay_records-before.replay_records==N&&after.replay_pose_draws-before.replay_pose_draws==3*N&&
        rgds_platform_swap_requests()-swaps==3*N&&after.compositions-before.compositions==3*N,
        "P1.6 complete measured replay");
    if(!churn)require(!p16_count.uploads&&!p16_count.shaders,"P1.6 warm cache stays resident");
    if(churn)require(p16_count.uploads>=16*N-16,"P1.6 unique texture churn exercised");
    if(!churn&&!filter)check_textures();
    if(churn){for(unsigned j=0;j<16;j++){int c=32+(N*16+j)%192;pixel(10+j*16,220,c,c,c);}}
    #define D(k) ((unsigned long long)(after.k-before.k))
    #define U(k) ((unsigned long long)p16_count.k)
    printf("P16_BENCH {\"mode\":\"%s\",\"updates\":%u,\"poses\":%u,\"swap_interval_zero\":%d,"
        "\"wall_ms\":%.3f,\"cpu_ms\":%.3f,\"record_p50_ms\":%.3f,\"record_p95_ms\":%.3f,"
        "\"pose_p50_ms\":%.3f,\"pose_p95_ms\":%.3f,\"pose_p99_ms\":%.3f,\"tick_p95_ms\":%.3f,"
        "\"draws\":%llu,\"triangles\":%llu,\"geometry_bytes\":%llu,\"state_calls\":%llu,"
        "\"input_batches\":%llu,\"merged_batches\":%llu,\"compositions\":%llu,"
        "\"texture_uploads\":%llu,\"texture_bytes\":%llu,\"texture_selects\":%llu,\"shader_creates\":%llu,\"shader_lookups\":%llu}\n",
        mode,N,3*N,swap_zero,wall,cpu,p16_pct(rec,N,50),p16_pct(rec,N,95),
        p16_pct(poses,N*3,50),p16_pct(poses,N*3,95),p16_pct(poses,N*3,99),p16_pct(ticks,N,95),
        D(draws),D(triangles),D(replay_upload_bytes),D(replay_batch_state_calls),D(replay_input_batches),
        D(replay_merged_batches),D(compositions),U(uploads),U(bytes),U(selects),U(shaders),U(lookups));
    #undef U
    #undef D
    gfx_rgds_gles_api=p16_original;
    puts("PASS: P1.6 host benchmark; no hardware FPS or physical scanout claim");
}

int main(void){
    fprintf(stderr,"[ABI] Gfx=%zu Gnoop=%zu Gsetcolor=%zu TexRect=%zu Vtx=%zu Mtx=%zu s32=%zu\n", sizeof(Gfx),sizeof(Gnoop),sizeof(Gsetcolor),sizeof(TexRect),sizeof(Vtx),sizeof(Mtx),sizeof(s32));
    require(sizeof(Gfx)==8 && sizeof(Gnoop)==8 && offsetof(Gnoop,value)==4 && sizeof(Gsetcolor)==8 && offsetof(Gsetcolor,color)==4 && sizeof(TexRect)==16 && sizeof(Vtx)==16 && sizeof(Mtx)==64 && sizeof(s32)==4 && sizeof(u32)==4,"GBI packet/matrix size (LP64 audit)");
    /* These assertions read the 320x240 target of every pose directly. The
     * upper-preset tests separately cover higher-resolution composition. */
    require(rgds_settings_set(RGDS_RESOLUTION,0),"select native fixture resolution");
    require(rgds_platform_open(1),"SDL offscreen/GLES context");
    gfx_init(&gfx_rgds_window_api,&gfx_rgds_gles_api);
    const char *perf=getenv("RGDS_P16_BENCH");
    if(perf){test_p16_benchmark(perf);rgds_platform_close();return 0;}
    const char *bad=getenv("RGDS_TEST_INVALID_TEXTURE");
    if(bad){test_bad_texture(bad);rgds_platform_close();return 0;}
    gfx_start_frame();gfx_run(red_green);gfx_end_frame();
    require(!rgds_platform_should_quit(),"first donor frame");
    pixel(160,180,255,0,0);
    pixel(160,60,0,255,0);
    gfx_start_frame();gfx_run(blue_clip);gfx_end_frame();
    require(!rgds_platform_should_quit(),"second donor frame");
    /* On failure, distinguish a stale diagnostic pixel read from a
     * stale canonical image and record the framebuffer state. */
    uint8_t p2[4];require(rgds_gles_read_top(80,120,p2),"second donor read");
    if(p2[0]!=0||p2[1]!=0||p2[2]!=255){
        static uint8_t full[320*240*4];
        typedef void (*Get)(GLenum,GLint*);
        Get getint=(Get)SDL_GL_GetProcAddress("glGetIntegerv");
        GLint rd=0,wr=0;getint(GL_READ_FRAMEBUFFER_BINDING,&rd);getint(GL_DRAW_FRAMEBUFFER_BINDING,&wr);
        int ok=rgds_gles_debug_capture_top(full,sizeof full);
        const uint8_t *q=full+4*(120*320+80);
        struct RgdsRenderStats r=rgds_gles_stats();
        fprintf(stderr,"[target-isolation] read=%d draw=%d snapshot=%d RGB=%u,%u,%u frames=%llu draws=%llu clears=%llu\n",
            rd,wr,ok,q[0],q[1],q[2],(unsigned long long)r.top_frames,(unsigned long long)r.draws,(unsigned long long)r.top_clears);
    }
    pixel(80,120,0,0,255);
    pixel(240,120,0,0,0);
    struct RgdsRenderStats s=rgds_gles_stats();
    require(ready==2 && s.top_frames==2 && rgds_platform_swap_requests()==2,"actual draw/ready/swap counts");
    fprintf(stderr,"[donor fills] draws=%llu triangles=%llu\n",(unsigned long long)s.draws,(unsigned long long)s.triangles);
    require(s.triangles==6 && s.draws>=2 && s.draws<=6,"donor rectangle geometry; batches may merge by state");
    setup_geometry();
    gfx_start_frame();gfx_run(geometry);gfx_end_frame();
    require(!rgds_platform_should_quit(),"matrix/vertex donor frame");
    pixel(110,120,255,255,0);
    pixel(200,120,0,0,0);
    static uint8_t desktop_rgba[RGDS_W*RGDS_H*4];
    require(!rgds_gles_debug_capture_top(desktop_rgba,sizeof desktop_rgba-1),"reject incorrect desktop capture size");
    require(rgds_gles_debug_capture_top(desktop_rgba,sizeof desktop_rgba),"read completed canonical desktop capture");
    uint8_t *sample=desktop_rgba+(120*RGDS_W+110)*4;
    require(sample[0]>240&&sample[1]>240&&sample[2]<16,"desktop full-frame capture contains rendered geometry");
    pixel(110,145,255,255,0);pixel(110,90,0,0,0);
    struct RgdsRenderStats after=rgds_gles_stats();
    require(after.triangles==s.triangles+1 && after.draws>s.draws && ready==3 &&
            after.top_frames==3 && rgds_platform_swap_requests()==3,"real G_MTX/G_VTX/G_TRI1 submissions");
    fprintf(stderr,"[donor geometry] segment-base=%p matrix/vertex draws=%llu\n",(void*)gSegments[6],(unsigned long long)(after.draws-s.draws));
    /* Record the old and new actual donor poses. The second update moves
     * the model and its skinned positions. There is exactly one GBI walk
     * per update, one geometry upload, three actual rendered outputs. */
    require(gfx_rgds_record_frame(geometry),"old donor pose record");
    struct RgdsPoseHostStats host_before=rgds_platform_pose_host_stats();
    require(rgds_platform_draw_pose(3)&&rgds_platform_present_pose(),"old canonical draw");
    struct RgdsPoseHostStats host_after=rgds_platform_pose_host_stats();
    require(host_after.composed==host_before.composed+1&&host_after.hidden==host_before.hidden,
            "host pose count excludes swap/menu work");
    require(host_after.timed+host_after.clock_invalid==host_before.timed+host_before.clock_invalid+1,
            "host pose timing partition");
    pixel(110,120,255,255,0);
    float model2[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{3.5f,0.25f,0,1}};
    guMtxF2L(model2,&geo.model);
    for(int i=0;i<3;i++)geo.vertices[i].v.ob[0]+=3;
    unsigned int walk=gfx_port_frame_index;
    uint32_t matched=gPortInterpMatched,skinned=gPortInterpVtx;
    struct RgdsRenderStats before_record=rgds_gles_stats();
    require(gfx_rgds_record_frame(geometry),"new donor pose record");
    struct RgdsRenderStats record=rgds_gles_stats();
    require(gfx_port_frame_index==walk+1&&gPortInterpMatched>matched&&gPortInterpVtx>=skinned+3,"original tag/matrix/skin match");
    require(record.replay_records==before_record.replay_records+1&&record.replay_upload_bytes>before_record.replay_upload_bytes&&record.draws==before_record.draws,"record without drawing");
    const int xs[3]={170,230,290};
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw actual donor intermediate/canonical");
        for(unsigned j=0;j<3;j++)pixel(xs[j],120,j==k-1?255:0,j==k-1?255:0,0);
        require(rgds_platform_present_pose(),"present donor pose");
        if(k<3){
            int dw,dh;
            Port3ds_RequestDepth();
            require(!Port3ds_GetDepth(&dw,&dh),"interpolated pose must not publish CPU depth");
        }
    }
    struct RgdsRenderStats end=rgds_gles_stats();
    require(gfx_port_frame_index==walk+1&&end.replay_pose_draws==record.replay_pose_draws+3&&
        end.replay_upload_bytes==record.replay_upload_bytes&&end.triangles==record.triangles+3&&
        end.top_frames==record.top_frames+3&&rgds_platform_swap_requests()==7&&ready==5,"one walk, one upload, three draws and swaps");
    fprintf(stderr,"[donor interpolation] matches=%u skinned_vertices=%u replay_draws=3 new_walks=1 upload_bytes=%llu\n",gPortInterpMatched-matched,gPortInterpVtx-skinned,(unsigned long long)(record.replay_upload_bytes-before_record.replay_upload_bytes));
    test_replay_frustum();
    test_dust_mote_discontinuity();
    test_mote_partial_guardband();
    setup_textures();
    gfx_start_frame();gfx_run(texture_dl);gfx_end_frame();
    check_textures();
    save_composed(0);
    require(gfx_rgds_record_frame(texture_dl),"record native texture rectangles");
    for(unsigned k=1;k<=3;k++){
        require(rgds_platform_draw_pose(k),"draw textured replay pose");
        check_textures();save_composed(k);
        require(rgds_platform_present_pose(),"present textured replay pose");
    }
    PortRgds_ForgetTextureRange((unsigned char*)texture_copy+16,16);
    require(PortRgds_TextureSwizzle(texture_copy)==3&&
        PortRgds_TextureSwizzle((unsigned char*)texture_copy+16)==7&&
        PortRgds_TextureSwizzle((unsigned char*)texture_copy+32)==3,"partial overwrite splits copied u32 range");
    PortRgds_ForgetTextureRange(texture_copy,sizeof texture_copy);
    require(PortRgds_TextureSwizzle(texture_copy)==7,"released u32 provenance");
    puts("PASS: actual GBI asymmetric RGBA16 textures (u64/u32/DMA), all three replay poses and composed lower panel");
    test_pause_capture();
    test_copy_alpha();
    test_transition_capture_generations();
    test_preview();
    test_logo_and_stride();
    test_padded_loadtile();
    test_overlapping_blocks();
    test_overlapping_tiles();
    test_overlapping_rgba_blocks();
    test_tmem_layout_alias();
    test_room_background();
    test_mirror_clamp();
    test_mask_periods();
    test_lens();
    test_tlut_modes();
    test_palette_collisions();
    test_tlut_alias();
    test_cc9_negative();
    test_cycle0_threshold();
    test_deferred_alpha();
    test_affine_geometry();
    test_forced_blend5();
    test_midtex_lod0();
    test_ordered_alpha();
    test_mote_alpha_setup20();
    test_water_scroll();
    test_p195_visual_atlas();
    test_prim_geometry();
    test_fog_modes();
    test_dither();
    test_cache_churn();
    test_cpu_depth_last();
    const char *census_env=getenv("RGDS_P6_BATCH_CENSUS");
    struct RgdsBatchCensus census={0},zero={0};
    int enabled=rgds_gles_batch_census(&census);
    require(enabled==(census_env&&strcmp(census_env,"1")==0),"batch census explicit opt-in");
    if(enabled){
        struct RgdsRenderStats stats=rgds_gles_stats();
        uint64_t input=0,triangles=0,sealed=rgds_batch_total(census.sealed.batches);
        for(unsigned i=0;i<RGDS_BATCH_INPUT_CLASSES;i++){
            input+=rgds_batch_total(census.input[i].batches);
            triangles+=rgds_batch_total(census.input[i].triangles);
        }
        require(census.records==stats.replay_records&&census.records>0&&
            census.vertex_bytes==stats.replay_upload_bytes&&census.vertex_bytes==triangles*240&&
            triangles==rgds_batch_total(census.sealed.triangles)&&
            census.records<=census.target_runs&&census.target_runs<=census.program_runs&&
            census.program_runs<=sealed&&sealed<=input,"sealed batch census partition");
        rgds_batch_census_log(stderr,"p6-fixture-batch-census",0,&census,&zero);
    }
    rgds_platform_close();
    puts("PASS: pinned donor F3DEX2 gfx_run -> SDL/GLES, RGB fills, scissor, signed Mtx and segmented Vtx triangle, three distinct drawn frames; donor interpolation of matrix and skinned positions, one walk and one upload for three poses");
    return 0;
}
