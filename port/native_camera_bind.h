/* Preinclude for z_camera.c ONLY, never for camera_terra.c. */
#ifndef CAMERA_TERRA_BIND_H
#define CAMERA_TERRA_BIND_H
#define OLib_VecGeoToVec3f CameraTerra_GeoToVec3f
/* z_camera.c has exactly one memset, at the start of Camera_Init. */
#define memset CameraTerra_InitMemset
/* Only external game units call Camera_Update in this donor revision. */
#define Camera_Update CameraTerra_DonorUpdate
/* DEBUG_FEATURES=0 has exactly one View_LookAt, in Camera_Update. */
#define View_LookAt CameraTerra_LookAt
#pragma weak Camera_LERPClampDist
#pragma weak Camera_ClampDist
#pragma weak Camera_Unique1
#pragma weak Camera_Normal1
#endif
