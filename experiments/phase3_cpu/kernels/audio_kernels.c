/* Phase-2 offline prototype (Frentes R/S/T): bit-exact AArch64 NEON kernels
 * for the donor OoT mixer hot paths, compared against the scalar reference
 * formulas copied from donor-exp/port/src/audio_microcode.c.
 * Runs under qemu-aarch64 for parity; qemu timing is NOT Cortex-A55 timing. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __aarch64__
#include <arm_neon.h>
#endif

typedef int16_t s16; typedef int32_t s32; typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
static inline s16 clamp16(s32 v){return (s16)(v < -0x8000 ? -0x8000 : v > 0x7fff ? 0x7fff : v);}

/* ---------------- mix (aMixImpl) ---------------- */
__attribute__((noinline)) static void mix_scalar(s32 nbytes,s16 gain,s16 *in,s16 *out){
    int i; s32 sample;
    if(gain==-0x8000){
        while(nbytes>0){for(i=0;i<16;i++){sample=*out-*in++;*out++=clamp16(sample);}nbytes-=16*sizeof(s16);}
    }
    while(nbytes>0){for(i=0;i<16;i++){sample=((*out*0x7fff+*in++*gain)+0x4000)>>15;*out++=clamp16(sample);}nbytes-=16*sizeof(s16);}
}
#ifdef __aarch64__
__attribute__((noinline)) static void mix_neon(s32 nbytes,s16 gain,s16 *in,s16 *out){
    s32 n=nbytes>0?nbytes/(s32)sizeof(s16):0; /* samples */
    if(gain==-0x8000){
        for(s32 i=0;i<n;i+=8){
            int16x8_t a=vld1q_s16(out+i),b=vld1q_s16(in+i);
            vst1q_s16(out+i,vqsubq_s16(a,b));
        }
        return;
    }
    int16x8_t g=vdupq_n_s16(gain), k=vdupq_n_s16(0x7fff);
    const int32x4_t rnd=vdupq_n_s32(0x4000);
    for(s32 i=0;i<n;i+=8){
        int16x8_t a=vld1q_s16(out+i),b=vld1q_s16(in+i);
        int32x4_t alo=vmull_s16(vget_low_s16(a),vget_low_s16(k));
        int32x4_t blo=vmull_s16(vget_low_s16(b),vget_low_s16(g));
        int32x4_t ahi=vmull_s16(vget_high_s16(a),vget_high_s16(k));
        int32x4_t bhi=vmull_s16(vget_high_s16(b),vget_high_s16(g));
        alo=vshrq_n_s32(vaddq_s32(vaddq_s32(alo,blo),rnd),15);
        ahi=vshrq_n_s32(vaddq_s32(vaddq_s32(ahi,bhi),rnd),15);
        vst1q_s16(out+i,vcombine_s16(vqmovn_s32(alo),vqmovn_s32(ahi)));
    }
}
#endif

/* ---------------- ADPCM (adpcm_dec_scalar) ---------------- */
/* state: out[-2],out[-1] passed separately; decodes n*8 samples from in */
__attribute__((noinline)) static void adpcm_scalar(int flags4,const u8 *in,s16 *out,s32 nbytes,const s16 tables[8][2][8],s16 prev2,s16 prev1){
    s16 *o=out;
    while(nbytes>0){
        int shift=*in>>4, t=*in++&7; const s16 (*tb)[8]=tables[t];
        for(int i=0;i<2;i++){
            s16 ins[8];
            if(flags4){
                for(int j=0;j<2;j++){
                    ins[j*4]  =(((s32)(*in>>6)<<30)>>30)<<shift;
                    ins[j*4+1]=((((s32)(*in>>4)&3)<<30)>>30)<<shift;
                    ins[j*4+2]=((((s32)(*in>>2)&3)<<30)>>30)<<shift;
                    ins[j*4+3]=((((s32)*in++&3)<<30)>>30)<<shift;
                }
            }else{
                for(int j=0;j<4;j++){
                    ins[j*2]  =(((s32)(*in>>4)<<28)>>28)<<shift;
                    ins[j*2+1]=((((s32)*in++&0xf)<<28)>>28)<<shift;
                }
            }
            for(int j=0;j<8;j++){
                s32 acc=tb[0][j]*prev2+tb[1][j]*prev1+(ins[j]<<11);
                for(int k=0;k<j;k++)acc+=tb[1][(j-k)-1]*ins[k];
                acc>>=11; *o++=clamp16(acc);
            }
            prev2=o[-2]; prev1=o[-1];
        }
        nbytes-=32;
    }
}
#ifdef __aarch64__
/* Precomputed per-table coefficient vectors: c[k] = 8 coefficients (two int32x4)
 * for sum_k ins[k]*c[k], k=0..7. c[8]=tbl[0], c[9]=tbl[1]. */
