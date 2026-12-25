#include "native_arena.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Trace {
    unsigned retires,copies;
    unsigned seq,copy_seq,retire_seq;
    void *last_retired,*last_dst;
    const void *last_src;
    size_t retired_bytes,copied_bytes;
};
static void retire(void *ctx,void *p,size_t n){
    struct Trace *t=ctx;assert(p&&n&&(n%RGDS_ARENA_ALIGN)==0);
    t->retires++;t->retire_seq=++t->seq;t->last_retired=p;t->retired_bytes=n;
}
static void track(void *ctx,void *dst,const void *src,size_t n){
    struct Trace *t=ctx;assert(dst&&src&&dst!=src&&n);
    t->copies++;t->copy_seq=++t->seq;t->last_dst=dst;t->last_src=src;t->copied_bytes=n;
}
static uint32_t rng=UINT32_C(0x748b4c23);
static uint32_t word(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static void filled(const unsigned char *p,unsigned n,unsigned char v){
    for(unsigned i=0;i<n;i++)assert(p[i]==v);
}
int main(void){
    enum {CAP=128*1024,SLOTS=64};
    struct RgdsArena a={0};
    unsigned char *storage=aligned_alloc(RGDS_ARENA_ALIGN,CAP);
    assert(storage);
    struct Trace trace={0};
    const struct RgdsArenaHooks hooks={retire,track,&trace};
    assert(!rgds_arena_init(&a,storage+1,CAP-16,&hooks));
    assert(!rgds_arena_init(&a,storage,15,&hooks));
    assert(rgds_arena_init(&a,storage,CAP,&hooks));
    assert(!rgds_arena_init(&a,storage,CAP,&hooks));
    unsigned start,max,avail,used;
    rgds_arena_stats(&a,&start,&avail,&used);
    assert(start==avail&&!used&&start==CAP-32);
    unsigned char *p=rgds_arena_alloc(&a,33),*q=rgds_arena_alloc(&a,65),*block=rgds_arena_alloc(&a,100);
    assert(p&&q&&block&&p==storage+32&&q==p+48+32);
    memset(p,0x42,48);
    assert(!rgds_arena_realloc(&a,p,UINT_MAX)&&!trace.seq);
    rgds_arena_free(&a,p+1);assert(!trace.seq);
    rgds_arena_free(&a,q);assert(trace.retires==1&&trace.retired_bytes==80);
    assert(rgds_arena_realloc(&a,p,96)==p&&!trace.copies);
    memset(p,0x42,96);
    unsigned char *new_p=rgds_arena_realloc(&a,p,4096);
    assert(new_p&&new_p!=p&&trace.copies==1&&trace.retires==2);
    assert(trace.copy_seq+1==trace.retire_seq&&trace.last_dst==new_p&&trace.last_src==p&&trace.last_retired==p&&trace.copied_bytes==96);
    filled(new_p,96,0x42);
    assert(rgds_arena_realloc(&a,new_p,64)==new_p);
    assert(trace.last_retired==new_p+64&&trace.retired_bytes==4032);
    filled(new_p,64,0x42);
    rgds_arena_free(&a,p);assert(trace.retires==3);
    rgds_arena_free(&a,new_p);rgds_arena_free(&a,block);
    rgds_arena_stats(&a,&max,&avail,&used);
    assert(max==start&&avail==start&&!used);
    /* Zero-sized ABI allocation is still a minimum-sized block. */
    p=rgds_arena_alloc(&a,0);assert(p&&((uintptr_t)p%16)==0);
    rgds_arena_free(&a,p);
    unsigned char *slots[SLOTS]={0},tag[SLOTS]={0};unsigned size[SLOTS]={0};
    for(unsigned step=0;step<12000;step++){
        unsigned i=word()%SLOTS,n=word()%2048+1,op=word()%4;
        if(!slots[i]){
            slots[i]=rgds_arena_alloc(&a,n);
            if(slots[i]){size[i]=n;tag[i]=(unsigned char)(i+step);memset(slots[i],tag[i],n);}
        }else{
            filled(slots[i],size[i],tag[i]);
            if(!op){rgds_arena_free(&a,slots[i]);slots[i]=NULL;size[i]=0;}
            else{
                unsigned char *next=rgds_arena_realloc(&a,slots[i],n);
                if(next){filled(next,n<size[i]?n:size[i],tag[i]);slots[i]=next;size[i]=n;memset(next,tag[i],n);}
                else filled(slots[i],size[i],tag[i]);
            }
        }
        rgds_arena_stats(&a,&max,&avail,&used);
        assert(max<=avail&&avail+used<=start);
        for(unsigned j=0;j<SLOTS;j++)if(slots[j]){
            assert(((uintptr_t)slots[j]&15)==0&&slots[j]>=storage&&slots[j]+size[j]<=storage+CAP);
            if(!(step%64)||j==i)filled(slots[j],size[j],tag[j]);
            if(j!=i&&slots[i]){
                assert(slots[i]+size[i]<=slots[j]||slots[j]+size[j]<=slots[i]);
            }
        }
    }
    for(unsigned i=0;i<SLOTS;i++)rgds_arena_free(&a,slots[i]);
    rgds_arena_stats(&a,&max,&avail,&used);assert(max==start&&avail==start&&!used);
    /* Long-lived transition churn: vary grow/shrink sizes, inject a failed
     * oversized realloc after each cycle, and prove the live allocation
     * remains intact and the arena fully coalesces before the next cycle. */
    for(unsigned step=0;step<12000;step++){
        unsigned initial=1+(step*37u)%2048u;
        unsigned grown=initial+1+(step*83u)%8192u;
        unsigned shrunk=1+(step*19u)%initial;
        unsigned char value=(unsigned char)(step*29u);
        p=rgds_arena_alloc(&a,initial);assert(p);
        memset(p,value,initial);
        unsigned char *grown_p=rgds_arena_realloc(&a,p,grown);assert(grown_p);
        filled(grown_p,initial,value);
        memset(grown_p,value,grown);
        unsigned char *small_p=rgds_arena_realloc(&a,grown_p,shrunk);assert(small_p);
        filled(small_p,shrunk,value);
        assert(!rgds_arena_realloc(&a,small_p,UINT_MAX));
        filled(small_p,shrunk,value);
        rgds_arena_free(&a,small_p);
        rgds_arena_stats(&a,&max,&avail,&used);
        assert(max==start&&avail==start&&!used);
    }
    rgds_arena_reset(&a);assert(!a.first&&!a.capacity&&!rgds_arena_alloc(&a,1));
    rgds_arena_stats(&a,&max,&avail,&used);assert(!max&&!avail&&!used);
    assert(rgds_arena_init(&a,storage,CAP,NULL));
    p=rgds_arena_alloc(&a,128);assert(p);rgds_arena_free(&a,p);
    rgds_arena_reset(&a);free(storage);
    puts("PASS: native arena isolation, texture hook ordering, realloc/rollback, 12000 mixed operations and 12000 transition cycles");
    return 0;
}
