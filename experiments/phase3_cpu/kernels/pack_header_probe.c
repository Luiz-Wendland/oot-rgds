/* Phase-3 offline probe: compile/run the real repo header
 * port/rgds_replay_vertices.h (both reference and specialized paths, plus
 * the RGDS_P6_VERTEX_PACK dispatch).  Parity under qemu-aarch64 only; sizes
 * and instruction counts are static codegen evidence, not A55 timing. */
#include "rgds_replay_vertices.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

__attribute__((noinline)) static int wrap_reference(struct ReplayVertex *d,
        const float *v, const float *alt, size_t n, int same_uv){
    return rgds_pack_reference(d, v, alt, n, same_uv);
}
__attribute__((noinline)) static int wrap_specialized(struct ReplayVertex *d,
        const float *v, const float *alt, size_t n, int same_uv){
    return rgds_pack_specialized(d, v, alt, n, same_uv);
}
__attribute__((noinline)) static int wrap_selected(struct ReplayVertex *d,
        const float *v, const float *alt, size_t n, int same_uv){
    return rgds_pack_vertices(d, v, alt, n, same_uv);
}

static uint32_t seed = 1;
static uint32_t rnd(void){ seed = seed * 1664525u + 1013904223u; return seed; }

int main(void){
    enum { MAXN = 4096 };
    float *v = malloc((MAXN * 13 + 4) * sizeof(float));
    float *alt = malloc((MAXN * 8 + 4) * sizeof(float));
    struct ReplayVertex *d0 = malloc(MAXN * sizeof *d0);
    struct ReplayVertex *d1 = malloc(MAXN * sizeof *d1);
    struct ReplayVertex *d2 = malloc(MAXN * sizeof *d2);
    int fail = 0;
    for(int trial = 0; trial < 64; trial++){
        size_t n = (trial < 8) ? (size_t)(trial * 3)
                               : (size_t)(1 + (rnd() % (MAXN - 1)));
        for(size_t i = 0; i < n * 13; i++)
            memcpy(&v[i], &(uint32_t){rnd()}, 4);
        for(size_t i = 0; i < n * 8; i++)
            memcpy(&alt[i], &(uint32_t){rnd()}, 4);
        if(trial % 2 == 0) for(size_t i = 0; i < n; i += 3)
            memcpy(&v[i*13+6], &v[i*13+4], 8);
        if(trial % 4 == 0) for(size_t i = 0; i < n; i++)
            memcpy(&v[i*13+6], &v[i*13+4], 8);
        float *va = v + 1, *aa = alt + 1; /* 4-byte only aligned */
        memset(d0, 0, n * sizeof *d0);
        memset(d1, 0, n * sizeof *d1);
        memset(d2, 0, n * sizeof *d2);
        int r0 = wrap_reference(d0, va, aa, n, trial < 4);
        int r1 = wrap_specialized(d1, va, aa, n, trial < 4);
        int r2 = wrap_selected(d2, va, aa, n, trial < 4);
        if(memcmp(d0, d1, n * sizeof *d0) || memcmp(d0, d2, n * sizeof *d0) ||
           r0 != r1 || r0 != r2){
            printf("MISMATCH trial=%d n=%zu r=%d/%d/%d\n", trial, n, r0, r1, r2);
            fail++;
            break;
        }
    }
    printf("pack_header parity %s (RGDS_P6_VERTEX_PACK=%d, 64 trials)\n",
           fail ? "FAIL" : "PASS", RGDS_P6_VERTEX_PACK);
    return fail != 0;
}
