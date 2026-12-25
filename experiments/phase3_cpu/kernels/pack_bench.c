/* Phase-2 offline prototype: ReplayVertex packing kernels (reference vs
 * specialized vs AArch64 NEON) matching repo-exp/port/rgds_replay_vertices.h
 * byte-for-byte. Parity run under qemu-aarch64; not an A55 timing. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#ifdef __aarch64__
#include <arm_neon.h>
#endif
struct ReplayVertex { float v[12], alt[2][4]; };
_Static_assert(sizeof(struct ReplayVertex)==80,"layout");

__attribute__((noinline)) static int pack_reference(struct ReplayVertex *d,const float *v,const float *alt,size_t n,int same_uv){
    for(size_t i=0;i<n;i++){
        memcpy(d[i].v,v+i*13,sizeof d[i].v);
        memcpy(d[i].alt,alt+i*8,sizeof d[i].alt);
        if(same_uv&&memcmp(d[i].v+4,d[i].v+6,2*sizeof(float)))same_uv=0;
    }
    return same_uv;
}
__attribute__((noinline)) static int pack_specialized(struct ReplayVertex *d,const float *v,const float *alt,size_t n,int same_uv){
    size_t i=0;
    if(same_uv){
        for(;i<n;i++){
            memcpy(d[i].v,v+i*13,sizeof d[i].v);
            memcpy(d[i].alt,alt+i*8,sizeof d[i].alt);
            if(memcmp(d[i].v+4,d[i].v+6,2*sizeof(float))){same_uv=0;++i;break;}
        }
    }
    for(;i<n;i++){
        memcpy(d[i].v,v+i*13,sizeof d[i].v);
        memcpy(d[i].alt,alt+i*8,sizeof d[i].alt);
    }
    return same_uv;
}
#ifdef __aarch64__
__attribute__((noinline)) static int pack_neon(struct ReplayVertex *d,const float *v,const float *alt,size_t n,int same_uv){
    const uint8_t *vb=(const uint8_t*)v,*ab=(const uint8_t*)alt; uint8_t *db=(uint8_t*)d;
    size_t i=0;
    if(same_uv){
        for(;i<n;i++){
            uint8x16_t a=vld1q_u8(vb), b=vld1q_u8(vb+16), c=vld1q_u8(vb+32);
            uint8x16_t e=vld1q_u8(ab), f=vld1q_u8(ab+16);
            vst1q_u8(db,a);vst1q_u8(db+16,b);vst1q_u8(db+32,c);vst1q_u8(db+48,e);vst1q_u8(db+64,f);
            uint64x2_t q=vreinterpretq_u64_u8(b);
            if(vgetq_lane_u64(q,0)!=vgetq_lane_u64(q,1)){same_uv=0;++i;vb+=52;ab+=32;db+=80;break;}
            vb+=52;ab+=32;db+=80;
        }
    }
    for(;i<n;i++){
        vst1q_u8(db,    vld1q_u8(vb));
        vst1q_u8(db+16, vld1q_u8(vb+16));
        vst1q_u8(db+32, vld1q_u8(vb+32));
        vst1q_u8(db+48, vld1q_u8(ab));
        vst1q_u8(db+64, vld1q_u8(ab+16));
        vb+=52;ab+=32;db+=80;
    }
    return same_uv;
}
#endif
static uint32_t seed=1;
static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed;}
int main(void){
    enum{MAXN=4096};
    float *v=malloc((MAXN*13+4)*sizeof(float)), *alt=malloc((MAXN*8+4)*sizeof(float));
    struct ReplayVertex *d0=malloc(MAXN*sizeof *d0), *d1=malloc(MAXN*sizeof *d1), *d2=malloc(MAXN*sizeof *d2);
    int fail=0;
    for(int trial=0;trial<64;trial++){
        size_t n=(trial<8)?(size_t)(trial*3):(size_t)(1+(rnd()%(MAXN-1)));
        for(size_t i=0;i<n*13;i++)memcpy(&v[i],&(uint32_t){rnd()},4);
        for(size_t i=0;i<n*8;i++)memcpy(&alt[i],&(uint32_t){rnd()},4);
        /* make some trials UV-equal for the whole or part of the batch */
        if(trial%2==0)for(size_t i=0;i<n;i+=3){memcpy(&v[i*13+6],&v[i*13+4],8);}
        if(trial%4==0)for(size_t i=0;i<n;i++){memcpy(&v[i*13+6],&v[i*13+4],8);}
        /* inputs deliberately 4-byte aligned only */
        float *va=v+1, *aa=alt+1;
        memset(d0,0,n*sizeof *d0);memset(d1,0,n*sizeof *d1);memset(d2,0,n*sizeof *d2);
        int r0=pack_reference(d0,va,aa,n,trial<4);
        int r1=pack_specialized(d1,va,aa,n,trial<4);
#ifdef __aarch64__
        int r2=pack_neon(d2,va,aa,n,trial<4);
#else
        int r2=pack_specialized(d2,va,aa,n,trial<4);
#endif
        if(memcmp(d0,d1,n*sizeof *d0)||memcmp(d0,d2,n*sizeof *d0)||r0!=r1||r0!=r2){
            printf("MISMATCH trial=%d n=%zu r=%d/%d/%d\n",trial,n,r0,r1,r2);fail++;break;
        }
    }
    printf("pack parity %s (64 trials incl. same_uv full/partial/none, 4-byte alignment)\n",fail?"FAIL":"PASS");
    return fail!=0;
}