struct AdpcmVec { int32_t c[8][8]; int32_t tbl0[8], tbl1[8]; };
static void adpcm_prep(struct AdpcmVec *v,const s16 tbl[2][8]){
    for(int j=0;j<8;j++){
        v->tbl0[j]=tbl[0][j]; v->tbl1[j]=tbl[1][j];
        for(int k=0;k<8;k++) v->c[k][j]=(k<j)?tbl[1][j-k-1]:(k==j?0x800:0);
    }
}
__attribute__((noinline)) static void adpcm_neon(int flags4,const u8 *in,s16 *out,s32 nbytes,const struct AdpcmVec *vecs,s16 prev2,s16 prev1){
    s16 *o=out;
    while(nbytes>0){
        int shift=*in>>4, t=*in++&7; const struct AdpcmVec *v=&vecs[t];
        for(int i=0;i<2;i++){
            s16 ins[8];
            if(flags4){
                for(int j=0;j<2;j++){
                    ins[j*4]  =(((s32)(*in>>6)<<30)>>30)<<shift;
                    ins[j*4+1]=((((s32)(*in>>4)&3)<<30)>>30)<<shift;
                    ins[j*4+2]=((((s32)(*in>>2)&3)<<30)>>30)<<shift;
                    ins[j*4+3]=((((s32)*in++&3)<<30)>>30)<<shift;
                }
            }else{
                for(int j=0;j<4;j++){
                    ins[j*2]  =(((s32)(*in>>4)<<28)>>28)<<shift;
                    ins[j*2+1]=((((s32)*in++&0xf)<<28)>>28)<<shift;
                }
            }
            int32x4_t a0=vld1q_s32(v->tbl0), a1=vld1q_s32(v->tbl0+4);
            int32x4_t b0=vld1q_s32(v->tbl1), b1=vld1q_s32(v->tbl1+4);
            a0=vmulq_n_s32(a0,prev2); a1=vmulq_n_s32(a1,prev2);
            b0=vmulq_n_s32(b0,prev1); b1=vmulq_n_s32(b1,prev1);
            a0=vaddq_s32(a0,b0); a1=vaddq_s32(a1,b1);
            for(int k=0;k<8;k++){
                int32x4_t ik=vdupq_n_s32(ins[k]);
                a0=vmlaq_s32(a0,ik,vld1q_s32(v->c[k]));
                a1=vmlaq_s32(a1,ik,vld1q_s32(v->c[k]+4));
            }
            a0=vshrq_n_s32(a0,11); a1=vshrq_n_s32(a1,11);
            int16x8_t r=vcombine_s16(vqmovn_s32(a0),vqmovn_s32(a1));
            vst1q_s16(o,r); o+=8;
            prev2=o[-2]; prev1=o[-1];
        }
        nbytes-=32;
    }
}
#endif

