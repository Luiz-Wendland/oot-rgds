#include <assert.h>
#include <stdint.h>
#include "../port/logic_trace_timing.h"

int main(void){
    struct RgdsLogicTracePhases p={100,200,300,400,500};
    assert(rgds_logic_trace_elapsed(10,35)==25);
    assert(rgds_logic_trace_elapsed(0,35)==0);
    assert(rgds_logic_trace_elapsed(35,10)==0);
    assert(rgds_logic_trace_residual(2000,100,200)==1700);
    assert(rgds_logic_trace_unclassified(1700,&p)==200);
    assert(rgds_logic_trace_residual(1500,100,200)==1200);
    assert(rgds_logic_trace_unclassified(1200,&p)==0);
    return 0;
}
