/* Compiled separately; do NOT preinclude camera_bind.h here. */
#include "camera.h"
#include "play_state.h"
#include "native_camera.h"
#include <stddef.h>
#include <string.h>

#if defined(DEBUG_FEATURES) && DEBUG_FEATURES
#error "Surface view binding supports DEBUG_FEATURES=0 only"
#endif

extern Vec3s CameraTerra_DonorUpdate(Camera* camera);
static Camera* sCameraTerraUpdate;

/* The bound donor unit calls memset only once, with Camera* at Init entry.
 * The explicit invariants are checked against the donor by test-surface.sh. */
void* CameraTerra_InitMemset(void* dst, int value, size_t size) {
    if (value == 0 && size == sizeof(Camera)) {
        rgds_camera_reset((Camera*)dst);
    }
    return memset(dst, value, size);
}

Vec3s Camera_Update(Camera* camera) {
    Camera* previous = sCameraTerraUpdate;
    Vec3s result;
    rgds_camera_before_update(camera);
    sCameraTerraUpdate = camera;
    result = CameraTerra_DonorUpdate(camera);
    sCameraTerraUpdate = previous;
    return result;
}

void CameraTerra_LookAt(View* view, Vec3f* eye, Vec3f* at, Vec3f* up) {
    Camera* camera = sCameraTerraUpdate;
    if (camera != NULL && view == &camera->play->view) {
        Camera_RgdsSurfaceView(camera, eye, at);
    }
    View_LookAt(view, eye, at, up);
}
