#ifndef RGDS_BATCH_CENSUS_LOG_H
#define RGDS_BATCH_CENSUS_LOG_H
#include "rgds_batch_census.h"
#include <stdio.h>

/* Reporting-only: cumulative snapshots become one bounded delta row.
 * Fixture callers use a different tag; they do not invent gameplay ticks. */
static inline void rgds_batch_census_log(FILE *out,const char *tag,uint64_t tick,
    const struct RgdsBatchCensus *now,const struct RgdsBatchCensus *before){
    fprintf(out,"[%s] schema=1 end_tick=%llu",tag,(unsigned long long)tick);
#define RGDS_CENSUS_FIELD(f) fprintf(out," " #f "=%llu",(unsigned long long)(now->f-before->f))
    RGDS_CENSUS_FIELD(records);RGDS_CENSUS_FIELD(program_runs);RGDS_CENSUS_FIELD(target_runs);
    RGDS_CENSUS_FIELD(descriptor_bytes);RGDS_CENSUS_FIELD(vertex_bytes);
#undef RGDS_CENSUS_FIELD
    const char *names[]={"input_ineligible","input_mismatch","input_equal","sealed"};
    for(unsigned c=0;c<=RGDS_BATCH_INPUT_CLASSES;c++){
        const struct RgdsBatchDistribution *a=c==RGDS_BATCH_INPUT_CLASSES?&now->sealed:&now->input[c];
        const struct RgdsBatchDistribution *b=c==RGDS_BATCH_INPUT_CLASSES?&before->sealed:&before->input[c];
        for(unsigned i=0;i<RGDS_BATCH_BINS;i++)
            fprintf(out," %s_b%u=%llu %s_t%u=%llu",names[c],i,(unsigned long long)(a->batches[i]-b->batches[i]),
                names[c],i,(unsigned long long)(a->triangles[i]-b->triangles[i]));
    }
    /* Diagnostic increment appended after the historical fields. Counts
     * are per sampler unit over sealed descriptors, not replay draws. */
    const char *samplers[]={"point","triangular","strip_x","strip_y"};
    for(unsigned u=0;u<2;u++)for(unsigned m=0;m<RGDS_SAMPLER_CLASSES;m++)
        fprintf(out," sampler%u_%s_batches=%llu sampler%u_%s_triangles=%llu",u,samplers[m],
            (unsigned long long)(now->sampler_batches[u][m]-before->sampler_batches[u][m]),
            u,samplers[m],(unsigned long long)(now->sampler_triangles[u][m]-before->sampler_triangles[u][m]));
    fputc('\n',out);
}
#endif
