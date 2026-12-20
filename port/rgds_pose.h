#ifndef RGDS_POSE_H
#define RGDS_POSE_H
#include "rgds_clip.h"

/* Each logic update has two intermediate poses. Keep their clip positions
 * separate until after interpolation: perspective division is pose-specific. */
typedef float RgdsClipPoses[2][4];

static inline void rgds_pose_project(RgdsClipPoses out, const float object[2][3],
        const float matrices[2][4][4], float hx, float hy, float aspect) {
    for (unsigned k = 0; k < 2; ++k) {
        const float *v = object[k];
        const float (*m)[4] = matrices[k];
        float *p = out[k];
        for (unsigned c = 0; c < 4; ++c)
            p[c] = v[0]*m[0][c] + v[1]*m[1][c] + v[2]*m[2][c] + m[3][c];
        p[0] = (p[0] + hx*p[3]) * aspect;
        p[1] -= hy*p[3];
    }
}

/* A primitive depth replaces the emitted Z only. Clipping and fog still
 * see the source Z. SET_PRIM_DEPTH uses 15 bits of window depth. */
static inline float rgds_pose_depth(float z, float w, bool zero_to_one,
                                    bool primitive, unsigned depth) {
    if (primitive) z = ((depth & 0x7fffu) * (1.0f / 16384.0f) - 1.0f) * w;
    return zero_to_one ? (z + w) * 0.5f : z;
}

static inline void rgds_pose_emit(RgdsClipPoses out, const float canonical[4],
        const uint16_t source[3], const float weight[3], const RgdsClipPoses *poses,
        bool zero_to_one, bool primitive, unsigned depth) {
    for (unsigned k = 0; k < 2; ++k) {
        float *p = out[k];
        if (source[0] == UINT16_MAX) {
            /* UI and other unsourced vertices already have final depth. */
            memcpy(p, canonical, sizeof(out[0]));
            continue;
        }
        memset(p, 0, sizeof(out[0]));
        for (unsigned j = 0; j < 3 && source[j] != UINT16_MAX; ++j)
            for (unsigned c = 0; c < 4; ++c)
                p[c] += weight[j] * poses[source[j]][k][c];
        if (p[2] < -p[3]) p[2] = -p[3];
        p[2] = rgds_pose_depth(p[2], p[3], zero_to_one, primitive, depth);
    }
}

/* Called only after rejection of the canonical pose. A different plane
 * may reject each intermediate pose. F3DZEX2 omits the near plane. */
static inline void rgds_pose_intersect(uint8_t common[2], const RgdsClipPoses *poses,
                                       uint16_t source, uint8_t fallback) {
    for (unsigned k = 0; k < 2; ++k) {
        if (source == UINT16_MAX) {
            common[k] &= fallback;
        } else if (common[k]) {
            const float *p = poses[source][k];
            common[k] &= native_clip_outcode(p[0], p[1], p[2], p[3]);
        }
    }
}
#endif
