#include "native_texture_order.h"
#include "port_u32_assets.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct {void *romStart,*romEnd,*native;} VromMapEntry;
typedef struct {uintptr_t start,end;unsigned changed;} RgdsVromRange;
VromMapEntry gVromMap[1];
unsigned int gVromMapCount;
const RgdsVromRange gRgdsVromRanges[1],gRgdsRetiredVrom[1];
const unsigned int gRgdsRetiredVromCount;
static _Alignas(8) unsigned char src[256],buf[3][256];
const PortU32Asset gPortU32Assets[]={
    {src+80,16},{src+32,16},{NULL,48},{src+24,16},{src,8},
    {src+48,8},{src+96,16},{src+120,0}
};
const int gPortU32AssetCount=sizeof gPortU32Assets/sizeof gPortU32Assets[0];
static unsigned char oracle[4][256];
static unsigned char *area(unsigned i){return i?buf[i-1]:src;}
static void verify(void){
    for(unsigned a=0;a<4;a++)for(unsigned i=0;i<256;i++)
        assert(PortRgds_TextureSwizzle(area(a)+i)==(oracle[a][i]?3u:7u));
}
static uint32_t seed=1234567;
static uint32_t random_word(void){seed=seed*1664525u+1013904223u;return seed>>8;}
int main(void){
    for(unsigned i=0;i<256;i++)
        oracle[0][i]=i<8||(i>=24&&i<56)||(i>=80&&i<112);
    verify();
    /* Exhaustively compare all addresses after repeated disjoint transfers,
       partial overwrite, inherited copies and retirement. Static source
       intervals are unsorted, overlapping, adjacent and include weak nulls. */
    for(unsigned n=0;n<1000;n++){
        unsigned d=1+random_word()%3,s=random_word()%4;
        if(s==d)s=0;
        unsigned off=(random_word()%64)*4,from=(random_word()%64)*4;
        unsigned size=(1+random_word()%16)*4;
        if(size>256-off)size=256-off;
        if(size>256-from)size=256-from;
        if(n%5==0){
            PortRgds_ForgetTextureRange(area(d)+off,size);
            memset(oracle[d]+off,0,size);
        }else{
            PortRgds_TrackTextureCopy(area(d)+off,area(s)+from,size);
            memcpy(oracle[d]+off,oracle[s]+from,size);
        }
        verify();
    }
    puts("PASS: indexed static and copied texture provenance matches bytewise oracle over 1000 transfers");
    return 0;
}
