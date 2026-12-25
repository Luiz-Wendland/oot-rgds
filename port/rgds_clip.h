#ifndef RGDS_CLIP_H
#define RGDS_CLIP_H
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

/* Miyoo gfx_rsp.c: RSP fog uses projected Z and saturates behind-eye
 * vertices. Reuse this calculation after guard-band clipping. */
static inline float native_fog_factor(float z, float w, int16_t mul, int16_t off) {
    if (w <= 1e-6f) return 255.0f;
    float f = (z / w) * (float)mul + (float)off;
    return f < 0.0f ? 0.0f : (f > 255.0f ? 255.0f : f);
}
static inline uint8_t native_clip_outcode(float x, float y, float z, float w) {
    /* F3DZEX2 omits near-plane rejection. */
    return (x < -w) | ((x > w) << 1) | ((y < -w) << 2) | ((y > w) << 3) | ((z > w) << 5);
}

struct RgdsClipVertex {
    float x,y,z,w;
    const float *color;
};

static inline bool rgds_clip_depth_ok(float x,float y,float z,float w) {
    return isfinite(x) && isfinite(y) && isfinite(z) && isfinite(w) &&
           w > 1e-3f && z >= -w && z <= w;
}

/* Replay can keep an unclipped flat cloud only if all three poses have
 * valid depth and the original screen-space basis is invertible. */
static inline bool rgds_cloud_replay_safe(const struct RgdsClipVertex t[3],
        const uint16_t source[3], unsigned count, const float poses[][2][4]) {
    for (unsigned i=0; i<3; ++i) {
        if (i && memcmp(t[0].color,t[i].color,4*sizeof(float))) return false;
        if (source[i]>=count || !rgds_clip_depth_ok(t[i].x,t[i].y,t[i].z,t[i].w)) return false;
        for (unsigned pose=0; pose<2; ++pose) {
            const float *q=poses[source[i]][pose];
            if (!rgds_clip_depth_ok(q[0],q[1],q[2],q[3])) return false;
        }
    }
    float det = t[0].x * (t[1].y*t[2].w-t[2].y*t[1].w) -
                t[1].x * (t[0].y*t[2].w-t[2].y*t[0].w) +
                t[2].x * (t[0].y*t[1].w-t[1].y*t[0].w);
    return isfinite(det) && fabsf(det) > 1e-9f;
}
#endif
