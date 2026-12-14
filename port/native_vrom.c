/* Native VROM donor adapter. The generated tables are sorted,
 * disjoint, and share exact row order. Retain the public donor ABI. */
#include "native_vrom_lookup.h"
#include "native_texture_order.h"
#include <string.h>
extern VromMapEntry gVromMap[];
extern unsigned int gVromMapCount;
extern const RgdsVromRange gRgdsVromRanges[],gRgdsRetiredVrom[];
extern const unsigned int gRgdsRetiredVromCount;

static struct RgdsVromTable tables(void){
    return (struct RgdsVromTable){
        .map=gVromMap,.mapped=gRgdsVromRanges,.retired=gRgdsRetiredVrom,
        .count=gVromMapCount,.retired_count=gRgdsRetiredVromCount
    };
}
/* Exact linked counterpart of a DMA'd scene/room group. Partial,
 * retired or unclaimed addresses are never interpreted as native pointers. */
const void *PortRgds_MappedFileBase(uintptr_t start,uint32_t size){
    struct RgdsVromTable t=tables();
    const unsigned char *src=NULL;
    return rgds_vrom_lookup(&t,start,size,1,&src)==RGDS_VROM_MAPPED?src:NULL;
}
/* 1: completed mapped copy; 0: wholly unclaimed raw ROM range;
 * -1: invalid, retired, crossing a map boundary or unaudited partial read.
 * Callers may use raw ROM only on exactly 0. */
int PortRgds_CopyMappedVrom(void *dst,uintptr_t start,uint32_t size){
    if(!size)return RGDS_VROM_MAPPED;
    if(!dst)return RGDS_VROM_INVALID;
    struct RgdsVromTable t=tables();
    const unsigned char *src=NULL;
    enum RgdsVromResult result=rgds_vrom_lookup(&t,start,size,0,&src);
    if(result!=RGDS_VROM_MAPPED)return result;
    PortRgds_TrackTextureCopy(dst,src,size);
    memcpy(dst,src,size);
    return RGDS_VROM_MAPPED;
}
