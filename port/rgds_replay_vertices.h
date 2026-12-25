#ifndef RGDS_REPLAY_VERTICES_H
#define RGDS_REPLAY_VERTICES_H
#include <stddef.h>
#include <string.h>

/* Donor input: 13 canonical floats (last is unused stereo), eight
 * alternate floats. GPU record: 12 canonical plus eight alternate.
 * This is a raw-byte transformation: no float arithmetic or conversion. */
struct ReplayVertex { float v[12],alt[2][4]; };
_Static_assert(sizeof(float)==4,"donor float ABI");
_Static_assert(sizeof(struct ReplayVertex)==80,"native replay vertex layout");
_Static_assert(offsetof(struct ReplayVertex,alt)==48,"alternate pose layout");
#ifndef RGDS_P6_VERTEX_PACK
#define RGDS_P6_VERTEX_PACK 0
#endif
#if RGDS_P6_VERTEX_PACK != 0 && RGDS_P6_VERTEX_PACK != 1
#error "RGDS_P6_VERTEX_PACK must be 0 or 1"
#endif

/* Destination does not overlap either source; source arrays may alias
 * each other. Both input pointers need only float alignment. n==0 is
 * supported and returns the initial census predicate. */
static inline int rgds_pack_reference(struct ReplayVertex *d,const float *v,
                                      const float *alt,size_t n,int same_uv){
    for(size_t i=0;i<n;i++){
        memcpy(d[i].v,v+i*13,sizeof d[i].v);
        memcpy(d[i].alt,alt+i*8,sizeof d[i].alt);
        if(same_uv&&memcmp(d[i].v+4,d[i].v+6,2*sizeof(float)))same_uv=0;
    }
    return same_uv;
}
/* Select the census path once per batch. If one pair differs, the
 * remaining vertices cannot change the answer. The tail is a straight
 * strided byte-copy loop, preserving all 80 bytes and order. */
static inline int rgds_pack_specialized(struct ReplayVertex *d,const float *v,
                                        const float *alt,size_t n,int same_uv){
    size_t i=0;
    if(same_uv){
        for(;i<n;i++){
            memcpy(d[i].v,v+i*13,sizeof d[i].v);
            memcpy(d[i].alt,alt+i*8,sizeof d[i].alt);
            if(memcmp(d[i].v+4,d[i].v+6,2*sizeof(float))){same_uv=0;++i;break;}
        }
    }
    for(;i<n;i++){
        memcpy(d[i].v,v+i*13,sizeof d[i].v);
        memcpy(d[i].alt,alt+i*8,sizeof d[i].alt);
    }
    return same_uv;
}
static inline int rgds_pack_vertices(struct ReplayVertex *d,const float *v,
                                     const float *alt,size_t n,int same_uv){
#if RGDS_P6_VERTEX_PACK
    return rgds_pack_specialized(d,v,alt,n,same_uv);
#else
    return rgds_pack_reference(d,v,alt,n,same_uv);
#endif
}
#endif
