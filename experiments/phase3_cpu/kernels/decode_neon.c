/* Phase-2 offline prototype (CPU/NEON): byte-exact AArch64 NEON texture decoders
 * corresponding to donor-exp gfx_pc.c import_texture_* (RGBA16/IA/I/CI4).
 * Host/x86 builds fall back to scalar so the same parity harness runs anywhere.
 * qemu-aarch64 run validates byte identity only; timings are NOT A55. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __aarch64__
#include <arm_neon.h>
#endif

#define SCALE_5_8(v) (((v)*0xFF)/0x1F)
#define SCALE_4_8(v) ((v)*0x11)
#define SCALE_3_8(v) ((v)*0x24)
static uint8_t lut5[32];
static void init_lut5(void){for(int i=0;i<32;i++)lut5[i]=(uint8_t)SCALE_5_8(i);}

__attribute__((noinline)) static void dec_rgba16_scalar(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i++){
        uint16_t c=(uint16_t)((src[2*i]<<8)|src[2*i+1]);
        uint8_t a=c&1, r=c>>11, g=(c>>6)&31, b=(c>>1)&31;
        dst[4*i+0]=(uint8_t)SCALE_5_8(r); dst[4*i+1]=(uint8_t)SCALE_5_8(g);
        dst[4*i+2]=(uint8_t)SCALE_5_8(b); dst[4*i+3]=a?255:0;
    }
}
__attribute__((noinline)) static void dec_ia4_scalar(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i++){
        uint8_t byte=src[i/2], part=(byte>>(4-(i%2)*4))&0xf;
        uint8_t inten=part>>1, a=part&1, v=(uint8_t)SCALE_3_8(inten);
        dst[4*i+0]=v;dst[4*i+1]=v;dst[4*i+2]=v;dst[4*i+3]=a?255:0;
    }
}
__attribute__((noinline)) static void dec_ia8_scalar(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i++){
        uint8_t byte=src[i], inten=byte>>4, a=byte&0xf, v=(uint8_t)SCALE_4_8(inten);
        dst[4*i+0]=v;dst[4*i+1]=v;dst[4*i+2]=v;dst[4*i+3]=(uint8_t)SCALE_4_8(a);
    }
}
__attribute__((noinline)) static void dec_ia16_scalar(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i++){
        uint8_t inten=src[2*i], a=src[2*i+1];
        dst[4*i+0]=inten;dst[4*i+1]=inten;dst[4*i+2]=inten;dst[4*i+3]=a;
    }
}
__attribute__((noinline)) static void dec_ci4_scalar(const uint8_t *src,const uint16_t *tlut,uint8_t palette,uint8_t *dst,unsigned n,int ia16){
    for(unsigned i=0;i<n;i++){
        uint8_t byte=src[i/2], idx=(byte>>(4-(i%2)*4))&0xf;
        uint16_t c=tlut[((palette&15)*16+idx)&0xFF];
        if(ia16){dst[4*i+0]=dst[4*i+1]=dst[4*i+2]=(uint8_t)(c>>8);dst[4*i+3]=(uint8_t)c;}
        else{unsigned r=c>>11,g=(c>>6)&31,b=(c>>1)&31;
            dst[4*i+0]=(uint8_t)((r<<3)|(r>>2));dst[4*i+1]=(uint8_t)((g<<3)|(g>>2));
            dst[4*i+2]=(uint8_t)((b<<3)|(b>>2));dst[4*i+3]=(c&1)?255:0;}
    }
}
__attribute__((noinline)) static void dec_i4_scalar(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i++){
        uint8_t byte=src[i/2], part=(byte>>(4-(i%2)*4))&0xf, v=(uint8_t)((part<<4)|part);
        dst[4*i+0]=v;dst[4*i+1]=v;dst[4*i+2]=v;dst[4*i+3]=v;
    }
}
__attribute__((noinline)) static void dec_i8_scalar(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i++){uint8_t v=src[i];dst[4*i+0]=v;dst[4*i+1]=v;dst[4*i+2]=v;dst[4*i+3]=v;}
}

#ifdef __aarch64__
static inline void store4_16(uint8_t *dst,uint8x16_t r,uint8x16_t g,uint8x16_t b,uint8x16_t a){
    vst4_u8(dst,    (uint8x8x4_t){vget_low_u8(r), vget_low_u8(g), vget_low_u8(b), vget_low_u8(a)});
    vst4_u8(dst+32, (uint8x8x4_t){vget_high_u8(r),vget_high_u8(g),vget_high_u8(b),vget_high_u8(a)});
}
__attribute__((noinline)) static void dec_rgba16_neon(const uint8_t *src,uint8_t *dst,unsigned n){
    uint8x16x2_t L=vld2q_u8(src);
    uint8x16_t hi=L.val[0], lo=L.val[1];
    uint8x16_t a=vmvnq_u8(vceqq_u8(vandq_u8(lo,vdupq_n_u8(1)),vdupq_n_u8(0)));
    uint8x16_t r5=vshrq_n_u8(hi,3);
    uint8x16_t g5=vorrq_u8(vshlq_n_u8(vandq_u8(hi,vdupq_n_u8(7)),2),vshrq_n_u8(lo,6));
    uint8x16_t b5=vandq_u8(vshrq_n_u8(lo,1),vdupq_n_u8(31));
    uint8x16x2_t tbl={vld1q_u8(lut5),vld1q_u8(lut5+16)};
    for(unsigned i=0;i<n;i+=16){
        uint8x16_t r=vqtbl2q_u8(tbl,r5),g=vqtbl2q_u8(tbl,g5),b=vqtbl2q_u8(tbl,b5);
        store4_16(dst+4*i,r,g,b,a);
        if(i+16<n){L=vld2q_u8(src+32+i*2);hi=L.val[0];lo=L.val[1];
            a=vmvnq_u8(vceqq_u8(vandq_u8(lo,vdupq_n_u8(1)),vdupq_n_u8(0)));
            r5=vshrq_n_u8(hi,3);
            g5=vorrq_u8(vshlq_n_u8(vandq_u8(hi,vdupq_n_u8(7)),2),vshrq_n_u8(lo,6));
            b5=vandq_u8(vshrq_n_u8(lo,1),vdupq_n_u8(31));}
    }
}
static inline uint8x16_t nibbles16(uint8x16_t bytes){ /* first 8 bytes -> 16 nibbles hi,lo order */
    uint8x8_t b=vget_low_u8(bytes);
    uint8x8x2_t z=vzip_u8(vshr_n_u8(b,4),vand_u8(b,vdup_n_u8(15)));
    return vcombine_u8(z.val[0],z.val[1]);
}
__attribute__((noinline)) static void dec_ia4_neon(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i+=16){
        uint8x16_t parts=nibbles16(vld1q_u8(src+(i/2)));
        uint8x16_t inten=vshrq_n_u8(parts,1);
        uint8x16_t v=vmulq_u8(inten,vdupq_n_u8(0x24));
        uint8x16_t a=vmvnq_u8(vceqq_u8(vandq_u8(parts,vdupq_n_u8(1)),vdupq_n_u8(0)));
        store4_16(dst+4*i,v,v,v,a);
    }
}
__attribute__((noinline)) static void dec_ia8_neon(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i+=16){
        uint8x16_t x=vld1q_u8(src+i);
        uint8x16_t v=vmulq_u8(vshrq_n_u8(x,4),vdupq_n_u8(0x11));
        uint8x16_t a=vmulq_u8(vandq_u8(x,vdupq_n_u8(15)),vdupq_n_u8(0x11));
        store4_16(dst+4*i,v,v,v,a);
    }
}
__attribute__((noinline)) static void dec_ia16_neon(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i+=16){
        uint8x16x2_t p=vld2q_u8(src+2*i);
        store4_16(dst+4*i,p.val[0],p.val[0],p.val[0],p.val[1]);
    }
}
__attribute__((noinline)) static void dec_i4_neon(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i+=16){
        uint8x16_t parts=nibbles16(vld1q_u8(src+(i/2)));
        uint8x16_t v=vorrq_u8(vshlq_n_u8(parts,4),parts);
        store4_16(dst+4*i,v,v,v,v);
    }
}
__attribute__((noinline)) static void dec_i8_neon(const uint8_t *src,uint8_t *dst,unsigned n){
    for(unsigned i=0;i<n;i+=16){
        uint8x16_t v=vld1q_u8(src+i);
        store4_16(dst+4*i,v,v,v,v);
    }
}
__attribute__((noinline)) static void dec_ci4_neon(const uint8_t *src,const uint16_t *tlut,uint8_t palette,uint8_t *dst,unsigned n,int ia16){
    uint8_t palbytes[32];
    const uint8_t *base=(const uint8_t*)tlut+((palette&15)*16)*2;
    for(int k=0;k<16;k++){uint16_t c=tlut[((palette&15)*16+k)&0xFF];palbytes[2*k]=(uint8_t)(c>>8);palbytes[2*k+1]=(uint8_t)c;}
    (void)base;
    uint8x16x2_t pal=vld2q_u8(palbytes); /* val0=hi bytes, val1=lo bytes */
    uint8x16_t tbl0=vld1q_u8(lut5),tbl1=vld1q_u8(lut5+16);
    uint8x16x2_t tbl={tbl0,tbl1};
    for(unsigned i=0;i<n;i+=16){
        uint8x16_t idx=nibbles16(vld1q_u8(src+(i/2)));
        uint8x16_t hi=vqtbl1q_u8(pal.val[0],idx), lo=vqtbl1q_u8(pal.val[1],idx);
        if(ia16){
            uint8x16_t a=lo; /* r=g=b=hi */
            store4_16(dst+4*i,hi,hi,hi,a);
        }else{
            uint8x16_t r5=vshrq_n_u8(hi,3);
            uint8x16_t g5=vandq_u8(vorrq_u8(vshlq_n_u8(vandq_u8(hi,vdupq_n_u8(7)),2),vshrq_n_u8(lo,6)),vdupq_n_u8(31));
            uint8x16_t b5=vandq_u8(vshrq_n_u8(lo,1),vdupq_n_u8(31));
            uint8x16_t r=vorrq_u8(vshlq_n_u8(r5,3),vshrq_n_u8(r5,2));
            uint8x16_t g=vorrq_u8(vshlq_n_u8(g5,3),vshrq_n_u8(g5,2));
            uint8x16_t b=vorrq_u8(vshlq_n_u8(b5,3),vshrq_n_u8(b5,2));
            (void)tbl;
            uint8x16_t a=vmvnq_u8(vceqq_u8(vandq_u8(lo,vdupq_n_u8(1)),vdupq_n_u8(0)));
            store4_16(dst+4*i,r,g,b,a);
        }
    }
}
#endif

