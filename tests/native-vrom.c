#include <stdint.h>
#include <assert.h>
#include <string.h>
typedef struct { void *romStart,*romEnd,*native; } VromMapEntry;
typedef struct { uintptr_t start,end;unsigned changed; } RgdsVromRange;
static unsigned char a[4]={11,22,33,44},b[8]={1,2,3,4,5,6,7,8};
VromMapEntry gVromMap[]={{(void*)100,(void*)104,a},{(void*)500,(void*)508,b}};
unsigned int gVromMapCount=2;
const RgdsVromRange gRgdsVromRanges[]={{100,104,0},{500,508,1}};
const RgdsVromRange gRgdsRetiredVrom[]={{200,204,1}};
const unsigned int gRgdsRetiredVromCount=1;
extern int PortRgds_CopyMappedVrom(void*,uintptr_t,uint32_t);
int main(void){
    unsigned char dst[16]={0};
    assert(PortRgds_CopyMappedVrom(dst,101,2)==1&&dst[0]==22&&dst[1]==33);
    assert(PortRgds_CopyMappedVrom(dst,500,8)==1&&!memcmp(dst,b,8));
    assert(PortRgds_CopyMappedVrom(dst,501,4)==-1);
    assert(PortRgds_CopyMappedVrom(dst,99,2)==-1);
    assert(PortRgds_CopyMappedVrom(dst,103,2)==-1);
    assert(PortRgds_CopyMappedVrom(dst,200,4)==-1);
    assert(PortRgds_CopyMappedVrom(dst,199,2)==-1);
    assert(PortRgds_CopyMappedVrom(dst,300,16)==0);
    assert(PortRgds_CopyMappedVrom(dst,UINTPTR_MAX,2)==-1);
    return 0;
}
