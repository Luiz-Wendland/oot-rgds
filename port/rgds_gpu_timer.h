#ifndef RGDS_GPU_TIMER_H
#define RGDS_GPU_TIMER_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* GL_EXT_disjoint_timer_query. One outstanding query on the render thread.
 * Never read a pending result, and discard samples spanning a clock reset. */
enum { RGDS_GL_TIME_ELAPSED=0x88bf, RGDS_GL_DISJOINT=0x8fbb,
       RGDS_GL_AVAILABLE=0x8867, RGDS_GL_RESULT=0x8866 };
struct RgdsGpuTimer {
    void (*generate)(int,unsigned *);
    void (*destroy)(int,const unsigned *);
    void (*begin)(unsigned,unsigned);
    void (*end)(unsigned);
    void (*available)(unsigned,unsigned,unsigned *);
    void (*result)(unsigned,unsigned,uint64_t *);
    void (*integer)(unsigned,int *);
    unsigned id, pending, cooldown, rejected;
    int composition_only;
    uint64_t samples, total_ns, peak_ns;
};

static inline int rgds_gpu_timer_open(struct RgdsGpuTimer *t,void *(*resolve)(const char *))
{
    const unsigned char *(*get_string)(unsigned)=(const unsigned char *(*)(unsigned))resolve("glGetString");
    const char *list=get_string?(const char *)get_string(0x1f03):NULL;
    const char name[]="GL_EXT_disjoint_timer_query";
    const char *p=list;
    while(p&&(p=strstr(p,name))){
        char next=p[sizeof name-1];
        if((p==list||p[-1]==' ')&&(!next||next==' '))break;
        p+=sizeof name-1;
    }
    if(!p)return 0;
    t->generate=(void (*)(int,unsigned *))resolve("glGenQueriesEXT");
    t->destroy=(void (*)(int,const unsigned *))resolve("glDeleteQueriesEXT");
    t->begin=(void (*)(unsigned,unsigned))resolve("glBeginQueryEXT");
    t->end=(void (*)(unsigned))resolve("glEndQueryEXT");
    t->available=(void (*)(unsigned,unsigned,unsigned *))resolve("glGetQueryObjectuivEXT");
    t->result=(void (*)(unsigned,unsigned,uint64_t *))resolve("glGetQueryObjectui64vEXT");
    t->integer=(void (*)(unsigned,int *))resolve("glGetIntegerv");
    if(!t->generate||!t->destroy||!t->begin||!t->end||!t->available||!t->result||!t->integer)return 0;
    t->generate(1,&t->id);
    return t->id!=0;
}

static inline int rgds_gpu_timer_start(struct RgdsGpuTimer *t)
{
    if(!t->id)return 0;
    if(t->cooldown){--t->cooldown;return 0;}
    int disjoint=0;
    if(t->pending){
        unsigned ready=0;
        t->available(t->id,RGDS_GL_AVAILABLE,&ready);
        if(!ready)return 0;
        uint64_t ns=0;
        t->result(t->id,RGDS_GL_RESULT,&ns);
        t->integer(RGDS_GL_DISJOINT,&disjoint);
        if(!disjoint&&t->pending==1&&ns&&ns<=UINT64_MAX-t->total_ns){
            ++t->samples;t->total_ns+=ns;
            if(ns>t->peak_ns)t->peak_ns=ns;
        }else ++t->rejected;
        t->pending=0;
    }else t->integer(RGDS_GL_DISJOINT,&disjoint);
    t->begin(RGDS_GL_TIME_ELAPSED,t->id);
    return 1;
}

static inline void rgds_gpu_timer_end(struct RgdsGpuTimer *t,int complete)
{
    t->end(RGDS_GL_TIME_ELAPSED);
    t->pending=complete?1:2;
    t->cooldown=29;
}

static inline void rgds_gpu_timer_close(struct RgdsGpuTimer *t)
{
    if(!t->id)return;
    fprintf(stderr,"[native-gpu] scope=%s samples=%llu total_ns=%llu peak_ns=%llu rejected=%u pending=%u\n",
            t->composition_only?"composition":"visible_pose",
            (unsigned long long)t->samples,(unsigned long long)t->total_ns,
            (unsigned long long)t->peak_ns,t->rejected,!!t->pending);
    t->destroy(1,&t->id);
    *t=(struct RgdsGpuTimer){0};
}
#endif
