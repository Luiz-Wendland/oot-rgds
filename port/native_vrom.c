/* Native VROM copy contract. The generated tables are sorted, disjoint,
 * and share the exact row order. No allocation or full-table scan per DMA. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "native_texture_order.h"
typedef struct { void* romStart; void* romEnd; void* native; } VromMapEntry;
typedef struct { uintptr_t start,end; unsigned changed; } RgdsVromRange;
extern VromMapEntry gVromMap[];
extern unsigned int gVromMapCount;
extern const RgdsVromRange gRgdsVromRanges[],gRgdsRetiredVrom[];
extern const unsigned int gRgdsRetiredVromCount;
/* Find the first range ending after the requested start. */
static unsigned candidate(const RgdsVromRange *r,unsigned count,uintptr_t start){
    unsigned lo=0,hi=count;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        if(r[mid].end<=start)lo=mid+1;else hi=mid;
    }
    return lo;
}
/* Exact linked counterpart of a DMA'd scene/room group. Partial,
 * retired or unclaimed addresses are never interpreted as native pointers. */
const void *PortRgds_MappedFileBase(uintptr_t start,uint32_t size){
    if(!size||start>UINTPTR_MAX-size)return NULL;
    uintptr_t end=start+size;
    unsigned i=candidate(gRgdsRetiredVrom,gRgdsRetiredVromCount,start);
    if(i<gRgdsRetiredVromCount&&gRgdsRetiredVrom[i].start<end)return NULL;
    i=candidate(gRgdsVromRanges,gVromMapCount,start);
    if(i==gVromMapCount||gRgdsVromRanges[i].start!=start||gRgdsVromRanges[i].end!=end)return NULL;
    const VromMapEntry *m=&gVromMap[i];
    if((uintptr_t)m->romStart!=start||(uintptr_t)m->romEnd!=end||!m->native)return NULL;
    return m->native;
}
/* 1: completed mapped copy; 0: wholly unclaimed raw ROM range;
 * -1: invalid, retired, crossing a map boundary or unaudited partial read.
 * Callers may use raw ROM only on exactly 0. */
int PortRgds_CopyMappedVrom(void *dst,uintptr_t start,uint32_t size){
    if(!size)return 1;
    if(!dst||start>UINTPTR_MAX-size)return -1;
    uintptr_t end=start+size;
    unsigned i=candidate(gRgdsRetiredVrom,gRgdsRetiredVromCount,start);
    if(i<gRgdsRetiredVromCount&&gRgdsRetiredVrom[i].start<end)return -1;
    i=candidate(gRgdsVromRanges,gVromMapCount,start);
    if(i==gVromMapCount||gRgdsVromRanges[i].start>=end)return 0;
    const RgdsVromRange *r=&gRgdsVromRanges[i];
    const VromMapEntry *m=&gVromMap[i];
    if(start<r->start||end>r->end||!m->native||
       (uintptr_t)m->romStart!=r->start||(uintptr_t)m->romEnd!=r->end)return -1;
    if(r->changed&&(start!=r->start||end!=r->end))return -1;
    const unsigned char *src=(const unsigned char*)m->native+(start-r->start);
    PortRgds_TrackTextureCopy(dst,src,size);
    memcpy(dst,src,size);
    return 1;
}

/* Preserve the byte-order type when DMA copies a grouped native asset.
 * Only u32 exceptions need records. The normal donor representation is u64.
 * Direct symbol ranges come from the pinned donor's generated inventory.
 * Copies are disjoint sorted half-open intervals, with overwrite splitting. */
#include "native_texture_order.h"
#include "port_u32_assets.h"
#include <stdlib.h>
#include <stdio.h>
typedef struct {uintptr_t begin,end;} TextureRange;
static TextureRange copies[2048];
static size_t copy_count;
/* Pinned donor has 86 weak static u32 asset entries. Index only linked
 * ranges once, rather than scanning the inventory for every texture/DMA. */
