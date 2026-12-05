#include "../port/native_lowmem.h"
#include <assert.h>
#include <stdint.h>
#include <limits.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    unsigned int start, max, avail, used;
    assert(PortRgds_LowInit());
    PortRgds_LowStats(&start,&avail,&used);
    assert(start == avail && used == 0 && start > 60*1024*1024);
    unsigned char *a=PortRgds_LowAlloc(33), *b=PortRgds_LowAlloc(65), *c=PortRgds_LowAlloc(100);
    assert(a && b && c && ((uintptr_t)a & 15)==0 && (uintptr_t)a>=0x40000000u && (uintptr_t)c<0x60000000u);
    memset(a,0x42,33);
    assert(!PortRgds_LowRealloc(a,UINT_MAX) && a[32]==0x42);
    PortRgds_LowFree(b);
    assert(PortRgds_LowRealloc(a,96)==a && a[32]==0x42);
    unsigned char *d=PortRgds_LowRealloc(a,4096);
    assert(d && d!=a && d[32]==0x42);
    PortRgds_LowFree(a);
    PortRgds_LowFree(c);
    PortRgds_LowFree(d);
    PortRgds_LowStats(&max,&avail,&used);
    assert(max==start && avail==start && used==0);
    assert(!PortRgds_LowAlloc(UINT_MAX));
    PortRgds_LowShutdown();
    assert(PortRgds_LowInit());
    PortRgds_LowShutdown();
    puts("PASS: low-address native arena, alignment, realloc preservation and coalescing");
    return 0;
}
