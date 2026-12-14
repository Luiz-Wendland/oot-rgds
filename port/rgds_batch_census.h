#ifndef RGDS_BATCH_CENSUS_H
#define RGDS_BATCH_CENSUS_H
#include <stdint.h>

#define RGDS_BATCH_BINS 7
enum RgdsBatchInput { RGDS_BATCH_INELIGIBLE, RGDS_BATCH_UV_MISMATCH, RGDS_BATCH_UV_EQUAL, RGDS_BATCH_INPUT_CLASSES };
/* Triangles, not vertices: 1, 2, 3-8, 9-32, 33-128, 129-341, 342+.
 * Both count and size-weighted totals are retained. The input classes
 * correspond exactly to the vertex pack kernel's census predicate. */
struct RgdsBatchDistribution {
    uint64_t batches[RGDS_BATCH_BINS],triangles[RGDS_BATCH_BINS];
};
struct RgdsBatchCensus {
    uint64_t records,program_runs,target_runs,descriptor_bytes,vertex_bytes;
    struct RgdsBatchDistribution input[RGDS_BATCH_INPUT_CLASSES],sealed;
};
static inline unsigned rgds_batch_bin(unsigned triangles){
    return triangles<=1?0:triangles==2?1:triangles<=8?2:triangles<=32?3:
           triangles<=128?4:triangles<=341?5:6;
}
static inline void rgds_batch_note(struct RgdsBatchDistribution *d,unsigned triangles){
    unsigned bin=rgds_batch_bin(triangles);
    d->batches[bin]++;d->triangles[bin]+=triangles;
}
static inline uint64_t rgds_batch_total(const uint64_t a[RGDS_BATCH_BINS]){
    uint64_t n=0;for(unsigned i=0;i<RGDS_BATCH_BINS;i++)n+=a[i];return n;
}
static inline void rgds_batch_distribution_add(struct RgdsBatchDistribution *a,const struct RgdsBatchDistribution *b){
    for(unsigned i=0;i<RGDS_BATCH_BINS;i++){a->batches[i]+=b->batches[i];a->triangles[i]+=b->triangles[i];}
}
static inline void rgds_batch_census_add(struct RgdsBatchCensus *a,const struct RgdsBatchCensus *b){
    a->records+=b->records;a->program_runs+=b->program_runs;a->target_runs+=b->target_runs;
    a->descriptor_bytes+=b->descriptor_bytes;a->vertex_bytes+=b->vertex_bytes;
    for(unsigned i=0;i<RGDS_BATCH_INPUT_CLASSES;i++)rgds_batch_distribution_add(&a->input[i],&b->input[i]);
    rgds_batch_distribution_add(&a->sealed,&b->sealed);
}
#endif