static TextureRange direct[256];
static size_t direct_count;
static int direct_ready;
static void texture_range_error(void){
    fputs("[native-texture] invalid or exhausted u32 range inventory\n",stderr);
    abort();
}
static size_t texture_candidate(const TextureRange *ranges,size_t count,uintptr_t a){
    size_t lo=0,hi=count;
    while(lo<hi){
        size_t m=lo+(hi-lo)/2;
        if(ranges[m].end<=a)lo=m+1;else hi=m;
    }
    return lo;
}
static int compare_ranges(const void *a,const void *b){
    const TextureRange *x=a,*y=b;
    return (x->begin>y->begin)-(x->begin<y->begin);
}
static void index_direct_ranges(void){
    if(direct_ready)return;
    if(gPortU32AssetCount<0||(size_t)gPortU32AssetCount>sizeof direct/sizeof direct[0])
        texture_range_error();
    for(int i=0;i<gPortU32AssetCount;i++){
        uintptr_t b=(uintptr_t)gPortU32Assets[i].addr;
        size_t n=gPortU32Assets[i].size;
        if(!b||!n)continue;
        if(n>UINTPTR_MAX-b)texture_range_error();
        direct[direct_count++]=(TextureRange){b,b+n};
    }
    qsort(direct,direct_count,sizeof direct[0],compare_ranges);
    size_t used=0;
    for(size_t i=0;i<direct_count;i++){
        TextureRange t=direct[i];
        if(used&&t.begin<=direct[used-1].end){
            if(t.end>direct[used-1].end)direct[used-1].end=t.end;
        }else direct[used++]=t;
    }
    direct_count=used;direct_ready=1;
}
static void insert_texture_range(uintptr_t b,uintptr_t e){
    if(b>=e)return;
    size_t i=0;
    while(i<copy_count&&copies[i].end<b)i++;
    size_t j=i;
    while(j<copy_count&&copies[j].begin<=e){
        if(copies[j].begin<b)b=copies[j].begin;
        if(copies[j].end>e)e=copies[j].end;
        j++;
    }
    if(i==j&&copy_count==sizeof copies/sizeof copies[0])texture_range_error();
    memmove(copies+i+1,copies+j,(copy_count-j)*sizeof copies[0]);
    copies[i]=(TextureRange){b,e};
    copy_count=copy_count-(j-i)+1;
}
void PortRgds_ForgetTextureRange(void *p,size_t n){
    uintptr_t b=(uintptr_t)p;
    if(!n)return;
    if(n>UINTPTR_MAX-b)texture_range_error();
    uintptr_t e=b+n;
    for(size_t i=texture_candidate(copies,copy_count,b);i<copy_count;){
        TextureRange a=copies[i];
        if(a.end<=b){i++;continue;}
        if(a.begin>=e)break;
        if(a.begin<b&&a.end>e){
            copies[i].end=b;
            insert_texture_range(e,a.end);
            break;
        }
        if(a.begin<b){copies[i++].end=b;continue;}
        if(a.end>e){copies[i].begin=e;break;}
        memmove(copies+i,copies+i+1,(--copy_count-i)*sizeof copies[0]);
    }
}
uintptr_t PortRgds_TextureSwizzle(const void *p){
    uintptr_t a=(uintptr_t)p;
    size_t i=texture_candidate(copies,copy_count,a);
    if(i<copy_count&&copies[i].begin<=a)return 3;
    index_direct_ranges();
    i=texture_candidate(direct,direct_count,a);
    return i<direct_count&&direct[i].begin<=a?3:7;
}
void PortRgds_TrackTextureCopy(void *dst,const void *src,size_t n){
    uintptr_t d=(uintptr_t)dst,s=(uintptr_t)src;
    if(!n||d==s)return;
    if(n>UINTPTR_MAX-d||n>UINTPTR_MAX-s)texture_range_error();
    /* Mapped VROM and arena realloc both copy disjoint memory. */
    if(d<s+n&&s<d+n)texture_range_error();
    PortRgds_ForgetTextureRange(dst,n);
    /* Snapshot source aliases before inserting new intervals. */
    TextureRange inherited[2048];size_t count=0;
    for(size_t i=texture_candidate(copies,copy_count,s);i<copy_count&&copies[i].begin<s+n;i++){
        uintptr_t b=copies[i].begin>s?copies[i].begin:s;
        uintptr_t e=copies[i].end<s+n?copies[i].end:s+n;
        if(b<e)inherited[count++]=(TextureRange){b,e};
    }
    for(size_t i=0;i<count;i++){
        if((d^s)&3u)texture_range_error();
        insert_texture_range(d+(inherited[i].begin-s),d+(inherited[i].end-s));
    }
    index_direct_ranges();
    for(size_t i=texture_candidate(direct,direct_count,s);i<direct_count&&direct[i].begin<s+n;i++){
        uintptr_t b=direct[i].begin,e=direct[i].end;
        if(b<s)b=s;
        if(e>s+n)e=s+n;
        if(b<e){
            if((d^s)&3u)texture_range_error();
            insert_texture_range(d+(b-s),d+(e-s));
        }
    }
}
