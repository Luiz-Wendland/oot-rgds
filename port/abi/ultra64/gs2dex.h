#ifndef RGDS_S2DEX_H
#define RGDS_S2DEX_H
/* F3DEX2 subset used by the room decoder and renderer. All image addresses
 * are guest words, including the texture descriptor following the opcode. */
#define G_BG_1CYC 9
#define G_BG_COPY 10
#define G_OBJ_RENDERMODE 11
#define G_BGLT_LOADBLOCK 0x33
#define G_BGLT_LOADTILE 0xfff4
#define G_OBJRM_ANTIALIAS 4
#define G_OBJRM_BILERP 8
#define GS_CALC_DXT(line) (((1u << G_TX_DXT_FRAC) - 1) / (line) + 1)
#define gSPBgRectCopy(p,b) gDma0p((p),G_BG_COPY,(b),0)
#define gSPBgRect1Cyc(p,b) gDma0p((p),G_BG_1CYC,(b),0)
#define gsSPBgRectCopy(b) gsDma0p(G_BG_COPY,(b),0)
#define gsSPBgRect1Cyc(b) gsDma0p(G_BG_1CYC,(b),0)
#define gSPObjRenderMode(p,m) gImmp1((p),G_OBJ_RENDERMODE,(m))
#define RGDS_BG_FIELDS \
    u16 imageX, imageW; s16 frameX; u16 frameW; \
    u16 imageY, imageH; s16 frameY; u16 frameH; \
    u32 imagePtr; u16 imageLoad; u8 imageFmt, imageSiz; u16 imagePal, imageFlip

typedef struct {
    RGDS_BG_FIELDS;
    u16 tmemW, tmemH, tmemLoadSH, tmemLoadTH, tmemSizeW, tmemSize;
} uObjBg_t;
typedef struct {
    RGDS_BG_FIELDS;
    u16 scaleW, scaleH;
    s32 imageYorig;
    u8 padding[4];
} uObjScaleBg_t;
#undef RGDS_BG_FIELDS
typedef union { uObjBg_t b; uObjScaleBg_t s; u64 alignment; } uObjBg;
void guS2DInitBg(uObjBg *);
typedef struct { u32 type, image; u16 tmem, tsize, tline, sid; u32 flag, mask; } uObjTxtrBlock_t;
typedef struct { u32 type, image; u16 tmem, twidth, theight, sid; u32 flag, mask; } uObjTxtrTile_t;
typedef struct { u32 type, image; u16 phead, pnum, zero, sid; u32 flag, mask; } uObjTxtrTLUT_t;
typedef union {
    uObjTxtrBlock_t block;
    uObjTxtrTile_t tile;
    uObjTxtrTLUT_t tlut;
    u64 alignment;
} uObjTxtr;
typedef struct { uObjTxtr txtr; u64 sprite[3]; } uObjTxSprite;
_Static_assert(sizeof(uObjBg)==40 && sizeof(uObjTxtr)==24, "S2DEX wire layout");
#endif