static uint32_t seed=0x9e3779b9u;
static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed;}
static int show=1;
static int check(const char *name,const uint8_t *a,const uint8_t *b,size_t n){
    if(!memcmp(a,b,n)){if(show)printf("%s parity PASS (%zu bytes)\n",name,n);return 0;}
    for(size_t i=0;i<n;i++)if(a[i]!=b[i]){printf("%s MISMATCH at %zu: %u vs %u\n",name,i,a[i],b[i]);break;}
    return 1;
}
int main(void){
    init_lut5();
    enum{N=256};
    static uint8_t src[4096],out1[4*N],out2[4*N];
    uint16_t tlut[256]; for(int i=0;i<256;i++)tlut[i]=(uint16_t)rnd();
    int fail=0;
    for(int trial=0;trial<8;trial++){
        show=(trial==0);
        for(int i=0;i<(int)sizeof src;i++)src[i]=(uint8_t)rnd();
        memset(out1,0xAA,sizeof out1);memset(out2,0x55,sizeof out2);
        dec_rgba16_scalar(src,out1,N);
#ifdef __aarch64__
        dec_rgba16_neon(src,out2,N);
#else
        dec_rgba16_scalar(src,out2,N);
#endif
        fail+=check("rgba16",out1,out2,4*N);
        dec_ia4_scalar(src,out1,N);
#ifdef __aarch64__
        dec_ia4_neon(src,out2,N);
#else
        dec_ia4_scalar(src,out2,N);
#endif
        fail+=check("ia4",out1,out2,4*N);
        dec_ia8_scalar(src,out1,N);
#ifdef __aarch64__
        dec_ia8_neon(src,out2,N);
#else
        dec_ia8_scalar(src,out2,N);
#endif
        fail+=check("ia8",out1,out2,4*N);
        dec_ia16_scalar(src,out1,N);
#ifdef __aarch64__
        dec_ia16_neon(src,out2,N);
#else
        dec_ia16_scalar(src,out2,N);
#endif
        fail+=check("ia16",out1,out2,4*N);
        dec_i4_scalar(src,out1,N);
#ifdef __aarch64__
        dec_i4_neon(src,out2,N);
#else
        dec_i4_scalar(src,out2,N);
#endif
        fail+=check("i4",out1,out2,4*N);
        dec_i8_scalar(src,out1,N);
#ifdef __aarch64__
        dec_i8_neon(src,out2,N);
#else
        dec_i8_scalar(src,out2,N);
#endif
        fail+=check("i8",out1,out2,4*N);
        for(int ia=0;ia<2;ia++){
            uint8_t pal=(uint8_t)(trial*7);
            dec_ci4_scalar(src,tlut,pal,out1,N,ia);
#ifdef __aarch64__
            dec_ci4_neon(src,tlut,pal,out2,N,ia);
#else
            dec_ci4_scalar(src,tlut,pal,out2,N,ia);
#endif
            fail+=check(ia?"ci4-ia16":"ci4-rgb5",out1,out2,4*N);
        }
    }
    printf("TOTAL %s fail=%d\n",fail?"FAIL":"PASS",fail);
    return fail!=0;
}
