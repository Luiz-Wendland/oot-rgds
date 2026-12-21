/* Isolated candidate: exact RC2 angle and distance changes only. */
#include "camera.h"
#include "olib.h"

#if defined(DEBUG_FEATURES) && DEBUG_FEATURES
#error "camera-terra clamps require the non-debug camera constants"
#endif

extern int PortRgds_FixCameraDriftEnabled(void);
extern f32 Camera_LERPCeilF(f32, f32, f32, f32);
extern float sinf(float);
extern float cosf(float);

Vec3f CameraTerra_GeoToVec3f(VecGeo* geo) {
    if (PortRgds_FixCameraDriftEnabled()) {
        const float binang = 3.14159265358979323846f / 32768.0f;
        float pitch = (float)((u16)(0x3FFF - geo->pitch) & 0xFFFCu) * binang;
        float yaw = (float)((u16)geo->yaw & 0xFFFCu) * binang;
        float radial = geo->r * sinf(pitch);
        Vec3f result;
        result.x = radial * sinf(yaw);
        result.y = geo->r * cosf(pitch);
        result.z = radial * cosf(yaw);
        return result;
    }
    return OLib_VecGeoToVec3f(geo);
}

/* Constants correspond to DEBUG_FEATURES=0, as in Makefile.native.
 * These strong symbols replace weak donor definitions only when bound. */
f32 Camera_LERPClampDist(Camera* camera, f32 dist, f32 min, f32 max) {
    f32 target, rate;
    if (dist < min) {
        target = min;
        rate = 20.0f;
    } else if (dist > max) {
        target = max;
        rate = 20.0f;
    } else {
        target = dist;
        rate = 1.0f;
    }
    camera->rUpdateRateInv = Camera_LERPCeilF(rate, camera->rUpdateRateInv, 0.5f, 0.1f);
    return Camera_LERPCeilF(target, camera->dist, 1.0f / camera->rUpdateRateInv,
                            PortRgds_FixCameraDriftEnabled() ? 0.0f : 0.2f);
}

f32 Camera_ClampDist(Camera* camera, f32 dist, f32 min, f32 max, s16 timer) {
    f32 target, rate;
    if (dist < min) {
        target = min;
        rate = timer != 0 ? 20.0f * 0.5f : 20.0f;
    } else if (max < dist) {
        target = max;
        rate = timer != 0 ? 20.0f * 0.5f : 20.0f;
    } else {
        target = dist;
        rate = timer != 0 ? 20.0f : 1.0f;
    }
    camera->rUpdateRateInv = Camera_LERPCeilF(rate, camera->rUpdateRateInv, 0.5f, 0.1f);
    return Camera_LERPCeilF(target, camera->dist, 1.0f / camera->rUpdateRateInv,
                            PortRgds_FixCameraDriftEnabled() ? 0.0f : 0.2f);
}
