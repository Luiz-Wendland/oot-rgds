#include "rgds_mote_trace.h"
#include <assert.h>

int main(void) {
    struct RgdsMoteTrace t={.depth=-1};
    rgds_mote_push(&t,2,8,0xd0570000u);
    assert(!rgds_mote_sample(&t,2,0));
    t.enabled=1;
    for(unsigned tick=0;tick<81;tick++){
        rgds_mote_begin(&t);
        rgds_mote_push(&t,1,8,0xd0570000u);
        rgds_mote_push(&t,9,8,0xd0570000u);
        rgds_mote_push(&t,2,8,0xd0570040u);
        assert(t.depth==-1);
        for(unsigned slot=0;slot<64;slot++){
            rgds_mote_push(&t,2,8,0xd0570000u+slot);
            rgds_mote_push(&t,3,8,0xd0570000u);
            assert(t.slot==slot && t.depth==2);
            assert(rgds_mote_sample(&t,3,tick)==(tick%20==0 && tick<80));
            rgds_mote_pop(&t,3);
            assert(!rgds_mote_sample(&t,2,tick));
            rgds_mote_pop(&t,2);
        }
    }
    assert(t.frames==4 && t.lines==256);
    puts("PASS: mote trace tags, nesting, cadence and line limit");
}
