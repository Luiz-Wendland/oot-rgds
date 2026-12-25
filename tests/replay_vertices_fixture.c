#define _POSIX_C_SOURCE 200809L
#include "rgds_replay_vertices.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define MAX_N 3072u
static float vstore[MAX_N*13+4],astore[MAX_N*8+4];
static struct ReplayVertex out_a[MAX_N+2],out_b[MAX_N+2];
static uint32_t seed=UINT32_C(0x76123ace);
static uint32_t word(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static void bits(float *p,uint32_t x){memcpy(p,&x,sizeof x);}
static void generate(float *v,float *alt,size_t n,int mismatch){
    for(size_t i=0;i<n;i++){
        for(unsigned j=0;j<13;j++)bits(v+i*13+j,word());
        for(unsigned j=0;j<8;j++)bits(alt+i*8+j,word());
        memcpy(v+i*13+6,v+i*13+4,8);
    }
    if(mismatch>=0){
        uint32_t x;memcpy(&x,v+(size_t)mismatch*13+6,4);
        bits(v+(size_t)mismatch*13+6,x^1u);
    }
}
/* Independent raw-byte oracle, including NaNs, signed zeros and the
 * discarded donor stereo word. Guard entire output around each write. */
static void verify(size_t n,int eligible,int mismatch,unsigned vo,unsigned ao){
    float *v=vstore+vo,*alt=astore+ao;
    generate(v,alt,n,mismatch);
    memset(out_a,0xa5,sizeof out_a);memset(out_b,0xa5,sizeof out_b);
    int want=eligible&&mismatch<0;
    int a=rgds_pack_reference(out_a+1,v,alt,n,eligible);
    int b=rgds_pack_specialized(out_b+1,v,alt,n,eligible);
    assert(a==want&&b==want&&!memcmp(out_a,out_b,sizeof out_a));
    for(size_t i=0;i<n;i++){
        assert(!memcmp(out_b[i+1].v,v+i*13,48));
        assert(!memcmp(out_b[i+1].alt,alt+i*8,32));
    }
    for(size_t i=0;i<sizeof out_b[0];i++){
        assert(((unsigned char*)out_b)[i]==0xa5);
        assert(((unsigned char*)&out_b[n+1])[i]==0xa5);
    }
    assert(rgds_pack_vertices(out_a+1,v,alt,n,eligible)==want);
    assert(!memcmp(out_a,out_b,sizeof out_a));
}
/* The wrappers share the same ABI and call boundary. GCC/Clang do not
 * inline them into the timing harness. Only synthetic CPU time is measured. */
#if defined(__GNUC__)
#define NOINLINE __attribute__((noinline))
#else
#define NOINLINE
#endif
static NOINLINE int ref(struct ReplayVertex *d,const float *v,const float *alt,size_t n,int same){return rgds_pack_reference(d,v,alt,n,same);}
static NOINLINE int candidate(struct ReplayVertex *d,const float *v,const float *alt,size_t n,int same){return rgds_pack_specialized(d,v,alt,n,same);}
typedef int (*Kernel)(struct ReplayVertex*,const float*,const float*,size_t,int);
static volatile uint64_t sink;
static uint64_t clock_ns(void){struct timespec t;assert(!clock_gettime(CLOCK_MONOTONIC,&t));return (uint64_t)t.tv_sec*1000000000u+t.tv_nsec;}
static double timed(Kernel k,size_t n,int same,unsigned rounds){
    uint64_t before=clock_ns(),sum=0;
    for(unsigned r=0;r<rounds;r++){
        sum+=(unsigned)k(out_a+1,vstore+1,astore+1,n,same);
        sum+=((unsigned char*)&out_a[1+r%n])[r%80];
    }
    uint64_t end=clock_ns();sink+=sum;
    return (double)(end-before)/((double)n*rounds);
}
static double median(double *v){for(unsigned i=1;i<7;i++){double x=v[i];unsigned j=i;while(j&&v[j-1]>x){v[j]=v[j-1];j--;}v[j]=x;}return v[3];}
static void benchmark(void){
    const size_t sizes[]={3,6,24,96,384,1023,3072};
    puts("vertices,case,reference_ns_per_vertex,candidate_ns_per_vertex,ratio_candidate_over_reference");
    for(unsigned i=0;i<sizeof sizes/sizeof sizes[0];i++)for(int mode=0;mode<4;mode++){
        size_t n=sizes[i];int mismatch=mode==0?-1:mode==1?0:mode==2?(int)(n/2):-1;
        generate(vstore+1,astore+1,n,mismatch);
        unsigned rounds=(unsigned)(3000000/n);double a[7],b[7];
        (void)timed(ref,n,mode!=0,100);(void)timed(candidate,n,mode!=0,100);
        for(unsigned t=0;t<7;t++){
            if(t&1){b[t]=timed(candidate,n,mode!=0,rounds);a[t]=timed(ref,n,mode!=0,rounds);}
            else{a[t]=timed(ref,n,mode!=0,rounds);b[t]=timed(candidate,n,mode!=0,rounds);}
        }
        double x=median(a),y=median(b);
        printf("%zu,%s,%.4f,%.4f,%.4f\n",n,(const char*[]){"ineligible","first_mismatch","mid_mismatch","all_equal"}[mode],x,y,y/x);
    }
}
int main(int argc,char **argv){
    const size_t sizes[]={0,1,2,3,6,15,16,17,24,63,64,65,96,255,256,257,1023,3072};
    unsigned cases=0;
    for(unsigned i=0;i<sizeof sizes/sizeof sizes[0];i++)for(unsigned vo=0;vo<4;vo++)for(unsigned ao=0;ao<4;ao++){
        size_t n=sizes[i];
        verify(n,0,-1,vo,ao);verify(n,1,-1,vo,ao);cases+=2;
        if(n){verify(n,1,0,vo,ao);verify(n,1,(int)(n/2),vo,ao);verify(n,1,(int)(n-1),vo,ao);cases+=3;}
    }
    fprintf(stderr,"PASS: %u raw vertex cases, guarded output and selected policy=%d\n",cases,RGDS_P6_VERTEX_PACK);
    if(argc==2&&!strcmp(argv[1],"--bench"))benchmark();
    else assert(argc==1);
    return 0;
}
