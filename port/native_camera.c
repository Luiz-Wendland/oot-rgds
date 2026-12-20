/* RC2 camera math and presentation. No mutation of the canonical camera pose. */
#include "native_camera.h"
#include "play_state.h"
#include "save.h"
#include "rgds_surface_blend.h"

static struct RgdsSurfaceBlend sRgdsSurfaceBlend;
extern int PortRgds_FixSurfaceHopEnabled(void);

/* Miyoo changes shared OLib trig; restrict this port to camera conversions.
 * Preserve spherical conversion's original 0x3FFF pitch and reference
 * low-two-bit angle quantization, using the exact 65536-unit turn. */
Vec3f Camera_RgdsGeoToVec3f(VecGeo* geo) {
    extern int PortRgds_FixCameraDriftEnabled(void);
    extern float sinf(float);
    extern float cosf(float);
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

void rgds_camera_reset(Camera *camera) {
    if (sRgdsSurfaceBlend.owner == camera) {
        rgds_surface_reset(&sRgdsSurfaceBlend);
    }
}

void rgds_camera_before_update(Camera *camera) {
    /* Clear before early returns on inactive main cameras. A subcamera
     * update must never replace the main camera's history. */
    if (camera->camId == CAM_ID_MAIN && sRgdsSurfaceBlend.valid &&
        (!PortRgds_FixSurfaceHopEnabled() || camera->status != CAM_STAT_ACTIVE ||
         camera->play->activeCamId != CAM_ID_MAIN)) {
        rgds_surface_reset(&sRgdsSurfaceBlend);
    }
}

/* Modify only the final view coordinates. The original eye/at, input
 * direction, collision, quake, audio and distortion state remain canonical.
 * A direct collision query avoids the donor Camera_BGCheckInfo's undefined
 * return when a wall is hit. Keep the original view on any obstructed path. */
void Camera_RgdsSurfaceView(Camera* camera, Vec3f* eye, Vec3f* at) {
    if (camera->camId != CAM_ID_MAIN) return;
    if (!PortRgds_FixSurfaceHopEnabled() || camera->status != CAM_STAT_ACTIVE ||
        camera->play->activeCamId != CAM_ID_MAIN || camera->player == NULL ||
        camera->play->transitionMode != TRANS_MODE_OFF || camera->play->csCtx.state != CS_STATE_IDLE ||
        gSaveContext.gameMode != GAMEMODE_NORMAL || camera->setting == CAM_SET_TURN_AROUND) {
        if (sRgdsSurfaceBlend.valid) rgds_surface_reset(&sRgdsSurfaceBlend);
        return;
    }
    struct RgdsSurfacePose canonical = {
        {eye->x, eye->y, eye->z}, {at->x, at->y, at->z}
    }, out;
    int water = ((camera->stateFlags & CAM_STATE_PLAYER_DIVING) ? 1 : 0) |
                ((camera->stateFlags & CAM_STATE_CAMERA_IN_WATER) ? 2 : 0);
    if (rgds_surface_step(&sRgdsSurfaceBlend, camera, camera->play->gameplayFrames,
                          camera->play->sceneId, camera->play->roomCtx.curRoom.num,
                          camera->uid, 1, water, canonical, &out)) {
        Vec3f newEye = {out.eye.x, out.eye.y, out.eye.z};
        Vec3f newAt = {out.at.x, out.at.y, out.at.z};
        Vec3f hit;
        CollisionPoly* poly;
        s32 bgId;
        if (BgCheck_CameraLineTest1(&camera->play->colCtx, &newAt, &newEye, &hit,
                                    &poly, 1, 1, 1, -1, &bgId) ||
            BgCheck_CameraLineTest1(&camera->play->colCtx, eye, &newEye, &hit,
                                    &poly, 1, 1, 1, -1, &bgId)) {
            rgds_surface_reject(&sRgdsSurfaceBlend, canonical);
            return;
        }
        *eye = newEye;
        *at = newAt;
    }
}
