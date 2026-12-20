#include "rgds_gpu_timer.h"
#include <assert.h>

static unsigned ready, reads, ended, active, resets;
static int disjoint;
static void begin(unsigned kind,unsigned id){
    assert(kind==RGDS_GL_TIME_ELAPSED&&id==1&&!active);
    active=1;
}
static void end(unsigned kind){
    assert(kind==RGDS_GL_TIME_ELAPSED&&active);
    active=0;++ended;
}
static void available(unsigned id,unsigned key,unsigned *out){
    assert(id==1&&key==RGDS_GL_AVAILABLE&&!active);
    *out=ready;
}
static void result(unsigned id,unsigned key,uint64_t *out){
    assert(id==1&&key==RGDS_GL_RESULT&&!active&&ready);
    *out=1000;++reads;
}
static void integer(unsigned key,int *out){
    assert(key==RGDS_GL_DISJOINT);
    *out=disjoint;disjoint=0;++resets;
}
static void destroy(int n,const unsigned *ids){
    assert(n==1&&*ids==1&&!active);
}
static void *missing(const char *name){(void)name;return NULL;}
int main(void){
    struct RgdsGpuTimer t={0};
    assert(!rgds_gpu_timer_open(&t,missing)&&!rgds_gpu_timer_start(&t));
    t=(struct RgdsGpuTimer){.id=1,.begin=begin,.end=end,.available=available,
        .result=result,.integer=integer,.destroy=destroy};
    assert(rgds_gpu_timer_start(&t));
    rgds_gpu_timer_end(&t,1);
    for(int i=0;i<30;i++)assert(!rgds_gpu_timer_start(&t));
    assert(!reads&&resets==1);
    ready=1;
    for(int i=0;i<3;i++){
        t.cooldown=0;
        disjoint=i==1;
        assert(rgds_gpu_timer_start(&t));
        rgds_gpu_timer_end(&t,i!=1);
    }
    assert(ended==4&&reads==3&&t.samples==1&&t.rejected==2);
    assert(t.total_ns==1000&&t.peak_ns==1000);
    rgds_gpu_timer_close(&t);
    assert(!t.id&&reads==3);
    puts("PASS: optional GPU timer unavailable, pending, disjoint and aborted queries");
}
