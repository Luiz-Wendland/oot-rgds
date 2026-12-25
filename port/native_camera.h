#ifndef RGDS_NATIVE_CAMERA_H
#define RGDS_NATIVE_CAMERA_H
#include "camera.h"
#include "olib.h"
Vec3f Camera_RgdsGeoToVec3f(VecGeo *geo);
void Camera_RgdsSurfaceView(Camera *camera, Vec3f *eye, Vec3f *at);
void rgds_camera_before_update(Camera *camera);
void rgds_camera_reset(Camera *camera);
#endif
