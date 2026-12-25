/* Phase-2 offline prototype: audio command range validation.
 * Compares the repo's per-task refresh_ranges()/linear scan with a cached
 * once-per-boot range table + binary search, and an optional exact static
 * fast-path for a registered arena heap (validated against the cached table
 * at init/invalidation). Runs on host x86-64 and qemu-aarch64; host timings
 * characterize the mechanism only, not Cortex-A55. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>

struct Range{uint64_t a,b;};
static struct Range ranges[256];
static unsigned nranges;
static int refresh_ranges_original(void){
    FILE *f=fopen("/proc/self/maps","r");
    char line[512];nranges=0;
    if(!f)return 0;
    while(fgets(line,sizeof line,f)){
        unsigned long long a,b;char perm[5]={0};
        if(sscanf(line,"%llx-%llx %4s",&a,&b,perm)!=3||perm[0]!='r'||perm[1]!='w'||a>=0x80000000ULL)continue;
        if(b>0x80000000ULL)b=0x80000000ULL;
        if(a>=b)continue;
        if(nranges==sizeof ranges/sizeof ranges[0]){fclose(f);nranges=0;return 0;}
        ranges[nranges++]=(struct Range){a,b};
    }
    int ok=!ferror(f);fclose(f);return ok&&nranges;
}
static int range_ok_linear(uint32_t addr,uint32_t len){
    uint64_t end=(uint64_t)addr+len;
    if(addr<0x10000000u||end>0x80000000ULL)return 0;
    for(unsigned i=0;i<nranges;i++)if(addr>=ranges[i].a&&end<=ranges[i].b)return 1;
    return 0;
}
/* ---- cached variant ---- */
static struct Range cranges[256];
static unsigned cnranges, ccache_ready;
static int cmp_range(const void *a,const void *b){
    const struct Range *x=a,*y=b;return x->a<y->a?-1:x->a>y->a?1:x->b<y->b?-1:x->b>y->b?1:0;
}
static int refresh_ranges_cached(void){
    /* parse once; same parser as original (a production version would sort/dedup once) */
    if(!refresh_ranges_original())return 0;
    memcpy(cranges,ranges,nranges*sizeof ranges[0]);cnranges=nranges;
    qsort(cranges,cnranges,sizeof cranges[0],cmp_range);
    ccache_ready=1;return 1;
}
static int range_ok_cached(uint32_t addr,uint32_t len){
    uint64_t end=(uint64_t)addr+len;
    if(addr<0x10000000u||end>0x80000000ULL)return 0;
    unsigned lo=0,hi=cnranges;
    while(lo<hi){unsigned mid=(lo+hi)>>1;if(cranges[mid].a<=addr)lo=mid+1;else hi=mid;}
    if(!lo)return 0;
    const struct Range *r=&cranges[lo-1];
    return addr>=r->a&&end<=r->b;
}
/* audio heap fast path: an exact region validated against the cached table */
static uint64_t heap_a,heap_b;static int heap_ready;
static int register_heap(uint64_t a,uint64_t b){
    if(!ccache_ready||b<=a)return 0;
    for(unsigned i=0;i<cnranges;i++)if(a>=cranges[i].a&&b<=cranges[i].b){heap_a=a;heap_b=b;heap_ready=1;return 1;}
    return 0;
}
static inline int range_ok_fast(uint32_t addr,uint32_t len){
    uint64_t end=(uint64_t)addr+len;
    if(heap_ready&&addr>=heap_a&&end<=heap_b)return 1;
    return range_ok_cached(addr,len);
}
static uint64_t ns(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ull+t.tv_nsec;}
static uint32_t rnd_s=7;static uint32_t rnd(void){rnd_s=rnd_s*1664525u+1013904223u;return rnd_s;}
int main(int argc,char **argv){
    void *arena=mmap((void*)0x40000000ull,0x40000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    if(arena==MAP_FAILED)printf("note: 0x40000000 mmap unavailable\n");
    int parsed=refresh_ranges_original();
    printf("maps_ranges=%u parsed=%d\n",nranges,parsed);
    if(!refresh_ranges_cached()){printf("cache init failed\n");return 1;}
    /* register a synthetic heap inside the first mapped RW range if large enough; otherwise skip fast-path check */
    int have_heap=0;
    for(unsigned i=0;i<cnranges;i++){
        uint64_t a=cranges[i].a,b=cranges[i].b;
        if(a>=0x40000000ull&&b-a>=0x40000){have_heap=register_heap(a,a+0x38000);break;}
    }
    if(!have_heap)printf("note: no low-address RW mapping in this process; heap fast path not exercised\n");
    /* exhaustive+random parity vs original (original ranges still loaded) */
    int bad=0;
    for(int t=0;t<200000;t++){
        uint32_t addr;
        if(t<10000)addr=0x10000000u+(uint32_t)(t<<12);
        else if(t<20000&&cnranges)addr=(uint32_t)(cranges[t%cnranges].a+(t%17));
        else addr=rnd()&0x7fffffffu;
        uint32_t len=(rnd()%4096)+1;
        int a=range_ok_linear(addr,len);
        int b=range_ok_cached(addr,len);
        int c=range_ok_fast(addr,len);
        if(a!=b||a!=c){bad++;if(bad<5)printf("mismatch addr=%x len=%u lin=%d cached=%d fast=%d\n",addr,len,a,b,c);}
    }
    printf("parity linear=cached=fast %s (%d mismatches/200000)\n",bad?"FAIL":"PASS",bad);
    /* throughput characterization (host x86-64; not A55) */
    const int N=2000;
    uint64_t t0=ns();
    unsigned acc=0;
    for(int i=0;i<N;i++){refresh_ranges_original();acc+=range_ok_linear(0x40000000u+i,64);}
    uint64_t t1=ns();
    for(int i=0;i<N;i++)acc+=range_ok_cached(0x40000000u+i,64);
    uint64_t t2=ns();
    for(int i=0;i<N;i++)acc+=range_ok_fast(0x40000000u+i,64);
    uint64_t t3=ns();
    printf("host_bench maps_reparse+linear=%.1f ns/task cached_lookup=%.1f ns fast_lookup=%.1f ns (checksum %u)\n",
        (double)(t1-t0)/N,(double)(t2-t1)/N,(double)(t3-t2)/N,acc);
    if(argc>1&&!strcmp(argv[1],"--bench-fast")){
        uint64_t t4=ns();
        for(int i=0;i<1000000;i++)acc+=range_ok_fast((uint32_t)(0x40000000u+(rnd()&0x3ffff)),64);
        uint64_t t5=ns();
        printf("host_bench fast_only_mixed=%.2f ns/lookup (checksum %u)\n",(double)(t5-t4)/1000000,acc);
    }
    return bad!=0;
}
