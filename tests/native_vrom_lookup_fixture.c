#include "native_vrom_lookup.h"
#include <assert.h>
#include <stdio.h>
#include <stddef.h>

static unsigned char a[16],b[8],c[8];
static VromMapEntry map[]={
    {(void*)100,(void*)116,a},{(void*)116,(void*)124,b},
    {(void*)200,(void*)208,c}
};
static const RgdsVromRange ranges[]={{100,116,0},{116,124,0},{200,208,1}};
static const RgdsVromRange retired[]={{109,111,1},{300,304,1}};
static enum RgdsVromResult reference(uintptr_t start,uint32_t size,int exact,
                                    const unsigned char **src){
    if(!size||start>UINTPTR_MAX-size)return RGDS_VROM_INVALID;
    uintptr_t end=start+size;
    for(unsigned i=0;i<2;i++)
        if(start<retired[i].end&&retired[i].start<end)return RGDS_VROM_INVALID;
    for(unsigned i=0;i<3;i++){
        const RgdsVromRange *r=&ranges[i];
        if(start>=r->end||r->start>=end)continue;
        if(start<r->start||end>r->end||
           ((exact||r->changed)&&(start!=r->start||end!=r->end))||
           (uintptr_t)map[i].romStart!=r->start||(uintptr_t)map[i].romEnd!=r->end||
           !map[i].native)return RGDS_VROM_INVALID;
        *src=(const unsigned char*)map[i].native+(start-r->start);
        return RGDS_VROM_MAPPED;
    }
    return RGDS_VROM_UNCLAIMED;
}
static void compare(const struct RgdsVromTable *t){
    unsigned cases=0;
    for(uintptr_t start=0;start<330;start++)for(uint32_t n=0;n<34;n++)
        for(int exact=0;exact<2;exact++){
            const unsigned char *old=a,*now=a;
            enum RgdsVromResult want=reference(start,n,exact,&old);
            assert(rgds_vrom_lookup(t,start,n,exact,&now)==want);
            assert(now==old);cases++;
        }
    assert(cases==22440);
}
int main(void){
    struct RgdsVromTable t={map,ranges,retired,3,2};
    compare(&t);
    /* Reject a generated row mismatch or missing native storage. */
    map[1].romEnd=(void*)123;map[2].native=NULL;compare(&t);
    map[1].romEnd=(void*)124;map[2].native=c;
    const unsigned char *src=a;
    assert(rgds_vrom_lookup(&t,UINTPTR_MAX,1,0,&src)==RGDS_VROM_INVALID&&src==a);
    assert(rgds_vrom_lookup(&t,UINTPTR_MAX-8,8,0,&src)==RGDS_VROM_UNCLAIMED&&src==a);
    assert(rgds_vrom_lookup(&t,116,8,1,&src)==RGDS_VROM_MAPPED&&src==b);
    assert(rgds_vrom_lookup(&t,116,1,1,&src)==RGDS_VROM_INVALID&&src==b);
    struct RgdsVromTable empty={0};
    assert(rgds_vrom_lookup(&empty,100,1,0,&src)==RGDS_VROM_UNCLAIMED&&src==b);
    empty.count=1;
    assert(rgds_vrom_lookup(&empty,100,1,0,&src)==RGDS_VROM_INVALID&&src==b);
    assert(rgds_vrom_lookup(NULL,100,1,0,&src)==RGDS_VROM_INVALID);
    assert(rgds_vrom_lookup(&t,100,1,0,NULL)==RGDS_VROM_INVALID);
    puts("PASS: VROM lookup 44880 exhaustive synthetic cases, retired precedence, boundary and table identity checks");
    return 0;
}
