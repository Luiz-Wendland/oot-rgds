#include "../port/native_lowmem.h"
#include <assert.h>
#include <stdint.h>
#include <limits.h>
#include <string.h>
#include <stdio.h>
extern void *SystemArena_Malloc(unsigned int);
extern void *SystemArena_Calloc(unsigned int,unsigned int);
extern void *SystemArena_Realloc(void*,unsigned int);
extern void SystemArena_Free(void*);
extern void SystemArena_GetSizes(unsigned int*,unsigned int*,unsigned int*);
extern void SysCfb_Init(int);
extern void SysCfb_Reset(void);
extern void *SysCfb_GetFbPtr(int);
extern void *SysCfb_GetFbEnd(void);
#ifdef PORT_RGDS_REPACKED_ASSETS
/* Observe production hooks without linking a GPU into this arena test.
 * The donor renderer fixture separately checks overlapping cache eviction. */
static void *forgot_ptr;
static size_t forgot_len;
static unsigned forget_count,evict_count,copy_count;
void PortRgds_ForgetTextureRange(void *p,size_t n){
    forgot_ptr=p;forgot_len=n;forget_count++;
}
void gfx_texture_cache_invalidate_range(const void *p,uint32_t n){
    assert(p==forgot_ptr&&n==forgot_len&&n>0);
    evict_count++;
}
void PortRgds_TrackTextureCopy(void *dst,const void *src,size_t n){
    assert(dst!=src&&n>0);copy_count++;
}
static void test_texture_lifetime(void){
    unsigned char *p=PortRgds_LowAlloc(128);
    assert(p);unsigned n=evict_count;
    assert(PortRgds_LowRealloc(p,64)==p);
    assert(evict_count==n+1&&forgot_ptr==p+64&&forgot_len==64);
    n=evict_count;
    assert(PortRgds_LowRealloc(p,64)==p&&evict_count==n);
    PortRgds_LowFree(p);
    assert(evict_count==n+1&&forgot_ptr==p&&forgot_len==64);
    unsigned char *q=PortRgds_LowAlloc(128);
    assert(q==p); /* same address, different owner */
    unsigned char *guard=PortRgds_LowAlloc(128);assert(guard);
    memset(q,0x5a,128);
    unsigned copies=copy_count;n=evict_count;
    unsigned char *moved=PortRgds_LowRealloc(q,4096);
    assert(moved&&moved!=q&&moved[127]==0x5a);
    assert(copy_count==copies+1&&evict_count==n+1&&forgot_ptr==q&&forgot_len==128);
    PortRgds_LowFree(guard);PortRgds_LowFree(moved);
    assert(evict_count==forget_count);
    puts("PASS: native arena texture retirement on shrink, free, address reuse and moving realloc");
}
#endif
static int low(const void *p) { return (uintptr_t)p>=0x40000000u && (uintptr_t)p<0x60000000u; }
int main(void) {
    unsigned int initial, largest, avail, used;
    assert(PortRgds_LowInit());
    SystemArena_GetSizes(&initial,&avail,&used);
    assert(initial==avail && used==0);
    unsigned char *p=SystemArena_Calloc(64,2);
    assert(low(p) && !p[0] && !p[127]);
    memset(p,0xa1,128);
    assert(!SystemArena_Calloc(UINT_MAX,4));
    assert(!SystemArena_Realloc(p,UINT_MAX) && p[127]==0xa1);
    SysCfb_Init(0);
    assert(low(SysCfb_GetFbPtr(0)) && low(SysCfb_GetFbPtr(1)));
    assert((uintptr_t)SysCfb_GetFbPtr(1)-(uintptr_t)SysCfb_GetFbPtr(0)==320u*240u*4u);
    assert((uintptr_t)SysCfb_GetFbEnd()-(uintptr_t)SysCfb_GetFbPtr(1)==320u*240u*4u);
    memset(SysCfb_GetFbPtr(0),0x55,320u*240u*4u*2u);
    void *fb=SysCfb_GetFbPtr(0);
    SystemArena_Free(fb);
    SysCfb_Init(0);
    assert(SysCfb_GetFbPtr(0)==fb && *(unsigned char*)fb==0x55);
    void *fresh=SystemArena_Realloc(fb,16);
    assert(fresh && fresh!=fb);
    SystemArena_Free(fresh);
    SystemArena_Free(fresh);
    unsigned char *q=SystemArena_Realloc(p,8192);
    assert(low(q) && q[127]==0xa1);
    SystemArena_Free(q);
    SysCfb_Reset();
    assert(!SysCfb_GetFbPtr(0) && !SysCfb_GetFbPtr(1) && !SysCfb_GetFbEnd());
    SystemArena_GetSizes(&largest,&avail,&used);
    assert(largest==initial && avail==initial && used==0);
#ifdef PORT_RGDS_REPACKED_ASSETS
    test_texture_lifetime();
#endif
    PortRgds_LowShutdown();
    puts("PASS: native SystemArena and SysCfb allocation/reallocation ABI");
    return 0;
}