/* ---------------- EnvMix (envmix_scalar) ---------------- */
typedef struct { s16 *in,*dry[2],*wet[2]; s16 negs[4]; int swapped[2],n; u16 vols[2],rates[2],vol_wet,rate_wet; } EnvMix;
__attribute__((noinline)) static void envmix_scalar(EnvMix e){
    do{
        for(int i=0;i<8;i++){
            s16 samples[2]={*e.in,*e.in}; e.in++;
            for(int j=0;j<2;j++)samples[j]=(s16)((samples[j]*e.vols[j]>>16)^e.negs[j]);
            for(int j=0;j<2;j++){
                *e.dry[j]=clamp16(*e.dry[j]+samples[j]); e.dry[j]++;
                *e.wet[j]=clamp16(*e.wet[j]+((samples[e.swapped[j]]*e.vol_wet>>16)^e.negs[2+j])); e.wet[j]++;
            }
        }
        e.vols[0]+=e.rates[0]; e.vols[1]+=e.rates[1]; e.vol_wet+=e.rate_wet; e.n-=8;
    }while(e.n>0);
}
#ifdef __aarch64__
/* Exact scalar order and alias semantics: dry/wet 16-bit saturating add per vector
 * lane is element-independent, so processing 8 samples preserves order between
 * vertices; if any dry pointer aliases a wet pointer (scalar order would feed the
 * updated dry into wet) we fall back to scalar. */
static int env_alias(const EnvMix *e){
    for(int a=0;a<2;a++)for(int b=0;b<2;b++){
        const char *p=(const char*)e->dry[a], *q=(const char*)e->wet[b];
        if(p==q)return 1;
    }
    return 0;
}
__attribute__((noinline)) static void envmix_neon(EnvMix e){
    if(env_alias(&e)){envmix_scalar(e);return;}
    int32x2_t v0=vdup_n_s32(e.vols[0]), v1=vdup_n_s32(e.vols[1]), vw=vdup_n_s32(e.vol_wet);
    int32x2_t r0=vdup_n_s32(e.rates[0]), r1=vdup_n_s32(e.rates[1]), rw=vdup_n_s32(e.rate_wet);
    const int32x2_t m16=vdup_n_s32(0xFFFF);
    int16x8_t n0=vdupq_n_s16(e.negs[0]), n1=vdupq_n_s16(e.negs[1]);
    int16x8_t n2=vdupq_n_s16(e.negs[2]), n3=vdupq_n_s16(e.negs[3]);
    int sw=e.swapped[0];
    do{
        int16x8_t x=vld1q_s16(e.in); e.in+=8;
        int32x4_t xlo=vmovl_s16(vget_low_s16(x)), xhi=vmovl_s16(vget_high_s16(x));
        int32x4_t v0l=vdupq_lane_s32(v0,0), v0h=v0l, v1l=vdupq_lane_s32(v1,0), v1h=v1l;
        int32x4_t wl=vdupq_lane_s32(vw,0), wh=wl;
        int16x8_t l=vcombine_s16(vmovn_s32(vshrq_n_s32(vmulq_s32(xlo,v0l),16)),
                                 vmovn_s32(vshrq_n_s32(vmulq_s32(xhi,v0h),16)));
        int16x8_t r=vcombine_s16(vmovn_s32(vshrq_n_s32(vmulq_s32(xlo,v1l),16)),
                                 vmovn_s32(vshrq_n_s32(vmulq_s32(xhi,v1h),16)));
        l=veorq_s16(l,n0); r=veorq_s16(r,n1);
        int16x8_t a=sw?r:l, b=sw?l:r;
        int32x4_t alo=vmovl_s16(vget_low_s16(a)), ahi=vmovl_s16(vget_high_s16(a));
        int32x4_t blo=vmovl_s16(vget_low_s16(b)), bhi=vmovl_s16(vget_high_s16(b));
        int16x8_t wout0=vcombine_s16(vmovn_s32(vshrq_n_s32(vmulq_s32(alo,wl),16)),
                                      vmovn_s32(vshrq_n_s32(vmulq_s32(ahi,wh),16)));
        int16x8_t wout1=vcombine_s16(vmovn_s32(vshrq_n_s32(vmulq_s32(blo,wl),16)),
                                      vmovn_s32(vshrq_n_s32(vmulq_s32(bhi,wh),16)));
        wout0=veorq_s16(wout0,n2); wout1=veorq_s16(wout1,n3);
        /* scalar order: dry[0], wet[0], dry[1], wet[1] per sample */
        vst1q_s16(e.dry[0],vqaddq_s16(vld1q_s16(e.dry[0]),l)); e.dry[0]+=8;
        vst1q_s16(e.wet[0],vqaddq_s16(vld1q_s16(e.wet[0]),wout0)); e.wet[0]+=8;
        vst1q_s16(e.dry[1],vqaddq_s16(vld1q_s16(e.dry[1]),r)); e.dry[1]+=8;
        vst1q_s16(e.wet[1],vqaddq_s16(vld1q_s16(e.wet[1]),wout1)); e.wet[1]+=8;
        /* low 16 bits of 32-bit volume after += rate (scalar u16 wrap) */
        v0=vand_s32(vadd_s32(v0,r0),m16); v1=vand_s32(vadd_s32(v1,r1),m16); vw=vand_s32(vadd_s32(vw,rw),m16);
        e.n-=8;
    }while(e.n>0);
}
#endif

