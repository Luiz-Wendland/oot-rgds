#include "native_vrom_lookup.h"
#include <stddef.h>

/* Find the first range ending after the requested start. */
static unsigned candidate(const RgdsVromRange *r,unsigned count,uintptr_t start){
    unsigned lo=0,hi=count;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        if(r[mid].end<=start)lo=mid+1;else hi=mid;
    }
    return lo;
}
enum RgdsVromResult rgds_vrom_lookup(const struct RgdsVromTable *t,
    uintptr_t start,uint32_t size,int exact,const unsigned char **source){
    if(!t||!source||!size||start>UINTPTR_MAX-size||
       (t->count&&(!t->map||!t->mapped))||(t->retired_count&&!t->retired))
        return RGDS_VROM_INVALID;
    uintptr_t end=start+size;
    unsigned i=candidate(t->retired,t->retired_count,start);
    if(i<t->retired_count&&t->retired[i].start<end)return RGDS_VROM_INVALID;
    i=candidate(t->mapped,t->count,start);
    if(i==t->count||t->mapped[i].start>=end)return RGDS_VROM_UNCLAIMED;
    const RgdsVromRange *r=&t->mapped[i];
    const VromMapEntry *m=&t->map[i];
    if(start<r->start||end>r->end||!m->native||
       (uintptr_t)m->romStart!=r->start||(uintptr_t)m->romEnd!=r->end)
        return RGDS_VROM_INVALID;
    if((exact||r->changed)&&(start!=r->start||end!=r->end))return RGDS_VROM_INVALID;
    *source=(const unsigned char*)m->native+(start-r->start);
    return RGDS_VROM_MAPPED;
}
