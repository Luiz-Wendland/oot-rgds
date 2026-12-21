#ifndef CAMERA_NORMAL_TERRA_TABLE_TYPES_H
#define CAMERA_NORMAL_TERRA_TABLE_TYPES_H
/* ABI mirror of the private types in donor src/code/z_camera_data.inc.c. */
typedef struct CameraModeValue {
    s16 val;
    s16 dataType;
} CameraModeValue;
typedef struct CameraMode {
    s16 funcIdx;
    s16 valueCnt;
    CameraModeValue* values;
} CameraMode;
typedef struct CameraSetting {
    union {
        u32 unk_00;
        struct {
            u32 unk_bit0 : 1;
            u32 unk_bit1 : 1;
            u32 validModes : 30;
        };
    };
    CameraMode* cameraModes;
} CameraSetting;
#endif
