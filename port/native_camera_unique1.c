/* Adaptation of the pinned donor's Camera_Unique1, with the RC2 ledge fix.
 * Camera settings and direction/interface state remain donor-owned. */
#include "attributes.h"
#include "ultra64.h"
#include "z_lib.h"
#include "olib.h"
#include "play_state.h"
#include "player.h"

#if !defined(PORT_RGDS_NATIVE) || DEBUG_FEATURES
#error "unique1 requires PORT_RGDS_NATIVE and DEBUG_FEATURES=0"
#endif

/* Private camera-table layout from z_camera_data.inc.c. */
typedef struct { s16 val, dataType; } TerraModeValue;
typedef struct { s16 funcIdx, valueCnt; TerraModeValue* values; } TerraMode;
typedef struct { u32 flags; TerraMode* cameraModes; } TerraSetting;
extern TerraSetting sCameraSettings[];
extern s32 sUpdateCameraDirection, sCameraInterfaceField;
extern int PortRgds_FixLedgeSwingEnabled(void);
extern f32 Camera_LERPCeilF(f32, f32, f32, f32);
extern s16 Camera_LERPCeilS(s16, s16, f32, s16);
extern s16 Camera_LERPFloorS(s16, s16, f32, s16);
extern f32 Camera_LERPClampDist(Camera*, f32, f32, f32);
extern s32 Camera_CalcAtDefault(Camera*, VecGeo*, f32, s16);
extern Vec3f Camera_AddVecGeoToVec3f(Vec3f*, VecGeo*);
extern s32 Camera_BGCheck(Camera*, Vec3f*, Vec3f*);
extern f32 Camera_ClampLERPScale(Camera*, f32);

s32 Camera_Unique1(Camera* camera) {
    Vec3f* eye = &camera->eye;
    Vec3f* at = &camera->at;
    Vec3f* eyeNext = &camera->eyeNext;
    Vec3f waist;
    VecGeo offset, waistOffset, eyeOffset, nextOffset;
    PosRot* playerPosRot = &camera->playerPosRot;
    UNUSED PosRot playerhead;
    Unique1ReadOnlyData* ro = &camera->paramData.uniq1.roData;
    Unique1ReadWriteData* rw = &camera->paramData.uniq1.rwData;
    f32 height = Player_GetHeight(camera->player);
    TerraModeValue* values = sCameraSettings[camera->setting].cameraModes[camera->mode].values;
    f32 normal = 1.0f - 0.1f - (-0.1f * (68.0f / height));

    /* Non-debug donor reloads parameters on every call. */
    ro->yOffset = (values++)->val * 0.01f * height * normal;
    ro->distMin = (values++)->val * 0.01f * height * normal;
    ro->distMax = (values++)->val * 0.01f * height * normal;
    ro->pitchTarget = CAM_DEG_TO_BINANG((values++)->val);
    ro->fovTarget = (values++)->val;
    ro->atLERPScaleMax = (values++)->val * 0.01f;
    ro->interfaceField = (values++)->val;

    sUpdateCameraDirection = 1;
    eyeOffset = OLib_Vec3fDiffToVecGeo(at, eye);
    nextOffset = OLib_Vec3fDiffToVecGeo(at, eyeNext);
    sCameraInterfaceField = ro->interfaceField;
    if (camera->animState == 0) {
        camera->playerToAtOffset.y -= camera->playerPosDelta.y;
        rw->yawTarget = nextOffset.yaw;
        rw->unk_00 = 0.0f;
        waist = camera->player->bodyPartsPos[PLAYER_BODYPART_WAIST];
        waistOffset = OLib_Vec3fDiffToVecGeo(&playerPosRot->pos, &waist);
        rw->timer = 4;
        rw->yawTargetAdj = ABS((s16)(waistOffset.yaw - eyeOffset.yaw)) < 0x3A98
            ? 0 : (((s16)(waistOffset.yaw - eyeOffset.yaw) / rw->timer) / 4) * 3;
        camera->animState++;
    }
    playerhead = Actor_GetFocus(&camera->player->actor);
    camera->yawUpdateRateInv = Camera_LERPCeilF(100.0f, camera->yawUpdateRateInv, 0.5f, 0.1f);
    camera->pitchUpdateRateInv = Camera_LERPCeilF(100.0f, camera->pitchUpdateRateInv, 0.5f, 0.1f);
    camera->xzOffsetUpdateRate = Camera_LERPCeilF(0.005f, camera->xzOffsetUpdateRate, 0.5f, 0.01f);
    camera->yOffsetUpdateRate = Camera_LERPCeilF(0.01f, camera->yOffsetUpdateRate, 0.2f, 0.01f);
    camera->fovUpdateRate = Camera_LERPCeilF(0.05f, camera->fovUpdateRate, 0.05f, 0.1f);
    Camera_CalcAtDefault(camera, &nextOffset, ro->yOffset, true);
    offset = OLib_Vec3fDiffToVecGeo(at, eyeNext);
    camera->dist = Camera_LERPClampDist(camera, offset.r, ro->distMin, ro->distMax);
    offset.pitch = Camera_LERPCeilS(ro->pitchTarget, nextOffset.pitch, 1.0f / camera->pitchUpdateRateInv, 0xA);
    if (offset.pitch > 14500) offset.pitch = 14500;
    if (offset.pitch < -14500) offset.pitch = -14500;
    if (rw->timer != 0) {
        rw->yawTarget += rw->yawTargetAdj;
        rw->timer--;
    }
    offset.yaw = Camera_LERPFloorS(rw->yawTarget, nextOffset.yaw, 0.5f,
                                    PortRgds_FixLedgeSwingEnabled() ? 0xA : 0x2710);
    *eyeNext = Camera_AddVecGeoToVec3f(at, &offset);
    *eye = *eyeNext;
    Camera_BGCheck(camera, at, eye);
    camera->fov = Camera_LERPCeilF(ro->fovTarget, camera->fov, camera->fovUpdateRate, 1.0f);
    camera->roll = 0;
    camera->atLERPStepScale = Camera_ClampLERPScale(camera, ro->atLERPScaleMax);
    return true;
}
