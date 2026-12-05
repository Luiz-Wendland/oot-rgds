#ifndef RGDS_SURFACE_BLEND_H
#define RGDS_SURFACE_BLEND_H
#include <stdint.h>
/* Camera presentation only. No donor layout, save or renderer dependency.
 * One owner, reset on camera initialization and any context discontinuity.
 * Decay at logic cadence, even when a view is rebuilt in the same tick. */
struct RgdsSurfaceVec { float x,y,z; };
struct RgdsSurfacePose { struct RgdsSurfaceVec eye,at; };
struct RgdsSurfaceBlend {
    const void *owner;
    uint32_t frame;
    int scene,room,uid,valid,water,remaining;
    struct RgdsSurfacePose last,offset;
};
static inline struct RgdsSurfaceVec rgds_surface_sub(struct RgdsSurfaceVec a,struct RgdsSurfaceVec b){
    return (struct RgdsSurfaceVec){a.x-b.x,a.y-b.y,a.z-b.z};
}
static inline struct RgdsSurfaceVec rgds_surface_add(struct RgdsSurfaceVec a,struct RgdsSurfaceVec b,float k){
    return (struct RgdsSurfaceVec){a.x+b.x*k,a.y+b.y*k,a.z+b.z*k};
}
static inline float rgds_surface_sq(struct RgdsSurfaceVec a){return a.x*a.x+a.y*a.y+a.z*a.z;}
static inline void rgds_surface_reset(struct RgdsSurfaceBlend *s){*s=(struct RgdsSurfaceBlend){0};}
static inline void rgds_surface_reject(struct RgdsSurfaceBlend *s,struct RgdsSurfacePose canonical){
    s->remaining=0;s->last=canonical;
}
/* water bits: 1=player diving, 2=camera underwater. Only falling edges
 * start a transition. Large jumps and invalid/degenerate poses fail closed.
 * Ten logic ticks at 20 Hz = 0.5 seconds, not ten render presentations. */
static inline int rgds_surface_step(struct RgdsSurfaceBlend *s,const void *owner,
    uint32_t frame,int scene,int room,int uid,int eligible,int water,
    struct RgdsSurfacePose canonical,struct RgdsSurfacePose *out){
    *out=canonical;
    if(!eligible||!owner){rgds_surface_reset(s);return 0;}
    int continuous=s->valid&&s->owner==owner&&s->scene==scene&&s->room==room&&s->uid==uid&&
        (uint32_t)(frame-s->frame)<=1u;
    if(!continuous){
        rgds_surface_reset(s);
        s->owner=owner;s->scene=scene;s->room=room;s->uid=uid;s->valid=1;
    }else if(water&~s->water){
        s->remaining=0; /* new dive/submersion: do not carry previous blend */
    }else if(s->water&~water){
        s->offset.eye=rgds_surface_sub(s->last.eye,canonical.eye);
        s->offset.at=rgds_surface_sub(s->last.at,canonical.at);
        /* Do not blend a cut or an implausible movement. NaN fails comparisons. */
        s->remaining=(rgds_surface_sq(s->offset.eye)<=4096.0f&&
            rgds_surface_sq(s->offset.at)<=4096.0f)?10:0;
    }else if(frame!=s->frame&&s->remaining>0){
        --s->remaining;
    }
    s->frame=frame;s->water=water;
    if(s->remaining>0){
        float k=(float)s->remaining/12.0f;
        out->eye=rgds_surface_add(canonical.eye,s->offset.eye,k);
        out->at=rgds_surface_add(canonical.at,s->offset.at,k);
        float separation=rgds_surface_sq(rgds_surface_sub(out->eye,out->at));
        if(!(separation>1.0f&&separation<100000000.0f)){
            *out=canonical;rgds_surface_reject(s,canonical);
        }
    }
    s->last=*out;
    return s->remaining>0;
}
#endif