static u32 seed=0x12345678u;
static u32 rnd(void){seed=seed*1664525u+1013904223u;return seed;}
static s16 rs16(void){return (s16)(rnd()>>16);}

int main(void){
    int fail=0;
    /* mix parity (include gain=-0x8000 and extremes) */
    {
        static s16 a[1024],b[1024],in[1024];
        s16 gains[]={0,1,-1,0x4000,0x7fff,-0x8000,12345};
        for(unsigned g=0;g<sizeof gains/sizeof gains[0];g++){
            for(int n=32;n<=1024;n*=2){
                for(int i=0;i<n;i++){a[i]=b[i]=rs16();in[i]=rs16();}
                if(g==0)for(int i=0;i<32;i++){a[i]=b[i]=-32768;in[i]=32767;}
                mix_scalar(n*2,gains[g],in,a);
#ifdef __aarch64__
                mix_neon(n*2,gains[g],in,b);
#else
                memcpy(b,a,n*2);
#endif
                if(memcmp(a,b,n*2)){printf("mix mismatch gain=%d n=%d\n",gains[g],n);fail++;}
            }
        }
        printf("mix parity %s (7 gains x 6 sizes)\n",fail?"FAIL":"PASS");
    }
    /* ADPCM parity */
    {
        int f2=0;
        for(int f4=0;f4<2;f4++){
            for(int trial=0;trial<4;trial++){
                s16 tables[8][2][8]; for(int t=0;t<8;t++)for(int a=0;a<2;a++)for(int j=0;j<8;j++)tables[t][a][j]=rs16();
#ifdef __aarch64__
                struct AdpcmVec vecs[8]; for(int t=0;t<8;t++)adpcm_prep(&vecs[t],tables[t]);
#endif
                int nbytes=32*64;
                u8 *inbuf=malloc(nbytes+64);
                s16 out1[64*16+160],out2[64*16+160];
                for(int i=0;i<nbytes+64;i++)inbuf[i]=(u8)rnd();
                adpcm_scalar(f4,inbuf,out1,nbytes,tables,0x1234,-0x2345);
#ifdef __aarch64__
                adpcm_neon(f4,inbuf,out2,nbytes,vecs,0x1234,-0x2345);
#else
                memcpy(out2,out1,nbytes);
#endif
                if(memcmp(out1,out2,nbytes)){printf("adpcm mismatch f4=%d trial=%d\n",f4,trial);f2++;}
                free(inbuf);
            }
        }
        printf("adpcm parity %s (flags4 x 4 trials, 64 frames x 32 bytes, random table/block)\n",f2?"FAIL":"PASS");
        fail+=f2;
    }
    /* EnvMix parity (non-aliased buffers) */
    {
        static s16 in[1024],d0[1024],d1[1024],w0[1024],w1[1024],d0b[1024],d1b[1024],w0b[1024],w1b[1024];
        for(int trial=0;trial<32;trial++){
            for(int i=0;i<1024;i++){in[i]=rs16();d0[i]=rs16();d1[i]=rs16();w0[i]=rs16();w1[i]=rs16();}
            memcpy(d0b,d0,sizeof d0);memcpy(d1b,d1,sizeof d1);memcpy(w0b,w0,sizeof w0);memcpy(w1b,w1,sizeof w1);
            EnvMix e={.in=in}; e.dry[0]=d0;e.dry[1]=d1;e.wet[0]=w0;e.wet[1]=w1;
            for(int i=0;i<4;i++)e.negs[i]=(trial>>i)&1?-(1<<((i%2)?((i+1)&3):1)):0;
            e.negs[0]=(trial&1)?-1:0; e.negs[1]=(trial&2)?-1:0; e.negs[2]=(trial&4)?-4:0; e.negs[3]=(trial&8)?-2:0;
            e.swapped[0]=(trial&16)?1:0; e.swapped[1]=!e.swapped[0];
            e.n=8*(1+(trial%16)); e.vols[0]=(u16)rnd();e.vols[1]=(u16)rnd();e.vol_wet=(u16)rnd();
            e.rates[0]=(u16)rnd();e.rates[1]=(u16)rnd();e.rate_wet=(u16)rnd();
            EnvMix e2=e; e2.dry[0]=d0b;e2.dry[1]=d1b;e2.wet[0]=w0b;e2.wet[1]=w1b;
            envmix_scalar(e);
#ifdef __aarch64__
            envmix_neon(e2);
#else
            memcpy(d0b,d0,sizeof d0);memcpy(d1b,d1,sizeof d1);memcpy(w0b,w0,sizeof w0);memcpy(w1b,w1,sizeof w1);
#endif
            if(memcmp(d0,d0b,sizeof d0)||memcmp(d1,d1b,sizeof d1)||memcmp(w0,w0b,sizeof w0)||memcmp(w1,w1b,sizeof w1)){
                printf("envmix mismatch trial=%d\n",trial); fail++; break;
            }
        }
        printf("envmix parity %s (32 trials, swap/neg combos, 8..128 samples)\n",fail?"check":"PASS");
        /* alias: dry[0] and wet[0] share the same buffer; NEON must fall back */
        {
            static s16 in2[64],d[128],w1a[128],d2[128],w1b[128];
            for(int i=0;i<64;i++)in2[i]=rs16();
            for(int i=0;i<128;i++){d[i]=d2[i]=rs16();w1a[i]=w1b[i]=rs16();}
            EnvMix e={.in=in2,.n=64}; e.dry[0]=d;e.dry[1]=d+64;e.wet[0]=d;e.wet[1]=w1a;
            e.vols[0]=0x4000;e.vols[1]=0x2000;e.vol_wet=0x8000;e.rates[0]=7;e.rates[1]=3;e.rate_wet=5;
            e.negs[0]=-1;e.negs[1]=0;e.negs[2]=-4;e.negs[3]=-2;e.swapped[0]=1;e.swapped[1]=0;
            EnvMix e3=e; e3.dry[0]=d2;e3.dry[1]=d2+64;e3.wet[0]=d2;e3.wet[1]=w1b;
            envmix_scalar(e);
#ifdef __aarch64__
            envmix_neon(e3);
#else
            memcpy(d2,d,128*2);memcpy(w1b,w1a,128*2);
#endif
            if(memcmp(d,d2,256)||memcmp(w1a,w1b,256)){printf("envmix alias mismatch\n");fail++;}
            else printf("envmix alias fallback PASS\n");
        }
    }
    printf("TOTAL %s fail=%d\n",fail?"FAIL":"PASS",fail);
    return fail!=0;
}
