#include "banana_physical_input.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    const char *guid[]={"190000004b4800000111000000010000",
                        "19009b4d4b4800000111000000010000"};
    const char *mapping[]={RGDS_BUILTIN_PAD_MAPPING,RGDS_BUILTIN_PAD_CRC_MAPPING};
    for(unsigned i=0;i<2;i++){
        assert(rgds_physical_is_builtin(guid[i]));
        assert(strncmp(mapping[i],guid[i],32)==0&&mapping[i][32]==',');
        assert(strstr(mapping[i],",a:b1,b:b0,"));
        assert(strstr(mapping[i],",start:b9,"));
        assert(strstr(mapping[i],",leftx:a0,lefty:a1,"));
        assert(!strstr(mapping[i],"rightx:"));
        assert(!strstr(mapping[i],"righty:"));
        signed char x=88,y=-99;
        rgds_physical_filter_camera(rgds_physical_is_builtin(guid[i]),&x,&y);
        assert(!x&&!y);
    }
    assert(strcmp(mapping[0]+32,mapping[1]+32)==0);
    assert(!rgds_physical_is_builtin(NULL));
    assert(!rgds_physical_is_builtin("00000000000000000000000000000000"));
    /* Different CRC or product: do not suppress another controller. */
    assert(!rgds_physical_is_builtin("19009c4d4b4800000111000000010000"));
    assert(!rgds_physical_is_builtin("19009b4d4b4900000111000000010000"));
    signed char x=88,y=-99;
    rgds_physical_filter_camera(0,&x,&y);assert(x==88&&y==-99);
    struct RgdsPhysicalLatch s={0};
    rgds_physical_latch_bind(&s,1,42);
    rgds_physical_latch_down(&s,19,RGDS_PHYSICAL_A);
    assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_A);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_START);
    rgds_physical_latch_bind(&s,1,42); /* normal rescan preserves pending */
    assert(rgds_physical_latch_commit(&s,0x0004)==0x9004);
    assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_A);
    assert(rgds_physical_latch_commit(&s,RGDS_PHYSICAL_A)==RGDS_PHYSICAL_A);
    assert(rgds_physical_latch_commit(&s,RGDS_PHYSICAL_A)==RGDS_PHYSICAL_A);
    assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_START);
    rgds_physical_latch_reset(&s);assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,42,RGDS_PHYSICAL_A);
    rgds_physical_latch_bind(&s,1,43);assert(rgds_physical_latch_commit(&s,0)==0);
    rgds_physical_latch_down(&s,43,RGDS_PHYSICAL_START);
    rgds_physical_latch_bind(&s,0,0);assert(rgds_physical_latch_commit(&s,0)==0);
    puts("PASS: both exact built-in GUIDs and mappings, phantom camera filter, A/Start short taps, instance and reset isolation");
    return 0;
}
