#ifndef RGDS_CC9_ANALYSIS_H
#define RGDS_CC9_ANALYSIS_H
#include "rgds_shader_source.h"

/* Pure signed-nine-bit interval and live-source analysis. This is the
 * same conservative integer analysis used by the GLSL emitter; it
 * owns no cache, GL objects, runtime registers or mutable state. */
/* Ordinary operands are exact bytes, not arbitrary signed nine-bit
 * intermediates. Conservative channel ranges let us eliminate provably
 * redundant extension of sign, without clamping between cycles. */
struct Cc9Range {int lo,hi;};
static inline unsigned cc9_channel(unsigned src,int ch){return ch||src==CCS_COMBA?1u:0u;}
static inline int cc9_inside(struct Cc9Range r,int mul){
    return r.lo>=(mul?-256:-128)&&r.hi<=(mul?255:383);
}
static inline struct Cc9Range cc9_range(unsigned src,int ch,int mul,const struct Cc9Range prev[2]){
    if(src==CCS_0)return (struct Cc9Range){0,0};
    if(src==CCS_1)return mul?(struct Cc9Range){-256,-256}:(struct Cc9Range){256,256};
    if(!rgds_shader_cc9_combined(src))return (struct Cc9Range){0,255};
    struct Cc9Range r=prev[cc9_channel(src,ch)];
    if(cc9_inside(r,mul))return r;
    return mul?(struct Cc9Range){-256,255}:(struct Cc9Range){-128,383};
}
static inline int cc9_floor_product(int n){
    n+=128;return n>=0?n/256:-((-n+255)/256);
}
static inline int cc9_product_elided(unsigned a,unsigned b,struct Cc9Range cr){
    return a==b||(cr.lo==0&&cr.hi==0);
}
/* Final byte clamp is redundant only when both combiner lanes have
 * already been proven inside the exact [0,255] byte interval. Keep the
 * wider signed-nine-bit cc9_inside() check separate: this predicate is
 * intentionally narrower and requires both lanes. */
static inline int cc9_range_in_byte(struct Cc9Range r){
    return r.lo>=0&&r.hi<=255;
}
static inline int cc9_final_byte_safe(const struct Cc9Range prev[2]){
    return cc9_inside(prev[0],0)&&cc9_range_in_byte(prev[0])&&
        cc9_inside(prev[1],0)&&cc9_range_in_byte(prev[1]);
}
/* Alpha proof deliberately uses a narrower syntactic subset: do not
 * infer that a runtime constant register makes an unknown expression
 * safe. Initial COMBINED=0 and literal zero are source facts. */
static inline int rgds_cc9_syntactic_direct_d(uint64_t key,int cycle,int ch){
    unsigned a=CC_SRC(key,cycle,ch,0),b=CC_SRC(key,cycle,ch,1),c=CC_SRC(key,cycle,ch,2);
    return a==b||c==CCS_0||(cycle==0&&rgds_shader_cc9_combined(c));
}
static inline struct Cc9Range cc9_cycle_range(uint64_t key,int cycle,int ch,const struct Cc9Range prev[2]){
    unsigned a=CC_SRC(key,cycle,ch,0),b=CC_SRC(key,cycle,ch,1);
    unsigned c=CC_SRC(key,cycle,ch,2),d=CC_SRC(key,cycle,ch,3);
    struct Cc9Range ar=cc9_range(a,ch,0,prev),br=cc9_range(b,ch,0,prev);
    struct Cc9Range cr=cc9_range(c,ch,1,prev),dr=cc9_range(d,ch,0,prev);
    if(cc9_product_elided(a,b,cr))return dr;
    int x=ar.lo-br.hi,y=ar.hi-br.lo;
    int p[4]={x*cr.lo,x*cr.hi,y*cr.lo,y*cr.hi};
    int lo=p[0],hi=p[0];
    for(unsigned i=1;i<4;i++){if(p[i]<lo)lo=p[i];if(p[i]>hi)hi=p[i];}
    return (struct Cc9Range){cc9_floor_product(lo)+dr.lo,cc9_floor_product(hi)+dr.hi};
}
/* Match the actual CC9 expression emitter, not merely raw mux
 * fields: A==B or zero C emits D only, including initial COMBINED=0.
 * Conservative for aliases/ranges that the compiler may simplify.
 * The same signed ranges are used by cc9_fast_expr. */
static inline unsigned cc9_lane_sources(uint64_t key,int cycle,int ch,const struct Cc9Range prev[2]){
    unsigned a=CC_SRC(key,cycle,ch,0),b=CC_SRC(key,cycle,ch,1);
    unsigned c=CC_SRC(key,cycle,ch,2),d=CC_SRC(key,cycle,ch,3);
    struct Cc9Range cr=cc9_range(c,ch,1,prev);
    unsigned used=1u<<d;
    if(!cc9_product_elided(a,b,cr))used|=(1u<<a)|(1u<<b)|(1u<<c);
    return used;
}

#endif
