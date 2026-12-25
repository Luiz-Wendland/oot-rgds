#define _POSIX_C_SOURCE 200809L
#include "p3_kms.h"
#include "gl_dispatch.h"
#include "gfx_rgds_gles.h"
#include "platform_evdev.h"
#include "banana_physical_input.h"
#include "perf_overlay.h"
#include <SDL.h>
#include <errno.h>
#include <stdarg.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <linux/input.h>
/* libdrm headers provide only types/constants; every libdrm function is
 * resolved through SDL_LoadObject at runtime. Build p3_kms.c with
 * -I sdk/libdrm -I sdk/libdrm/include/drm (no libdrm link/DT_NEEDED). */
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm_fourcc.h>

#define KMS_W 1024
#define KMS_H 768
#define KMS_NEED_TOP 0
#define KMS_NEED_BOTTOM 1

/* ---- minimal EGL/GBM ABI (no SDK DT_NEEDED, resolved via SDL_LoadObject) ---- */
typedef int32_t P3EGLint;
typedef unsigned P3EGLBoolean;
typedef unsigned P3EGLenum;
typedef void *P3EGLDisplay, *P3EGLContext, *P3EGLConfig, *P3EGLSurface;
typedef void *P3EGLImageKHR, *P3EGLSyncKHR, *P3EGLClientBuffer, *P3EGLNativeDisplayType;
#define P3EGL_NO_DISPLAY ((P3EGLDisplay)0)
#define P3EGL_NO_CONTEXT ((P3EGLContext)0)
#define P3EGL_NO_SURFACE ((P3EGLSurface)0)
#define P3EGL_NO_IMAGE_KHR ((P3EGLImageKHR)0)
#define P3EGL_NO_SYNC_KHR ((P3EGLSyncKHR)0)
#define P3EGL_EXTENSIONS 0x3055
#define P3EGL_VENDOR 0x3053
#define P3EGL_VERSION 0x3054
#define P3EGL_OPENGL_ES_API 0x30A0
#define P3EGL_NONE 0x3038
#define P3EGL_SURFACE_TYPE 0x3033
#define P3EGL_WINDOW_BIT 0x0004
#define P3EGL_RENDERABLE_TYPE 0x3040
#define P3EGL_OPENGL_ES3_BIT 0x0040
#define P3EGL_RED_SIZE 0x3024
#define P3EGL_GREEN_SIZE 0x3023
#define P3EGL_BLUE_SIZE 0x3022
#define P3EGL_ALPHA_SIZE 0x3021
#define P3EGL_CONTEXT_CLIENT_VERSION 0x3098
#define P3EGL_NATIVE_PIXMAP_KHR 0x30B0
#define P3EGL_SYNC_NATIVE_FENCE_ANDROID 0x3144
#define P3EGL_TRUE 1
#define P3EGL_FALSE 0
#define P3GBM_FORMAT_XRGB8888 0x34325258u
#define P3GBM_FORMAT_ARGB8888 0x34325241u

typedef union {
    void *ptr;
    int32_t s32;
    uint32_t u32;
    int64_t s64;
    uint64_t u64;
} P3GbmBoHandle;

struct P3GbmDevice;
struct P3GbmBo;
struct P3BoSlot {
    struct P3GbmBo *bo;
    uint32_t handle, stride, offset, fb_id;
    uint64_t modifier;
    P3EGLImageKHR image;
    unsigned tex;
};
struct P3Kms {
    int fd;
    char card_path[64];
    int master;
    int have_drm, have_gbm, have_egl;
    void *libdrm, *libgbm, *libegl;

    /* libdrm symbols */
    int (*set_client_cap)(int, uint64_t, uint64_t);
    int (*set_master)(int);
    int (*drop_master)(int);
    drmModeResPtr (*get_resources)(int);
    void (*free_resources)(drmModeResPtr);
    drmModeConnectorPtr (*get_connector)(int, uint32_t);
    void (*free_connector)(drmModeConnectorPtr);
    drmModeEncoderPtr (*get_encoder)(int, uint32_t);
    void (*free_encoder)(drmModeEncoderPtr);
    drmModePlaneResPtr (*get_plane_resources)(int);
    void (*free_plane_resources)(drmModePlaneResPtr);
    drmModePlanePtr (*get_plane)(int, uint32_t);
    void (*free_plane)(drmModePlanePtr);
    drmModeObjectPropertiesPtr (*get_object_props)(int, uint32_t, uint32_t);
    void (*free_object_props)(drmModeObjectPropertiesPtr);
    drmModePropertyPtr (*get_property)(int, uint32_t);
    void (*free_property)(drmModePropertyPtr);
    int (*create_blob)(int, const void *, size_t, uint32_t *);
    int (*destroy_blob)(int, uint32_t);
    int (*add_fb2_modifiers)(int, uint32_t, uint32_t, uint32_t, const uint32_t[4],
                             const uint32_t[4], const uint32_t[4], const uint64_t[4],
                             uint32_t *, uint32_t);
    int (*add_fb2)(int, uint32_t, uint32_t, uint32_t, const uint32_t[4],
                   const uint32_t[4], const uint32_t[4], uint32_t *, uint32_t);
    int (*rm_fb)(int, uint32_t);
    drmModeAtomicReqPtr (*atomic_alloc)(void);
    void (*atomic_free)(drmModeAtomicReqPtr);
    int (*atomic_add_prop)(drmModeAtomicReqPtr, uint32_t, uint32_t, uint64_t);
    int (*atomic_commit)(int, drmModeAtomicReqPtr, uint32_t, void *);

    /* libgbm symbols */
    struct P3GbmDevice *(*gbm_create_device)(int);
    void (*gbm_device_destroy)(struct P3GbmDevice *);
    struct P3GbmBo *(*gbm_bo_create_with_modifiers)(struct P3GbmDevice *, uint32_t, uint32_t,
                                                    uint32_t, const uint64_t *, uint32_t);
    struct P3GbmBo *(*gbm_bo_create)(struct P3GbmDevice *, uint32_t, uint32_t,
                                     uint32_t, uint32_t);
    void (*gbm_bo_destroy)(struct P3GbmBo *);
    P3GbmBoHandle (*gbm_bo_get_handle)(struct P3GbmBo *);
    uint32_t (*gbm_bo_get_stride)(struct P3GbmBo *);
    uint64_t (*gbm_bo_get_modifier)(struct P3GbmBo *);
    uint32_t (*gbm_bo_get_offset)(struct P3GbmBo *, int);

    /* libEGL symbols */
    P3EGLDisplay (*egl_get_display)(P3EGLNativeDisplayType);
    P3EGLBoolean (*egl_initialize)(P3EGLDisplay, P3EGLint *, P3EGLint *);
    P3EGLBoolean (*egl_terminate)(P3EGLDisplay);
    P3EGLBoolean (*egl_bind_api)(P3EGLenum);
    P3EGLBoolean (*egl_choose_config)(P3EGLDisplay, const P3EGLint *, P3EGLConfig *, P3EGLint, P3EGLint *);
    P3EGLContext (*egl_create_context)(P3EGLDisplay, P3EGLConfig, P3EGLContext, const P3EGLint *);
    P3EGLBoolean (*egl_destroy_context)(P3EGLDisplay, P3EGLContext);
    P3EGLBoolean (*egl_make_current)(P3EGLDisplay, P3EGLSurface, P3EGLSurface, P3EGLContext);
    void (*(*egl_get_proc_address)(const char *))(void);
    const char *(*egl_query_string)(P3EGLDisplay, P3EGLint);
    P3EGLint (*egl_get_error)(void);
    P3EGLImageKHR (*egl_create_image)(P3EGLDisplay, P3EGLContext, P3EGLenum, P3EGLClientBuffer, const P3EGLint *);
    P3EGLBoolean (*egl_destroy_image)(P3EGLDisplay, P3EGLImageKHR);
    P3EGLSyncKHR (*egl_create_sync)(P3EGLDisplay, P3EGLenum, const P3EGLint *);
    P3EGLBoolean (*egl_destroy_sync)(P3EGLDisplay, P3EGLSyncKHR);
    int (*egl_dup_native_fence_fd)(P3EGLDisplay, P3EGLSyncKHR);

    /* GL entry points used only for BO import/clear/fence fallback. */
    void (*glGenTextures)(int, unsigned *);
    void (*glDeleteTextures)(int, const unsigned *);
    void (*glBindTexture)(unsigned, unsigned);
    void (*glTexParameteri)(unsigned, unsigned, int);
    void (*glEGLImageTargetTexture2DOES)(unsigned, void *);
    void (*glFlush)(void);
    void (*glFinish)(void);
    void (*glBindFramebuffer)(unsigned, unsigned);
    void (*glClearColor)(float, float, float, float);
    void (*glClear)(unsigned);
    void (*glViewport)(int, int, int, int);
    void (*glDisable)(unsigned);
    void (*glDepthMask)(unsigned char);
    void (*glColorMask)(unsigned char, unsigned char, unsigned char, unsigned char);
    unsigned (*glGetError)(void);

    P3EGLDisplay dpy;
    P3EGLContext ctx;
    P3EGLConfig cfg;
    int egl_initialized, egl_bound, egl_current, gles_opened;
    int native_fence_ext, glfinish_fallback;

    struct P3GbmDevice *gbm;
    int width, height;
    uint32_t format;       /* P3PlaneFormat */
    uint32_t drm_format, gbm_format;
    uint64_t linear_modifier;
    uint32_t crtc_ids[2];
    uint32_t crtc_count;
    uint32_t mode_blobs[2];
    drmModeModeInfo modes[2];
    struct P3DiscoveredPanel panels[2];
    uint32_t top_connector_override;
    int rotation_variant;  /* 0 upright, 1 reflect_y */
    int argb_requested;
    int req_reflect;

    struct {
        uint32_t conn_crtc;
        uint32_t crtc_active, crtc_mode;
        uint32_t plane_crtc, plane_fb;
        uint32_t src_x, src_y, src_w, src_h;
        uint32_t crtc_x, crtc_y, crtc_w, crtc_h;
        uint32_t rotation, alpha, in_fence;
        int has_rotation, has_alpha, has_in_fence;
        uint32_t background_color;
        int has_background_color;
    } prop[2];

    struct P3BoSlot upper[P3_UPPER_SLOTS], lower[P3_LOWER_SLOTS];

    uint64_t seq_counter;
    int active, planes_configured;
    int recover_attempts;
    uint64_t recover_after_ns;
    struct P3Present present;
    char err[P3_REASON_MAX];
    uint64_t now_fn_fallback;

    /* evdev touch for independent lower panel when SDL panels are off */
    struct {
        int opened, disabled;
        int fd[4];
        char path[4][64];
        int minx[4], maxx[4], miny[4], maxy[4];
        int have_mt[4];
        int cur_slot[4];
        int syn_dropped[4];
        int32_t sx[4][10], sy[4][10];
        int active[4][10], last_active[4][10];
        int32_t last_x[4][10], last_y[4][10];
        struct P3KmsTouch queue[32];
        int qhead, qtail;
        uint64_t rescan_after;
    } touch;
};

static uint64_t kms_mono_ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return 0;
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

static void kms_set_err(struct P3Kms *k, const char *fmt, ...) {
    if (!k) return;
    if (k->err[0]) return;
    va_list ap; va_start(ap, fmt);
    vsnprintf(k->err, sizeof k->err, fmt, ap);
    va_end(ap);
}

static int load_fn(void *lib, const char *name, void *dst, size_t sz) {
    if (!lib) return 0;
    void *p = SDL_LoadFunction(lib, name);
    if (!p) return 0;
    if (sz != sizeof p) return 0;
    memcpy(dst, &p, sz);
    return 1;
}
struct P3LoaderSymbol { const char *library, *field, *symbol; };
static const struct P3LoaderSymbol loader_symbols[] = {
    {"drm","set_client_cap","drmSetClientCap"},{"drm","set_master","drmSetMaster"},
    {"drm","drop_master","drmDropMaster"},{"drm","get_resources","drmModeGetResources"},
    {"drm","free_resources","drmModeFreeResources"},{"drm","get_connector","drmModeGetConnector"},
    {"drm","free_connector","drmModeFreeConnector"},{"drm","get_encoder","drmModeGetEncoder"},
    {"drm","free_encoder","drmModeFreeEncoder"},{"drm","get_plane_resources","drmModeGetPlaneResources"},
    {"drm","free_plane_resources","drmModeFreePlaneResources"},{"drm","get_plane","drmModeGetPlane"},
    {"drm","free_plane","drmModeFreePlane"},{"drm","get_object_props","drmModeObjectGetProperties"},
    {"drm","free_object_props","drmModeFreeObjectProperties"},{"drm","get_property","drmModeGetProperty"},
    {"drm","free_property","drmModeFreeProperty"},{"drm","create_blob","drmModeCreatePropertyBlob"},
    {"drm","destroy_blob","drmModeDestroyPropertyBlob"},{"drm","add_fb2_modifiers","drmModeAddFB2WithModifiers"},
    {"drm","add_fb2","drmModeAddFB2"},{"drm","rm_fb","drmModeRmFB"},
    {"drm","atomic_alloc","drmModeAtomicAlloc"},{"drm","atomic_free","drmModeAtomicFree"},
    {"drm","atomic_add_prop","drmModeAtomicAddProperty"},{"drm","atomic_commit","drmModeAtomicCommit"},
    {"gbm","gbm_create_device","gbm_create_device"},{"gbm","gbm_device_destroy","gbm_device_destroy"},
    {"gbm","gbm_bo_create_with_modifiers","gbm_bo_create_with_modifiers"},
    {"gbm","gbm_bo_create","gbm_bo_create"},{"gbm","gbm_bo_destroy","gbm_bo_destroy"},
    {"gbm","gbm_bo_get_handle","gbm_bo_get_handle"},{"gbm","gbm_bo_get_stride","gbm_bo_get_stride"},
    {"gbm","gbm_bo_get_modifier","gbm_bo_get_modifier"},
    {"egl","egl_get_display","eglGetDisplay"},{"egl","egl_initialize","eglInitialize"},
    {"egl","egl_terminate","eglTerminate"},{"egl","egl_bind_api","eglBindAPI"},
    {"egl","egl_choose_config","eglChooseConfig"},{"egl","egl_create_context","eglCreateContext"},
    {"egl","egl_destroy_context","eglDestroyContext"},{"egl","egl_make_current","eglMakeCurrent"},
    {"egl","egl_get_proc_address","eglGetProcAddress"},{"egl","egl_query_string","eglQueryString"},
    {"egl","egl_get_error","eglGetError"},{"egl","egl_create_image","eglCreateImage"},
    {"egl","egl_destroy_image","eglDestroyImage"}
};
const char *p3_kms_loader_symbol(const char *library,const char *field){
    if(!library||!field)return NULL;
    for(size_t i=0;i<sizeof loader_symbols/sizeof loader_symbols[0];i++)
        if(!strcmp(loader_symbols[i].library,library)&&!strcmp(loader_symbols[i].field,field))
            return loader_symbols[i].symbol;
    return NULL;
}
#define LOAD_FN(lib, field, library) do { \
    const char *symbol=p3_kms_loader_symbol((library),#field); \
    if (!symbol || !load_fn((lib), symbol, &k->field, sizeof k->field)) { \
    kms_set_err(k, "missing symbol %s", symbol ? symbol : #field); return 0; } } while (0)

static int load_drm(struct P3Kms *k) {
    k->libdrm = SDL_LoadObject("libdrm.so.2");
    if (!k->libdrm) k->libdrm = SDL_LoadObject("libdrm.so");
    if (!k->libdrm) { kms_set_err(k, "libdrm.so.2 unavailable"); return 0; }
    LOAD_FN(k->libdrm, set_client_cap, "drm");
    LOAD_FN(k->libdrm, set_master, "drm");
    LOAD_FN(k->libdrm, drop_master, "drm");
    LOAD_FN(k->libdrm, get_resources, "drm");
    LOAD_FN(k->libdrm, free_resources, "drm");
    LOAD_FN(k->libdrm, get_connector, "drm");
    LOAD_FN(k->libdrm, free_connector, "drm");
    LOAD_FN(k->libdrm, get_encoder, "drm");
    LOAD_FN(k->libdrm, free_encoder, "drm");
    LOAD_FN(k->libdrm, get_plane_resources, "drm");
    LOAD_FN(k->libdrm, free_plane_resources, "drm");
    LOAD_FN(k->libdrm, get_plane, "drm");
    LOAD_FN(k->libdrm, free_plane, "drm");
    LOAD_FN(k->libdrm, get_object_props, "drm");
    LOAD_FN(k->libdrm, free_object_props, "drm");
    LOAD_FN(k->libdrm, get_property, "drm");
    LOAD_FN(k->libdrm, free_property, "drm");
    LOAD_FN(k->libdrm, create_blob, "drm");
    LOAD_FN(k->libdrm, destroy_blob, "drm");
    LOAD_FN(k->libdrm, add_fb2_modifiers, "drm");
    LOAD_FN(k->libdrm, add_fb2, "drm");
    LOAD_FN(k->libdrm, rm_fb, "drm");
    LOAD_FN(k->libdrm, atomic_alloc, "drm");
    LOAD_FN(k->libdrm, atomic_free, "drm");
    LOAD_FN(k->libdrm, atomic_add_prop, "drm");
    LOAD_FN(k->libdrm, atomic_commit, "drm");
    k->have_drm = 1;
    return 1;
}
static int load_gbm(struct P3Kms *k) {
    k->libgbm = SDL_LoadObject("libgbm.so.1");
    if (!k->libgbm) k->libgbm = SDL_LoadObject("libgbm.so");
    if (!k->libgbm) { kms_set_err(k, "libgbm.so.1 unavailable"); return 0; }
    LOAD_FN(k->libgbm, gbm_create_device, "gbm");
    LOAD_FN(k->libgbm, gbm_device_destroy, "gbm");
    LOAD_FN(k->libgbm, gbm_bo_create_with_modifiers, "gbm");
    LOAD_FN(k->libgbm, gbm_bo_create, "gbm");
    LOAD_FN(k->libgbm, gbm_bo_destroy, "gbm");
    LOAD_FN(k->libgbm, gbm_bo_get_handle, "gbm");
    LOAD_FN(k->libgbm, gbm_bo_get_stride, "gbm");
    LOAD_FN(k->libgbm, gbm_bo_get_modifier, "gbm");
    /* gbm_bo_get_offset may be absent on older libgbm; not fatal. */
    {
        void *p = SDL_LoadFunction(k->libgbm, "gbm_bo_get_offset");
        if (p) memcpy(&k->gbm_bo_get_offset, &p, sizeof p);
    }
    k->have_gbm = 1;
    return 1;
}
static int load_egl(struct P3Kms *k) {
    k->libegl = SDL_LoadObject("libEGL.so.1");
    if (!k->libegl) k->libegl = SDL_LoadObject("libEGL.so");
    if (!k->libegl) { kms_set_err(k, "libEGL.so.1 unavailable"); return 0; }
    LOAD_FN(k->libegl, egl_get_display, "egl");
    LOAD_FN(k->libegl, egl_initialize, "egl");
    LOAD_FN(k->libegl, egl_terminate, "egl");
    LOAD_FN(k->libegl, egl_bind_api, "egl");
    LOAD_FN(k->libegl, egl_choose_config, "egl");
    LOAD_FN(k->libegl, egl_create_context, "egl");
    LOAD_FN(k->libegl, egl_destroy_context, "egl");
    LOAD_FN(k->libegl, egl_make_current, "egl");
    LOAD_FN(k->libegl, egl_get_proc_address, "egl");
    LOAD_FN(k->libegl, egl_query_string, "egl");
    LOAD_FN(k->libegl, egl_get_error, "egl");
    LOAD_FN(k->libegl, egl_create_image, "egl");
    LOAD_FN(k->libegl, egl_destroy_image, "egl");
    k->have_egl = 1;
    return 1;
}

static int get_prop(struct P3Kms *k, uint32_t obj_type, uint32_t obj_id,
                    const char *name, uint32_t *out_id, uint64_t *out_val) {
    drmModeObjectPropertiesPtr props = k->get_object_props(k->fd, obj_id, obj_type);
    if (!props) return 0;
    int found = 0;
    for (uint32_t i = 0; i < props->count_props; i++) {
        drmModePropertyPtr pr = k->get_property(k->fd, props->props[i]);
        if (!pr) continue;
        if (strcmp(pr->name, name) == 0) {
            if (out_id) *out_id = pr->prop_id;
            if (out_val) *out_val = props->prop_values[i];
            found = 1;
            k->free_property(pr);
            break;
        }
        k->free_property(pr);
    }
    k->free_object_props(props);
    return found;
}

int p3_kms_scan_cards(const char *dir, char paths[][64], int max_paths) {
    if (!dir || !paths || max_paths <= 0) return 0;
    DIR *d = opendir(dir);
    if (!d) return 0;
    int nums[32], n = 0;
    struct dirent *de;
    while ((de = readdir(d)) && n < 32) {
        const char *p = de->d_name;
        if (strncmp(p, "card", 4) || !p[4]) continue;
        char *end = NULL;
        long v = strtol(p + 4, &end, 10);
        if (!end || *end || v < 0 || v > 1024) continue;
        int dup = 0;
        for (int i = 0; i < n; i++) if (nums[i] == (int)v) dup = 1;
        if (!dup) nums[n++] = (int)v;
    }
    closedir(d);
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (nums[j] < nums[i]) { int t = nums[i]; nums[i] = nums[j]; nums[j] = t; }
    int out = 0;
    for (int i = 0; i < n && out < max_paths; i++) {
        int len = snprintf(paths[out], 64, "%s/card%d", dir, nums[i]);
        if (len > 0 && len < 64) out++;
    }
    return out;
}

int p3_kms_validate_bo_geometry(int width, int height, uint32_t stride,
                                uint64_t modifier, uint32_t offset) {
    if (width <= 0 || height <= 0) return 0;
    if (modifier != DRM_FORMAT_MOD_LINEAR) return 0;
    if (stride < (uint32_t)width * 4u || (stride & 3u) != 0) return 0;
    if (offset != 0) return 0;
    (void)height;
    return 1;
}

int p3_kms_touch_axis_scale(int value, int min, int max, double *out) {
    if (!out || max <= min) return 0;
    double v = ((double)value - (double)min) / ((double)max - (double)min);
    if (v < 0.0) v = 0.0;
    if (v > 1.0) v = 1.0;
    *out = v;
    return 1;
}
int p3_kms_touch_capable(int have_mt,int have_st,int btn_touch,
                         int mt_tracking,int input_prop_direct) {
    if(!have_mt&&!have_st)return 0;
    return input_prop_direct||btn_touch||(have_mt&&mt_tracking);
}

/* ---- DRM discovery ------------------------------------------------------- */
struct P3KmsCand {
    struct P3DiscoveredPanel d;
    drmModeModeInfo mode;
};

static const drmModeModeInfo *pick_mode_1024(const drmModeConnector *conn) {
    const drmModeModeInfo *best = NULL;
    for (int i = 0; i < conn->count_modes; i++) {
        const drmModeModeInfo *m = &conn->modes[i];
        if (m->hdisplay != KMS_W || m->vdisplay != KMS_H) continue;
        if (!(m->flags & DRM_MODE_TYPE_PREFERRED) && best) continue;
        best = m;
        if (m->flags & DRM_MODE_TYPE_PREFERRED) break;
    }
    return best;
}

static int connector_name(const drmModeConnector *c, char *out, size_t n) {
    const char *t = "CONN";
    switch (c->connector_type) {
    case DRM_MODE_CONNECTOR_DSI: t = "DSI"; break;
    case DRM_MODE_CONNECTOR_HDMIA: t = "HDMI-A"; break;
    case DRM_MODE_CONNECTOR_eDP: t = "eDP"; break;
    case DRM_MODE_CONNECTOR_LVDS: t = "LVDS"; break;
    case DRM_MODE_CONNECTOR_VIRTUAL: t = "Virtual"; break;
    default: break;
    }
    int len = snprintf(out, n, "%s-%u", t, c->connector_type_id);
    return len > 0 && (size_t)len < n;
}

static int discover_candidates(struct P3Kms *k, struct P3KmsCand *cand,
                               int max_cand, uint32_t crtc_ids_out[8], int *n_crtcs_out) {
    drmModeResPtr res = k->get_resources(k->fd);
    if (!res) return -1;
    int n = 0;
    if (res->count_crtcs <= 0 || res->count_crtcs > 8) { k->free_resources(res); return -1; }
    for (int i = 0; i < res->count_crtcs; i++) crtc_ids_out[i] = res->crtcs[i];
    *n_crtcs_out = res->count_crtcs;
    drmModePlaneResPtr pres = k->get_plane_resources(k->fd);
    if (!pres) { k->free_resources(res); return -1; }
    for (int ci = 0; ci < res->count_connectors && n < max_cand; ci++) {
        drmModeConnectorPtr conn = k->get_connector(k->fd, res->connectors[ci]);
        if (!conn) continue;
        if (conn->connection != DRM_MODE_CONNECTED) { k->free_connector(conn); continue; }
        const drmModeModeInfo *mode = pick_mode_1024(conn);
        if (!mode) { k->free_connector(conn); continue; }
        uint32_t possible = 0;
        uint32_t current = 0;
        if (conn->encoder_id) {
            drmModeEncoderPtr enc = k->get_encoder(k->fd, conn->encoder_id);
            if (enc) {
                possible |= enc->possible_crtcs;
                if (enc->crtc_id) current = enc->crtc_id;
                k->free_encoder(enc);
            }
        }
        for (int e = 0; e < conn->count_encoders; e++) {
            drmModeEncoderPtr enc = k->get_encoder(k->fd, conn->encoders[e]);
            if (enc) { possible |= enc->possible_crtcs; k->free_encoder(enc); }
        }
        if (!possible) possible = (1u << res->count_crtcs) - 1u;
        char cname[32];
        connector_name(conn, cname, sizeof cname);
        uint32_t conn_prop = 0;
        (void)get_prop(k, DRM_MODE_OBJECT_CONNECTOR, conn->connector_id,
                       "CRTC_ID", &conn_prop, NULL);
        int have_conn_crtc = conn_prop != 0;
        for (int c = 0; c < res->count_crtcs && n < max_cand; c++) {
            if (!(possible & (1u << c)) && res->crtcs[c] != current) continue;
            uint32_t crtc_id = res->crtcs[c];
            int have_crtc_active = 0, have_crtc_mode = 0;
            uint32_t crtc_active = 0, crtc_mode = 0;
            have_crtc_active = get_prop(k, DRM_MODE_OBJECT_CRTC, crtc_id, "ACTIVE", &crtc_active, NULL);
            have_crtc_mode = get_prop(k, DRM_MODE_OBJECT_CRTC, crtc_id, "MODE_ID", &crtc_mode, NULL);
            for (uint32_t pi = 0; pi < pres->count_planes && n < max_cand; pi++) {
                drmModePlanePtr pl = k->get_plane(k->fd, pres->planes[pi]);
                if (!pl) continue;
                if (!(pl->possible_crtcs & (1u << c))) { k->free_plane(pl); continue; }
                uint64_t ptype = 0;
                if (!get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "type", NULL, &ptype) ||
                    ptype != DRM_PLANE_TYPE_PRIMARY) { k->free_plane(pl); continue; }
                uint32_t props = 0;
                if (have_conn_crtc) props |= P3_PROP_CONN_CRTC_ID;
                if (have_crtc_active) props |= P3_PROP_CRTC_ACTIVE;
                if (have_crtc_mode) props |= P3_PROP_CRTC_MODE_ID;
                uint32_t id = 0;
                if (get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "CRTC_ID", &id, NULL)) props |= P3_PROP_PLANE_CRTC_ID;
                if (get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "FB_ID", &id, NULL)) props |= P3_PROP_PLANE_FB_ID;
                int have_src = get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "SRC_X", &id, NULL) &&
                               get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "SRC_Y", &id, NULL) &&
                               get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "SRC_W", &id, NULL) &&
                               get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "SRC_H", &id, NULL);
                if (have_src) props |= P3_PROP_PLANE_SRC;
                int have_crtc_rect = get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "CRTC_X", &id, NULL) &&
                                     get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "CRTC_Y", &id, NULL) &&
                                     get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "CRTC_W", &id, NULL) &&
                                     get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "CRTC_H", &id, NULL);
                if (have_crtc_rect) props |= P3_PROP_PLANE_CRTC;
                if (get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "rotation", &id, NULL)) props |= P3_PROP_PLANE_ROTATION;
                if (get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "alpha", &id, NULL)) props |= P3_PROP_PLANE_ALPHA;
                if (get_prop(k, DRM_MODE_OBJECT_PLANE, pl->plane_id, "IN_FENCE_FD", &id, NULL)) props |= P3_PROP_PLANE_IN_FENCE_FD;
                struct P3DiscoveredPanel *d = &cand[n].d;
                memset(d, 0, sizeof *d);
                d->connector_id = conn->connector_id;
                d->crtc_id = crtc_id;
                d->crtc_index = c;
                d->plane_id = pl->plane_id;
                d->connector_type = conn->connector_type;
                d->connector_type_id = conn->connector_type_id;
                d->props = props;
                d->plane_possible_crtcs = pl->possible_crtcs;
                d->connected = 1;
                d->has_mode_1024x768 = 1;
                d->mode_preferred = (mode->flags & DRM_MODE_TYPE_PREFERRED) != 0;
                d->plane_primary = 1;
                snprintf(d->connector_name, sizeof d->connector_name, "%s", cname);
                for (uint32_t f = 0; f < pl->count_formats; f++) {
                    if (pl->formats[f] == DRM_FORMAT_XRGB8888) {
                        d->plane_formats |= P3_FMT_XRGB8888; d->xrgb_supported = 1;
                    }
                    if (pl->formats[f] == DRM_FORMAT_ARGB8888) {
                        d->plane_formats |= P3_FMT_ARGB8888; d->argb_supported = 1;
                    }
                }
                cand[n].mode = *mode;
                n++;
                k->free_plane(pl);
            }
        }
        k->free_connector(conn);
    }
    k->free_plane_resources(pres);
    k->free_resources(res);
    return n;
}

static int resolve_panel_props(struct P3Kms *k, int i) {
    const struct P3DiscoveredPanel *d = &k->panels[i];
    if (!get_prop(k, DRM_MODE_OBJECT_CONNECTOR, d->connector_id, "CRTC_ID", &k->prop[i].conn_crtc, NULL))
        return 0;
    if (!get_prop(k, DRM_MODE_OBJECT_CRTC, d->crtc_id, "ACTIVE", &k->prop[i].crtc_active, NULL) ||
        !get_prop(k, DRM_MODE_OBJECT_CRTC, d->crtc_id, "MODE_ID", &k->prop[i].crtc_mode, NULL))
        return 0;
    uint64_t bg = 0;
    k->prop[i].has_background_color = get_prop(k, DRM_MODE_OBJECT_CRTC, d->crtc_id,
                                                "background_color", NULL, &bg);
    if (k->prop[i].has_background_color) k->prop[i].background_color = bg != 0;
    uint32_t P = DRM_MODE_OBJECT_PLANE;
    if (!get_prop(k, P, d->plane_id, "CRTC_ID", &k->prop[i].plane_crtc, NULL) ||
        !get_prop(k, P, d->plane_id, "FB_ID", &k->prop[i].plane_fb, NULL) ||
        !get_prop(k, P, d->plane_id, "SRC_X", &k->prop[i].src_x, NULL) ||
        !get_prop(k, P, d->plane_id, "SRC_Y", &k->prop[i].src_y, NULL) ||
        !get_prop(k, P, d->plane_id, "SRC_W", &k->prop[i].src_w, NULL) ||
        !get_prop(k, P, d->plane_id, "SRC_H", &k->prop[i].src_h, NULL) ||
        !get_prop(k, P, d->plane_id, "CRTC_X", &k->prop[i].crtc_x, NULL) ||
        !get_prop(k, P, d->plane_id, "CRTC_Y", &k->prop[i].crtc_y, NULL) ||
        !get_prop(k, P, d->plane_id, "CRTC_W", &k->prop[i].crtc_w, NULL) ||
        !get_prop(k, P, d->plane_id, "CRTC_H", &k->prop[i].crtc_h, NULL))
        return 0;
    k->prop[i].has_rotation = get_prop(k, P, d->plane_id, "rotation", &k->prop[i].rotation, NULL);
    k->prop[i].has_alpha = get_prop(k, P, d->plane_id, "alpha", &k->prop[i].alpha, NULL);
    k->prop[i].has_in_fence = get_prop(k, P, d->plane_id, "IN_FENCE_FD", &k->prop[i].in_fence, NULL);
    return 1;
}

static int find_card_and_panels(struct P3Kms *k) {
    const char *dir = getenv("RGDS_KMS_DRM_DIR");
    if (!dir || !*dir) dir = "/dev/dri";
    char paths[16][64];
    int n = p3_kms_scan_cards(dir, paths, 16);
    if (n <= 0) { kms_set_err(k, "no /dev/dri/card* device found"); return 0; }
    int retry_ms = 200;
    const char *rt = getenv("RGDS_KMS_MASTER_RETRY_MS");
    if (rt && *rt) {
        int v = atoi(rt);
        if (v >= 0 && v <= 2000) retry_ms = v;
    }
    int last_err = 0;
    for (int i = 0; i < n; i++) {
        k->err[0] = 0;
        int fd = open(paths[i], O_RDWR | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0) { last_err = errno; continue; }
        k->fd = fd;
        if (k->set_client_cap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) != 0 ||
            k->set_client_cap(fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0) {
            last_err = errno;
            close(fd); k->fd = -1;
            continue;
        }
        int got = 0;
        uint64_t deadline = kms_mono_ns() + (uint64_t)retry_ms * 1000000u;
        do {
            if (k->set_master(fd) == 0) { got = 1; break; }
            last_err = errno;
            if (retry_ms == 0) break;
            struct timespec ts = { .tv_sec = 0, .tv_nsec = 5000000 };
            nanosleep(&ts, NULL);
        } while (kms_mono_ns() < deadline);
        if (!got) {
            kms_set_err(k, "%s: DRM master unavailable (%s); not stealing",
                        paths[i], strerror(last_err ? last_err : EBUSY));
            close(fd); k->fd = -1;
            continue;
        }
        k->master = 1;
        snprintf(k->card_path, sizeof k->card_path, "%.63s", paths[i]);
        struct P3KmsCand cand[32];
        uint32_t crtcs[8]; int n_crtcs = 0;
        int nc = discover_candidates(k, cand, 32, crtcs, &n_crtcs);
        if (nc <= 0) {
            kms_set_err(k, "%s: KMS discovery found no usable 1024x768 panel pair", paths[i]);
            k->drop_master(fd); k->master = 0; close(fd); k->fd = -1;
            continue;
        }
        /* Optional explicit top selection from env; default is deterministic
         * highest connector id (no fixed connector name required). */
        uint32_t top = 0;
        const char *tn = getenv("RGDS_KMS_TOP_CONNECTOR");
        if (tn && *tn) {
            char *end = NULL;
            unsigned long id = strtoul(tn, &end, 10);
            if (end && *end == 0 && id > 0) top = (uint32_t)id;
            else {
                for (int c = 0; c < nc; c++)
                    if (strcmp(cand[c].d.connector_name, tn) == 0) { top = cand[c].d.connector_id; break; }
                if (!top) {
                    kms_set_err(k, "RGDS_KMS_TOP_CONNECTOR=%s did not match any connector", tn);
                    k->drop_master(fd); k->master = 0; close(fd); k->fd = -1;
                    continue;
                }
            }
        }
        struct P3DiscoveredPanel out[2];
        char selreason[P3_REASON_MAX];
        /* p3_discovery_select works on plain descriptors. */
        struct P3DiscoveredPanel cand_d[32];
        for (int c = 0; c < nc; c++) cand_d[c] = cand[c].d;
        if (!p3_discovery_select(cand_d, nc, crtcs, n_crtcs, top, out, selreason, sizeof selreason)) {
            kms_set_err(k, "%s: %s", paths[i], selreason);
            k->drop_master(fd); k->master = 0; close(fd); k->fd = -1;
            continue;
        }
        k->panels[0] = out[0]; k->panels[1] = out[1];
        for (int s = 0; s < 2; s++)
            for (int c = 0; c < nc; c++)
                if (cand[c].d.connector_id == out[s].connector_id &&
                    cand[c].d.crtc_id == out[s].crtc_id &&
                    cand[c].d.plane_id == out[s].plane_id)
                    k->modes[s] = cand[c].mode;
        k->crtc_ids[0] = k->panels[0].crtc_id;
        k->crtc_ids[1] = k->panels[1].crtc_id;
        k->crtc_count = 2;
        if (!resolve_panel_props(k, 0) || !resolve_panel_props(k, 1)) {
            kms_set_err(k, "%s: required plane/CRTC property disappeared", paths[i]);
            k->drop_master(fd); k->master = 0; close(fd); k->fd = -1;
            continue;
        }
        fprintf(stderr, "[kms] card=%s top=connector %u (%s) crtc=%u plane=%u; "
                "bottom=connector %u (%s) crtc=%u plane=%u; rotation_prop=%d fence_prop=%d\n",
                paths[i], k->panels[0].connector_id, k->panels[0].connector_name,
                k->panels[0].crtc_id, k->panels[0].plane_id,
                k->panels[1].connector_id, k->panels[1].connector_name,
                k->panels[1].crtc_id, k->panels[1].plane_id,
                k->prop[0].has_rotation && k->prop[1].has_rotation,
                k->prop[0].has_in_fence && k->prop[1].has_in_fence);
        return 1;
    }
    if (!k->err[0]) kms_set_err(k, "no usable DRM card found (%s)", strerror(last_err ? last_err : ENODEV));
    return 0;
}

/* ---- GBM BO / FB pool ---------------------------------------------------- */
static int make_bo_slot(struct P3Kms *k, struct P3BoSlot *s) {
    memset(s, 0, sizeof *s);
    uint64_t linear = DRM_FORMAT_MOD_LINEAR;
    if (k->gbm_bo_create_with_modifiers)
        s->bo = k->gbm_bo_create_with_modifiers(k->gbm, (uint32_t)k->width,
                    (uint32_t)k->height, k->gbm_format, &linear, 1);
    if (!s->bo && k->gbm_bo_create)
        s->bo = k->gbm_bo_create(k->gbm, (uint32_t)k->width, (uint32_t)k->height,
                    k->gbm_format, 0x01 /*GBM_BO_USE_SCANOUT*/ | 0x04 /*GBM_BO_USE_RENDERING*/ | 0x10 /*GBM_BO_USE_LINEAR*/);
    if (!s->bo) { kms_set_err(k, "gbm_bo_create failed for %dx%d", k->width, k->height); return 0; }
    P3GbmBoHandle h = k->gbm_bo_get_handle(s->bo);
    s->handle = h.u32;
    s->stride = k->gbm_bo_get_stride(s->bo);
    s->modifier = k->gbm_bo_get_modifier(s->bo);
    s->offset = k->gbm_bo_get_offset ? k->gbm_bo_get_offset(s->bo, 0) : 0;
    if (!s->handle || !p3_kms_validate_bo_geometry(k->width, k->height, s->stride,
                                                    s->modifier, s->offset)) {
        kms_set_err(k, "BO geometry invalid (handle=%u stride=%u modifier=0x%llx offset=%u)",
                    s->handle, s->stride, (unsigned long long)s->modifier, s->offset);
        return 0;
    }
    uint32_t handles[4] = { s->handle, 0, 0, 0 };
    uint32_t pitches[4] = { s->stride, 0, 0, 0 };
    uint32_t offsets[4] = { s->offset, 0, 0, 0 };
    uint64_t modifiers[4] = { s->modifier, 0, 0, 0 };
    if (k->add_fb2_modifiers(k->fd, (uint32_t)k->width, (uint32_t)k->height,
                             k->drm_format, handles, pitches, offsets, modifiers,
                             &s->fb_id, DRM_MODE_FB_MODIFIERS) != 0) {
        if (s->modifier != DRM_FORMAT_MOD_LINEAR ||
            k->add_fb2(k->fd, (uint32_t)k->width, (uint32_t)k->height,
                       k->drm_format, handles, pitches, offsets, &s->fb_id, 0) != 0) {
            kms_set_err(k, "AddFB2 failed: %s", strerror(errno));
            s->fb_id = 0;
            return 0;
        }
    }
    fprintf(stderr, "[kms] BO fb=%u handle=%u stride=%u modifier=0x%llx offset=%u format=0x%08x\n",
            s->fb_id, s->handle, s->stride, (unsigned long long)s->modifier,
            s->offset, k->drm_format);
    return 1;
}

static void destroy_bo_slot(struct P3Kms *k, struct P3BoSlot *s) {
    if (k->fd >= 0 && s->fb_id && k->rm_fb) k->rm_fb(k->fd, s->fb_id);
    if (s->bo && k->gbm_bo_destroy) k->gbm_bo_destroy(s->bo);
    memset(s, 0, sizeof *s);
}

static int create_bo_pool(struct P3Kms *k) {
    for (int i = 0; i < P3_UPPER_SLOTS; i++)
        if (!make_bo_slot(k, &k->upper[i])) return 0;
    for (int i = 0; i < P3_LOWER_SLOTS; i++)
        if (!make_bo_slot(k, &k->lower[i])) return 0;
    return 1;
}

/* ---- EGL/GLES initialization and EGLImage import ------------------------- */
static struct P3Kms *g_loading_kms;

static void *kms_gl_get_proc(const char *name) {
    struct P3Kms *k = g_loading_kms;
    if (!k || !k->egl_get_proc_address || !name) return NULL;
    void (*p)(void) = k->egl_get_proc_address(name);
    void *out = NULL;
    memcpy(&out, &p, sizeof out);
    return out;
}

static int load_gl_import(struct P3Kms *k) {
    void (*p)(void);
    p = k->egl_get_proc_address("glGenTextures"); memcpy(&k->glGenTextures, &p, sizeof p);
    p = k->egl_get_proc_address("glDeleteTextures"); memcpy(&k->glDeleteTextures, &p, sizeof p);
    p = k->egl_get_proc_address("glBindTexture"); memcpy(&k->glBindTexture, &p, sizeof p);
    p = k->egl_get_proc_address("glTexParameteri"); memcpy(&k->glTexParameteri, &p, sizeof p);
    p = k->egl_get_proc_address("glEGLImageTargetTexture2DOES");
    memcpy(&k->glEGLImageTargetTexture2DOES, &p, sizeof p);
    p = k->egl_get_proc_address("glFlush"); memcpy(&k->glFlush, &p, sizeof p);
    p = k->egl_get_proc_address("glFinish"); memcpy(&k->glFinish, &p, sizeof p);
    p = k->egl_get_proc_address("glBindFramebuffer"); memcpy(&k->glBindFramebuffer, &p, sizeof p);
    p = k->egl_get_proc_address("glClearColor"); memcpy(&k->glClearColor, &p, sizeof p);
    p = k->egl_get_proc_address("glClear"); memcpy(&k->glClear, &p, sizeof p);
    p = k->egl_get_proc_address("glViewport"); memcpy(&k->glViewport, &p, sizeof p);
    p = k->egl_get_proc_address("glDisable"); memcpy(&k->glDisable, &p, sizeof p);
    p = k->egl_get_proc_address("glDepthMask"); memcpy(&k->glDepthMask, &p, sizeof p);
    p = k->egl_get_proc_address("glColorMask"); memcpy(&k->glColorMask, &p, sizeof p);
    p = k->egl_get_proc_address("glGetError"); memcpy(&k->glGetError, &p, sizeof p);
    if (!k->glGenTextures || !k->glDeleteTextures || !k->glBindTexture ||
        !k->glTexParameteri || !k->glEGLImageTargetTexture2DOES || !k->glFlush ||
        !k->glFinish || !k->glBindFramebuffer || !k->glClearColor || !k->glClear ||
        !k->glViewport || !k->glDisable || !k->glDepthMask || !k->glColorMask ||
        !k->glGetError) {
        kms_set_err(k, "required GLES import/clear entry points unavailable");
        return 0;
    }
    return 1;
}

static int egl_setup(struct P3Kms *k) {
    k->dpy = k->egl_get_display((P3EGLNativeDisplayType)k->gbm);
    if (k->dpy == P3EGL_NO_DISPLAY) { kms_set_err(k, "eglGetDisplay(GBM) failed"); return 0; }
    P3EGLint maj = 0, min = 0;
    if (!k->egl_initialize(k->dpy, &maj, &min)) { kms_set_err(k, "eglInitialize failed 0x%x", k->egl_get_error()); return 0; }
    k->egl_initialized = 1;
    const char *exts = k->egl_query_string(k->dpy, P3EGL_EXTENSIONS);
    const char *vendor = k->egl_query_string(k->dpy, P3EGL_VENDOR);
    const char *ver = k->egl_query_string(k->dpy, P3EGL_VERSION);
    k->native_fence_ext = exts && strstr(exts, "EGL_ANDROID_native_fence_sync");
    /* EGL extension entry points are specified through eglGetProcAddress;
     * SDL_LoadFunction is only for core exported symbols. */
    {
        void (*p)(void) = k->egl_get_proc_address("eglCreateImageKHR");
        if (p) memcpy(&k->egl_create_image, &p, sizeof p);
        p = k->egl_get_proc_address("eglDestroyImageKHR");
        if (p) memcpy(&k->egl_destroy_image, &p, sizeof p);
    }
    if (k->native_fence_ext) {
        void (*p)(void) = k->egl_get_proc_address("eglCreateSyncKHR");
        if (p) memcpy(&k->egl_create_sync, &p, sizeof p);
        p = k->egl_get_proc_address("eglDestroySyncKHR");
        if (p) memcpy(&k->egl_destroy_sync, &p, sizeof p);
        p = k->egl_get_proc_address("eglDupNativeFenceFDANDROID");
        if (p) memcpy(&k->egl_dup_native_fence_fd, &p, sizeof p);
        if (!k->egl_create_sync || !k->egl_destroy_sync || !k->egl_dup_native_fence_fd)
            k->native_fence_ext = 0;
    }
    if (!k->egl_bind_api(P3EGL_OPENGL_ES_API)) { kms_set_err(k, "eglBindAPI(ES) failed"); return 0; }
    k->egl_bound = 1;
    P3EGLint cfg_attr[] = {
        P3EGL_SURFACE_TYPE, P3EGL_WINDOW_BIT,
        P3EGL_RENDERABLE_TYPE, P3EGL_OPENGL_ES3_BIT,
        P3EGL_RED_SIZE, 8, P3EGL_GREEN_SIZE, 8, P3EGL_BLUE_SIZE, 8,
        P3EGL_ALPHA_SIZE, 8, P3EGL_NONE
    };
    P3EGLint ncfg = 0;
    if (!k->egl_choose_config(k->dpy, cfg_attr, &k->cfg, 1, &ncfg) || ncfg < 1) {
        kms_set_err(k, "no ES3 EGL config (0x%x)", k->egl_get_error());
        return 0;
    }
    P3EGLint ctx_attr[] = { P3EGL_CONTEXT_CLIENT_VERSION, 3, P3EGL_NONE };
    k->ctx = k->egl_create_context(k->dpy, k->cfg, P3EGL_NO_CONTEXT, ctx_attr);
    if (k->ctx == P3EGL_NO_CONTEXT) { kms_set_err(k, "eglCreateContext failed (0x%x)", k->egl_get_error()); return 0; }
    if (!k->egl_make_current(k->dpy, P3EGL_NO_SURFACE, P3EGL_NO_SURFACE, k->ctx)) {
        kms_set_err(k, "eglMakeCurrent surfaceless failed (0x%x)", k->egl_get_error());
        return 0;
    }
    k->egl_current = 1;
    fprintf(stderr, "[kms][egl] %d.%d vendor=%s version=%s native_fence=%d\n",
            maj, min, vendor ? vendor : "?", ver ? ver : "?", k->native_fence_ext);
    if (!load_gl_import(k)) return 0;
    g_loading_kms = k;
    int ok = rgds_gles_open(kms_gl_get_proc);
    g_loading_kms = NULL;
    if (!ok) { kms_set_err(k, "rgds_gles_open failed: %s", rgds_gles_error()); return 0; }
    k->gles_opened = 1;
    fprintf(stderr, "[kms][gles] renderer=%s\n", rgds_gles_renderer() ? rgds_gles_renderer() : "?");
    return 1;
}

static int import_bo_slot(struct P3Kms *k, struct P3BoSlot *s) {
    s->image = k->egl_create_image(k->dpy, P3EGL_NO_CONTEXT, P3EGL_NATIVE_PIXMAP_KHR,
                                   (P3EGLClientBuffer)s->bo, NULL);
    if (s->image == P3EGL_NO_IMAGE_KHR) {
        kms_set_err(k, "eglCreateImageKHR failed (0x%x)", k->egl_get_error());
        return 0;
    }
    k->glGenTextures(1, &s->tex);
    if (!s->tex) { kms_set_err(k, "glGenTextures failed"); return 0; }
    k->glBindTexture(GL_TEXTURE_2D, s->tex);
    k->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    k->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    k->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    k->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    k->glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, s->image);
    GLenum e = k->glGetError();
    if (e != GL_NO_ERROR) { kms_set_err(k, "glEGLImageTargetTexture2DOES error 0x%x", e); return 0; }
    return 1;
}

static int import_all_and_bind_fbos(struct P3Kms *k) {
    for (int i = 0; i < P3_UPPER_SLOTS; i++)
        if (!import_bo_slot(k, &k->upper[i])) return 0;
    for (int i = 0; i < P3_LOWER_SLOTS; i++)
        if (!import_bo_slot(k, &k->lower[i])) return 0;
    unsigned uptex[P3_UPPER_SLOTS], lowtex[P3_LOWER_SLOTS];
    for (int i = 0; i < P3_UPPER_SLOTS; i++) uptex[i] = k->upper[i].tex;
    for (int i = 0; i < P3_LOWER_SLOTS; i++) lowtex[i] = k->lower[i].tex;
    if (!rgds_gles_open_scanout_upper(uptex, P3_UPPER_SLOTS, k->width, k->height)) {
        kms_set_err(k, "open scanout upper failed: %s", rgds_gles_error());
        return 0;
    }
    if (!rgds_gles_open_scanout_lower(lowtex, P3_LOWER_SLOTS, k->width, k->height)) {
        kms_set_err(k, "open scanout lower failed: %s", rgds_gles_error());
        return 0;
    }
    return 1;
}

static void clear_all_slots(struct P3Kms *k) {
    k->glDisable(GL_DEPTH_TEST);
    k->glDisable(GL_SCISSOR_TEST);
    k->glDisable(GL_BLEND);
    k->glDepthMask(GL_TRUE);
    k->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    k->glViewport(0, 0, k->width, k->height);
    k->glClearColor(0, 0, 0, 1);
    for (int i = 0; i < P3_UPPER_SLOTS; i++) {
        if (!rgds_gles_bind_scanout_fbo(0, i)) continue;
        k->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    for (int i = 0; i < P3_LOWER_SLOTS; i++) {
        if (!rgds_gles_bind_scanout_fbo(1, i)) continue;
        k->glClear(GL_COLOR_BUFFER_BIT);
    }
    rgds_gles_select_scanout_upper(-1);
}

/* ---- Atomic request construction / TEST_ONLY / activation --------------- */
static drmModeAtomicReqPtr build_req(struct P3Kms *k, int panel_mask,
                                     const uint32_t fbs[2], const int fences[2],
                                     int include_modeset, int rotation_variant,
                                     int disable_and_reset) {
    drmModeAtomicReqPtr req = k->atomic_alloc();
    if (!req) return NULL;
    for (int i = 0; i < 2; i++) {
        if (!(panel_mask & (1 << i))) continue;
        const struct P3DiscoveredPanel *d = &k->panels[i];
        if (disable_and_reset) {
            if (k->prop[i].has_rotation &&
                k->atomic_add_prop(req, d->plane_id, k->prop[i].rotation, DRM_MODE_ROTATE_0) < 0)
                goto fail;
            if (k->atomic_add_prop(req, d->plane_id, k->prop[i].plane_crtc, 0) < 0 ||
                k->atomic_add_prop(req, d->plane_id, k->prop[i].plane_fb, 0) < 0 ||
                k->atomic_add_prop(req, d->connector_id, k->prop[i].conn_crtc, 0) < 0 ||
                k->atomic_add_prop(req, d->crtc_id, k->prop[i].crtc_active, 0) < 0 ||
                k->atomic_add_prop(req, d->crtc_id, k->prop[i].crtc_mode, 0) < 0)
                goto fail;
            continue;
        }
        if (include_modeset) {
            if (!k->mode_blobs[i] ||
                k->atomic_add_prop(req, d->connector_id, k->prop[i].conn_crtc, d->crtc_id) < 0 ||
                k->atomic_add_prop(req, d->crtc_id, k->prop[i].crtc_active, 1) < 0 ||
                k->atomic_add_prop(req, d->crtc_id, k->prop[i].crtc_mode, k->mode_blobs[i]) < 0)
                goto fail;
        }
        if (!fbs[i] ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].plane_crtc, d->crtc_id) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].plane_fb, fbs[i]) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].src_x, 0) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].src_y, 0) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].src_w, (uint64_t)KMS_W << 16) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].src_h, (uint64_t)KMS_H << 16) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].crtc_x, 0) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].crtc_y, 0) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].crtc_w, KMS_W) < 0 ||
            k->atomic_add_prop(req, d->plane_id, k->prop[i].crtc_h, KMS_H) < 0)
            goto fail;
        if (k->prop[i].has_rotation) {
            uint64_t rot = DRM_MODE_ROTATE_0 |
                (rotation_variant ? DRM_MODE_REFLECT_Y : 0);
            if (k->atomic_add_prop(req, d->plane_id, k->prop[i].rotation, rot) < 0)
                goto fail;
        } else if (rotation_variant) {
            goto fail;
        }
        if (k->prop[i].has_alpha &&
            k->atomic_add_prop(req, d->plane_id, k->prop[i].alpha, 0xffff) < 0)
            goto fail;
        if (k->prop[i].has_in_fence && fences && fences[i] >= 0 &&
            k->atomic_add_prop(req, d->plane_id, k->prop[i].in_fence, (uint64_t)fences[i]) < 0)
            goto fail;
    }
    return req;
fail:
    k->atomic_free(req);
    return NULL;
}

static int test_only_variant(struct P3Kms *k, int reflect, int *out_errno) {
    uint32_t fbs[2] = { k->upper[0].fb_id, k->lower[0].fb_id };
    drmModeAtomicReqPtr req = build_req(k, 3, fbs, NULL, 1, reflect, 0);
    if (!req) { if (out_errno) *out_errno = EINVAL; return 0; }
    errno = 0;
    int ret = k->atomic_commit(k->fd, req,
                DRM_MODE_ATOMIC_TEST_ONLY | DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
    k->atomic_free(req);
    if (out_errno) *out_errno = ret ? (errno ? errno : -ret) : 0;
    return ret == 0;
}

static int make_mode_blobs(struct P3Kms *k) {
    for (int i = 0; i < 2; i++) {
        if (k->mode_blobs[i]) { k->destroy_blob(k->fd, k->mode_blobs[i]); k->mode_blobs[i] = 0; }
        if (k->create_blob(k->fd, &k->modes[i], sizeof k->modes[i], &k->mode_blobs[i]) != 0) {
            kms_set_err(k, "mode blob creation failed: %s", strerror(errno));
            return 0;
        }
    }
    return 1;
}

static void read_events(struct P3Kms *k, uint64_t now_ns) {
    if (k->fd < 0) return;
    char buf[1024];
    for (;;) {
        ssize_t n = read(k->fd, buf, sizeof buf);
        if (n <= 0) break;
        size_t off = 0;
        while (off + sizeof(struct drm_event) <= (size_t)n) {
            struct drm_event *e = (struct drm_event *)(buf + off);
            if (e->length < sizeof(struct drm_event) || off + e->length > (size_t)n) break;
            if (e->type == DRM_EVENT_FLIP_COMPLETE &&
                e->length >= sizeof(struct drm_event_vblank)) {
                struct drm_event_vblank *vb = (struct drm_event_vblank *)e;
                int panel = vb->crtc_id == k->crtc_ids[0] ? 0 :
                            vb->crtc_id == k->crtc_ids[1] ? 1 : -1;
                uint64_t ts = (uint64_t)vb->tv_sec * 1000000000ull +
                              (uint64_t)vb->tv_usec * 1000ull;
                uint64_t seq = (uint64_t)(uintptr_t)vb->user_data;
                if (panel >= 0)
                    p3_present_flip_event(&k->present, panel, seq, ts);
            }
            off += e->length;
        }
    }
    uint64_t timeout_ns = 100000000ull;
    const char *tv = getenv("RGDS_KMS_FLIP_TIMEOUT_MS");
    if (tv && *tv) {
        int ms = atoi(tv);
        if (ms > 0 && ms <= 5000) timeout_ns = (uint64_t)ms * 1000000ull;
    }
    for (int panel = 0; panel < 2; panel++) {
        if (k->present.panel[panel].flip.pending &&
            !k->present.panel[panel].flip.timed_out) {
            if (p3_present_timeout(&k->present, panel, now_ns, timeout_ns))
                fprintf(stderr, "[kms] CRTC %s flip timeout; BO retained (slot=%d seq=%llu)\n",
                        panel == 0 ? "top" : "bottom",
                        k->present.panel[panel].flip.slot,
                        (unsigned long long)k->present.panel[panel].flip.seq);
        }
    }
}

static int activate_live(struct P3Kms *k, uint64_t now_ns, int tracking) {
    uint64_t seq = ++k->seq_counter;
    if (tracking) {
        if (!p3_present_activate_begin(&k->present, 0, 0, seq, now_ns)) {
            kms_set_err(k, "activation state transaction rejected");
            return 0;
        }
    }
    uint32_t fbs[2] = { k->upper[0].fb_id, k->lower[0].fb_id };
    drmModeAtomicReqPtr req = build_req(k, 3, fbs, NULL, 1, k->rotation_variant, 0);
    if (!req) {
        if (tracking) p3_present_fail(&k->present, "activation request build failed", now_ns);
        kms_set_err(k, "activation request build failed");
        return 0;
    }
    uint32_t flags = tracking ?
        (DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_PAGE_FLIP_EVENT) :
        DRM_MODE_ATOMIC_ALLOW_MODESET; /* blocking re-activate on resume */
    errno = 0;
    int ret = k->atomic_commit(k->fd, req, flags,
                               tracking ? (void *)(uintptr_t)seq : NULL);
    k->atomic_free(req);
    if (ret != 0) {
        int e = errno ? errno : -ret;
        if (tracking) p3_present_fail(&k->present, "activate commit rejected", now_ns);
        kms_set_err(k, "activate commit rejected: %s", strerror(e));
        return 0;
    }
    if (tracking) p3_present_activate_complete(&k->present);
    k->active = 1;
    k->planes_configured = 1;
    return 1;
}

static int make_fence_fd(struct P3Kms *k, int panel) {
    if (k->native_fence_ext && k->prop[panel].has_in_fence) {
        P3EGLSyncKHR sync = k->egl_create_sync(k->dpy, P3EGL_SYNC_NATIVE_FENCE_ANDROID, NULL);
        if (sync != P3EGL_NO_SYNC_KHR) {
            k->glFlush();
            int fd = k->egl_dup_native_fence_fd(k->dpy, sync);
            k->egl_destroy_sync(k->dpy, sync);
            if (fd >= 0) return fd;
            kms_set_err(k, "native fence fd unavailable; using glFinish fallback");
        }
    }
    k->glFinish();
    if (k->glfinish_fallback++ == 0)
        fprintf(stderr, "[kms] IN_FENCE_FD path unavailable; using glFinish fallback (counted)\n");
    return -1;
}

/* ---- Open sequence ------------------------------------------------------- */
static int open_fd_and_panels(struct P3Kms *k) {
    if (!find_card_and_panels(k)) return 0;
    int xrgb_ok = k->panels[0].xrgb_supported && k->panels[1].xrgb_supported;
    int argb_ok = k->panels[0].argb_supported && k->panels[1].argb_supported;
    /* ARGB8888 primary is rejected by VOP2 when CRTC background_color != 0. */
    if (argb_ok && ((k->prop[0].has_background_color && k->prop[0].background_color) ||
                    (k->prop[1].has_background_color && k->prop[1].background_color))) {
        fprintf(stderr, "[kms] ARGB8888 rejected: CRTC background_color non-zero\n");
        argb_ok = 0;
    }
    const char *fmt_env = getenv("RGDS_KMS_FORMAT");
    k->argb_requested = fmt_env && (!strcmp(fmt_env, "argb8888") || !strcmp(fmt_env, "ARGB8888"));
    k->format = p3_choose_format(xrgb_ok, argb_ok, k->argb_requested);
    if (!k->format) {
        kms_set_err(k, "no common primary plane format (need XRGB8888 or ARGB8888)");
        return 0;
    }
    k->drm_format = k->format == P3_FMT_ARGB8888 ? DRM_FORMAT_ARGB8888 : DRM_FORMAT_XRGB8888;
    k->gbm_format = k->format == P3_FMT_ARGB8888 ? P3GBM_FORMAT_ARGB8888 : P3GBM_FORMAT_XRGB8888;
    k->linear_modifier = DRM_FORMAT_MOD_LINEAR;
    const char *rot_env = getenv("RGDS_KMS_ROTATION");
    k->req_reflect = rot_env && (!strcmp(rot_env, "reflect_y") || !strcmp(rot_env, "REFLECT_Y"));
    fprintf(stderr, "[kms] format=%s rotation_request=%s\n",
            k->format == P3_FMT_ARGB8888 ? "ARGB8888" : "XRGB8888",
            k->req_reflect ? "reflect_y" : "upright");
    if (!make_mode_blobs(k)) return 0;
    return 1;
}

int p3_kms_open(struct P3Kms **out, char *reason, size_t reason_sz) {
    if (!out) return 0;
    *out = NULL;
    if (reason && reason_sz) reason[0] = 0;
    struct P3Kms *k = calloc(1, sizeof *k);
    if (!k) { if (reason && reason_sz) snprintf(reason, reason_sz, "kms allocation failed"); return 0; }
    k->fd = -1;
    for (int i = 0; i < 4; i++) k->touch.fd[i] = -1;
    k->width = KMS_W; k->height = KMS_H;
    p3_present_init(&k->present);
    uint64_t now = kms_mono_ns();
    p3_present_request(&k->present, 1, now, 3);
    if (!load_drm(k) || !load_gbm(k) || !load_egl(k)) goto fail;
    if (!p3_present_may_attempt(&k->present, now)) {
        kms_set_err(k, "kms attempt rejected by retry policy");
        goto fail;
    }
    if (!open_fd_and_panels(k)) {
        /* fd may be open if failure after master; keep close path safe */
        goto fail;
    }
    k->err[0] = 0;
    /* KMS owns DRM directly, so SDL will not expose its patched evdev touch.
     * Open our own lower-panel evdev touchscreen before activating; if no
     * touchscreen is available (and the caller did not explicitly opt out),
     * fail closed to SDL so input is never silently lost. */
    p3_kms_touch_open(k);
    {
        int any = 0;
        for (int i = 0; i < 4; i++) if (k->touch.fd[i] >= 0) any = 1;
        const char *inp = getenv("RGDS_KMS_INPUT");
        int optout = inp && !strcmp(inp, "none");
        if (!any && !optout) {
            kms_set_err(k, "no lower touchscreen evdev found; KMS disabled to preserve input (override RGDS_KMS_INPUT=none only if input is provided externally)");
            goto fail;
        }
    }
    if (!p3_present_mark_acquired(&k->present)) { kms_set_err(k, "state acquired rejected"); goto fail; }
    if (!p3_present_mark_preparing(&k->present)) { kms_set_err(k, "state preparing rejected"); goto fail; }
    k->gbm = k->gbm_create_device(k->fd);
    if (!k->gbm) { kms_set_err(k, "gbm_create_device failed: %s", strerror(errno)); goto fail; }
    if (!create_bo_pool(k)) goto fail;
    if (!egl_setup(k)) goto fail;
    if (!import_all_and_bind_fbos(k)) goto fail;
    clear_all_slots(k);
    /* TEST_ONLY both orientation variants (never assumes REFLECT_Y). */
    int upright_err = 0, reflect_err = 0;
    int upright_ok = test_only_variant(k, 0, &upright_err);
    int reflect_ok = k->prop[0].has_rotation && k->prop[1].has_rotation &&
                     test_only_variant(k, 1, &reflect_err);
    fprintf(stderr, "[kms] TEST_ONLY upright=%d (%s) reflect_y=%d (%s)\n",
            upright_ok, upright_ok ? "ok" : strerror(upright_err ? upright_err : EINVAL),
            reflect_ok, reflect_ok ? "ok" : (k->prop[0].has_rotation ? strerror(reflect_err ? reflect_err : EINVAL) : "no rotation property"));
    int rot = p3_choose_rotation(upright_ok, reflect_ok, k->req_reflect);
    if (rot < 0) {
        kms_set_err(k, "TEST_ONLY rejected both ROTATE_0 and REFLECT_Y");
        goto fail;
    }
    k->rotation_variant = rot;
    fprintf(stderr, "[kms] rotation selected=%s\n", rot ? "REFLECT_Y" : "ROTATE_0");
    if (!p3_present_mark_prepared(&k->present)) { kms_set_err(k, "state prepared rejected"); goto fail; }
    now = kms_mono_ns();
    if (!activate_live(k, now, 1)) goto fail;
    /* Drain initial activation flip events so the first pose can commit. */
    for (int i = 0; i < 20 && p3_present_pending_count(&k->present); i++) {
        struct pollfd pf = { .fd = k->fd, .events = POLLIN };
        poll(&pf, 1, 10);
        read_events(k, kms_mono_ns());
    }
    if (p3_present_pending_count(&k->present))
        fprintf(stderr, "[kms] activation flip events incomplete (pending=%d)\n",
                p3_present_pending_count(&k->present));
    fprintf(stderr, "[kms] ACTIVE card=%s top/bottom planes committed; backend=kms effective=kms\n",
            k->card_path);
    *out = k;
    return 1;
fail:
    if (reason && reason_sz) snprintf(reason, reason_sz, "%s",
        k->err[0] ? k->err : "kms initialization failed");
    fprintf(stderr, "[kms] initialization failed, falling back to SDL: %s\n",
            k->err[0] ? k->err : "unknown");
    p3_present_fail(&k->present, k->err[0] ? k->err : "kms init failed", kms_mono_ns());
    /* Copy before close clears. */
    char saved[P3_REASON_MAX];
    snprintf(saved, sizeof saved, "%s", k->err[0] ? k->err : "kms init failed");
    p3_kms_close(k);
    if (reason && reason_sz) snprintf(reason, reason_sz, "%s", saved);
    return 0;
}

/* ---- Teardown ------------------------------------------------------------ */
static void touch_close(struct P3Kms *k);

static void disable_and_reset_planes(struct P3Kms *k) {
    if (k->fd < 0 || !k->master || k->crtc_count != 2) return;
    drmModeAtomicReqPtr req = build_req(k, 3, NULL, NULL, 0, 0, 1);
    if (!req) { fprintf(stderr, "[kms] teardown request build failed\n"); return; }
    errno = 0;
    int ret = k->atomic_commit(k->fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
    k->atomic_free(req);
    if (ret != 0)
        fprintf(stderr, "[kms] teardown plane disable/rotation reset failed: %s\n", strerror(errno));
    else
        fprintf(stderr, "[kms] planes disabled and rotation reset to ROTATE_0\n");
}

void p3_kms_close(struct P3Kms *k) {
    if (!k) return;
    if (k->fd >= 0) {
        for (int i = 0; i < 50 && p3_present_pending_count(&k->present); i++) {
            read_events(k, kms_mono_ns());
            if (!p3_present_pending_count(&k->present)) break;
            struct pollfd pf = { .fd = k->fd, .events = POLLIN };
            poll(&pf, 1, 2);
            read_events(k, kms_mono_ns());
        }
        if (p3_present_pending_count(&k->present))
            fprintf(stderr, "[kms] teardown with %d unresolved flip(s); closing master releases scanout\n",
                    p3_present_pending_count(&k->present));
        if (k->planes_configured && k->master) {
            disable_and_reset_planes(k);
            k->planes_configured = 0;
            k->active = 0;
        }
    }
    if (k->gles_opened) { rgds_gles_close(); k->gles_opened = 0; }
    if (k->egl_current && k->dpy && k->glDeleteTextures && k->glBindTexture) {
        for (int i = 0; i < P3_UPPER_SLOTS; i++)
            if (k->upper[i].tex) { k->glBindTexture(GL_TEXTURE_2D, k->upper[i].tex); k->glDeleteTextures(1, &k->upper[i].tex); }
        for (int i = 0; i < P3_LOWER_SLOTS; i++)
            if (k->lower[i].tex) { k->glBindTexture(GL_TEXTURE_2D, k->lower[i].tex); k->glDeleteTextures(1, &k->lower[i].tex); }
        for (int i = 0; i < P3_UPPER_SLOTS; i++)
            if (k->upper[i].image && k->egl_destroy_image) { k->egl_destroy_image(k->dpy, k->upper[i].image); k->upper[i].image = NULL; }
        for (int i = 0; i < P3_LOWER_SLOTS; i++)
            if (k->lower[i].image && k->egl_destroy_image) { k->egl_destroy_image(k->dpy, k->lower[i].image); k->lower[i].image = NULL; }
    }
    if (k->egl_current && k->dpy && k->egl_make_current)
        k->egl_make_current(k->dpy, P3EGL_NO_SURFACE, P3EGL_NO_SURFACE, P3EGL_NO_CONTEXT);
    if (k->ctx && k->dpy && k->egl_destroy_context) k->egl_destroy_context(k->dpy, k->ctx);
    if (k->egl_initialized && k->dpy && k->egl_terminate) k->egl_terminate(k->dpy);
    k->ctx = NULL; k->dpy = NULL; k->egl_current = 0; k->egl_initialized = 0;
    for (int i = 0; i < P3_UPPER_SLOTS; i++) destroy_bo_slot(k, &k->upper[i]);
    for (int i = 0; i < P3_LOWER_SLOTS; i++) destroy_bo_slot(k, &k->lower[i]);
    if (k->gbm && k->gbm_device_destroy) k->gbm_device_destroy(k->gbm);
    k->gbm = NULL;
    if (k->fd >= 0) {
        for (int i = 0; i < 2; i++)
            if (k->mode_blobs[i] && k->destroy_blob) { k->destroy_blob(k->fd, k->mode_blobs[i]); k->mode_blobs[i] = 0; }
    }
    if (k->fd >= 0 && k->master && k->drop_master) { k->drop_master(k->fd); k->master = 0; }
    if (k->fd >= 0) { close(k->fd); k->fd = -1; }
    if (k->libgbm) SDL_UnloadObject(k->libgbm);
    if (k->libegl) SDL_UnloadObject(k->libegl);
    if (k->libdrm) SDL_UnloadObject(k->libdrm);
    k->libdrm = k->libgbm = k->libegl = NULL;
    touch_close(k);
    if (k->present.state != P3_STATE_TORN_DOWN) {
        p3_present_teardown(&k->present);
        fprintf(stderr, "[kms] summary flips top=%llu bottom=%llu events top=%llu bottom=%llu "
                "rejected=%llu timeouts=%llu stale=%llu ooo=%llu glfinish_fallback=%llu skew_max_ns=%llu\n",
                (unsigned long long)k->present.flip_requests[0],
                (unsigned long long)k->present.flip_requests[1],
                (unsigned long long)k->present.flip_events[0],
                (unsigned long long)k->present.flip_events[1],
                (unsigned long long)k->present.commit_rejected,
                (unsigned long long)k->present.timeouts,
                (unsigned long long)k->present.stale_events,
                (unsigned long long)k->present.out_of_order_events,
                (unsigned long long)k->glfinish_fallback,
                (unsigned long long)k->present.max_abs_skew_ns);
    }
    free(k);
}

const struct P3Present *p3_kms_present(const struct P3Kms *k) {
    return k ? &k->present : NULL;
}

int p3_kms_take_rerender(struct P3Kms *k) {
    if (!k || !k->present.needs_rerender) return 0;
    k->present.needs_rerender = 0;
    return 1;
}

static int kms_try_recover(struct P3Kms *k, uint64_t now_ns);

void p3_kms_poll(struct P3Kms *k, uint64_t now_ns) {
    if (!k) return;
    read_events(k, now_ns);
    p3_present_reap(&k->present);
    if (k->present.state == P3_STATE_RECOVERING && k->active)
        kms_try_recover(k, now_ns);
}

void p3_kms_wait_panel(struct P3Kms *k, int panel, int timeout_ms, uint64_t now_ns) {
    if (!k || k->fd < 0 || panel < 0 || panel > 1) return;
    uint64_t end = kms_mono_ns() + (uint64_t)(timeout_ms > 0 ? timeout_ms : 0) * 1000000ull;
    while (k->present.panel[panel].flip.pending) {
        read_events(k, now_ns);
        if (!k->present.panel[panel].flip.pending) break;
        if (kms_mono_ns() >= end) break;
        struct pollfd pf = { .fd = k->fd, .events = POLLIN };
        poll(&pf, 1, timeout_ms > 0 ? timeout_ms : 0);
        now_ns = kms_mono_ns();
        read_events(k, now_ns);
    }
    p3_present_reap(&k->present);
}

static int acquire_slot_wait(struct P3Kms *k, int panel, int wait_ms, uint64_t now_ns,
                             int excluded_slot, int *slot) {
    uint64_t end = kms_mono_ns() + (uint64_t)(wait_ms > 0 ? wait_ms : 0) * 1000000ull;
    for (;;) {
        read_events(k, now_ns);
        p3_present_reap(&k->present);
        int ok = panel == 0 ?
            (excluded_slot >= 0 ?
                p3_present_acquire_upper_excluding(&k->present, now_ns, excluded_slot, slot) :
                p3_present_acquire_upper(&k->present, now_ns, slot)) :
            p3_present_acquire_lower(&k->present, now_ns, slot);
        if (ok) return 1;
        if (kms_mono_ns() >= end) return 0;
        struct pollfd pf = { .fd = k->fd, .events = POLLIN };
        poll(&pf, 1, wait_ms > 20 ? 5 : wait_ms);
        now_ns = kms_mono_ns();
    }
}

int p3_kms_upper_direct_allowed(const struct P3Kms *k, int width, int height,
                                int filter_active, int menu_dim, int overlay_active) {
    if (!k || !k->active) return 0;
    if (p3_present_upper_mode(&k->present, width == KMS_W && height == KMS_H,
                              filter_active, menu_dim, overlay_active) != P3_UPPER_KMS_DIRECT)
        return 0;
    return rgds_gles_can_direct_upper(width, height);
}

int p3_kms_begin_direct_upper(struct P3Kms *k, uint64_t now_ns) {
    if (!k || !k->active) return -1;
    int slot = -1;
    if (!acquire_slot_wait(k, 0, 8, now_ns, -1, &slot)) {
        fprintf(stderr, "[kms] upper pool busy (3 BOs still drawing/queued/shown); pose not drawn\n");
        return -1;
    }
    if (!rgds_gles_select_scanout_upper(slot)) {
        p3_present_cancel_slot(&k->present, 0, slot);
        fprintf(stderr, "[kms] cannot select scanout upper slot %d\n", slot);
        return -1;
    }
    return slot;
}

void p3_kms_discard_upper(struct P3Kms *k, int slot, uint64_t now_ns) {
    if (!k || slot < 0) return;
    rgds_gles_select_scanout_upper(-1);
    p3_present_cancel_slot(&k->present, 0, slot);
    if(rgds_gles_present_top_scanout_slot()==slot)
        rgds_gles_restore_present_top(k->present.panel[0].shown);
    p3_kms_poll(k, now_ns);
}

static int present_upper_slot(struct P3Kms *k, int slot, uint64_t now_ns) {
    int panel = 0;
    rgds_gles_select_scanout_upper(-1);
    uint32_t fb = k->upper[slot].fb_id;
    uint64_t seq = ++k->seq_counter;
    if (!p3_present_commit_begin(&k->present, panel, slot, seq, fb, now_ns)) {
        fprintf(stderr, "[kms] top commit_begin rejected (previous flip pending or slot not drawing)\n");
        p3_present_cancel_slot(&k->present, panel, slot);
        return 0;
    }
    int fd = make_fence_fd(k, panel);
    int fences[2] = { fd, -1 };
    uint32_t fbs[2] = { fb, 0 };
    drmModeAtomicReqPtr req = build_req(k, 1 << panel, fbs, fences, 0, k->rotation_variant, 0);
    if (!req) {
        if (fd >= 0) close(fd);
        p3_present_commit_result(&k->present, panel, 0);
        fprintf(stderr, "[kms] top atomic request build failed\n");
        return 0;
    }
    errno = 0;
    int ret = k->atomic_commit(k->fd, req,
                DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT,
                (void *)(uintptr_t)seq);
    int e = errno;
    k->atomic_free(req);
    if (ret != 0 && fd >= 0) {
        /* Some atomic drivers expose IN_FENCE_FD but reject native fence
         * descriptors. Retry this unchanged frame once after a CPU wait. */
        fprintf(stderr, "[kms] top IN_FENCE_FD rejected (%s); retrying with glFinish\n",
                strerror(e ? e : EINVAL));
        close(fd); fd = -1;
        k->glFinish();
        fences[0] = -1;
        req = build_req(k, 1 << panel, fbs, fences, 0, k->rotation_variant, 0);
        if (req) {
            errno = 0;
            ret = k->atomic_commit(k->fd, req,
                    DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT,
                    (void *)(uintptr_t)seq);
            e = errno;
            k->atomic_free(req);
            k->native_fence_ext = 0;
            k->glfinish_fallback++;
        }
    }
    if (fd >= 0) close(fd);
    p3_present_commit_result(&k->present, panel, ret == 0);
    if (ret != 0) {
        if(rgds_gles_present_top_scanout_slot()==slot)
            rgds_gles_restore_present_top(k->present.panel[0].shown);
        fprintf(stderr, "[kms] top flip rejected: %s (slot=%d)\n", strerror(e ? e : EINVAL), slot);
        return 0;
    }
    return 1;
}

int p3_kms_present_upper(struct P3Kms *k, int slot, uint64_t now_ns) {
    if (!k || !k->active || slot < 0 || slot >= P3_UPPER_SLOTS) return 0;
    p3_kms_poll(k, now_ns);
    return present_upper_slot(k, slot, now_ns);
}

int p3_kms_begin_composed_upper(struct P3Kms *k, uint64_t now_ns, int with_overlay) {
    if (!k || !k->active) return -1;
    if (k->present.panel[P3_PANEL_TOP].flip.pending) {
        struct pollfd pf = { .fd = k->fd, .events = POLLIN };
        (void)poll(&pf, 1, 8);
        read_events(k, kms_mono_ns());
        if (k->present.panel[P3_PANEL_TOP].flip.pending) return -1;
    }
    int slot = -1;
    int source_slot=rgds_gles_present_top_scanout_slot();
    if (!acquire_slot_wait(k, 0, 8, now_ns, source_slot, &slot)) {
        fprintf(stderr, "[kms] composed upper pool busy\n");
        return -1;
    }
    rgds_gles_select_scanout_upper(-1);
    if (!rgds_gles_compose_scanout_upper(slot, KMS_W, KMS_H, with_overlay)) {
        p3_present_cancel_slot(&k->present, 0, slot);
        fprintf(stderr, "[kms] composed upper failed: %s\n", rgds_gles_error());
        return -1;
    }
    return slot;
}

int p3_kms_present_composed_upper(struct P3Kms *k, uint64_t now_ns, int with_overlay) {
    int slot = p3_kms_begin_composed_upper(k, now_ns, with_overlay);
    if (slot < 0) return 0;
    return p3_kms_present_upper(k, slot, now_ns);
}

int p3_kms_present_lower(struct P3Kms *k, uint64_t now_ns) {
    if (!k || !k->active) return 1;
    int slot = -1;
    if (!acquire_slot_wait(k, 1, 30, now_ns, -1, &slot)) {
        fprintf(stderr, "[kms] lower pool busy (>30ms); dirty update retained for retry\n");
        return 0;
    }
    if (!rgds_gles_draw_lower_scanout(slot, KMS_W, KMS_H)) {
        p3_present_cancel_slot(&k->present, 1, slot);
        fprintf(stderr, "[kms] lower scanout draw failed: %s\n", rgds_gles_error());
        return 0;
    }
    int panel = 1;
    uint32_t fb = k->lower[slot].fb_id;
    uint64_t seq = ++k->seq_counter;
    if (!p3_present_commit_begin(&k->present, panel, slot, seq, fb, now_ns)) {
        p3_present_cancel_slot(&k->present, panel, slot);
        fprintf(stderr, "[kms] lower commit_begin rejected; dirty retained\n");
        return 0;
    }
    int fd = make_fence_fd(k, panel);
    int fences[2] = { -1, fd };
    uint32_t fbs[2] = { 0, fb };
    drmModeAtomicReqPtr req = build_req(k, 1 << panel, fbs, fences, 0, k->rotation_variant, 0);
    if (!req) {
        if (fd >= 0) close(fd);
        p3_present_commit_result(&k->present, panel, 0);
        return 0;
    }
    errno = 0;
    int ret = k->atomic_commit(k->fd, req,
                DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT,
                (void *)(uintptr_t)seq);
    int e = errno;
    k->atomic_free(req);
    if (ret != 0 && fd >= 0) {
        fprintf(stderr, "[kms] lower IN_FENCE_FD rejected (%s); retrying with glFinish\n",
                strerror(e ? e : EINVAL));
        close(fd); fd = -1;
        k->glFinish();
        fences[1] = -1;
        req = build_req(k, 1 << panel, fbs, fences, 0, k->rotation_variant, 0);
        if (req) {
            errno = 0;
            ret = k->atomic_commit(k->fd, req,
                    DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT,
                    (void *)(uintptr_t)seq);
            e = errno;
            k->atomic_free(req);
            k->native_fence_ext = 0;
            k->glfinish_fallback++;
        }
    }
    if (fd >= 0) close(fd);
    p3_present_commit_result(&k->present, panel, ret == 0);
    if (ret != 0) {
        fprintf(stderr, "[kms] lower flip rejected: %s (slot=%d)\n", strerror(e ? e : EINVAL), slot);
        return 0;
    }
    return 1;
}

static int kms_try_recover(struct P3Kms *k, uint64_t now_ns) {
    if (!k || !k->active) return 0;
    if (now_ns < k->recover_after_ns) return 0;
    if (k->recover_attempts >= 3) {
        k->recover_after_ns = now_ns + 5000000000ull;
        return 0;
    }
    k->recover_attempts++;
    k->recover_after_ns = now_ns + 1000000000ull;
    /* A timed-out or stale flip may still reference a BO in scanout. Drop
     * master to release display ownership before reacquiring and rebuilding
     * the atomic state; GL resources/BOs stay valid for the session. */
    if (p3_present_pending_count(&k->present)) {
        if (k->master) { k->drop_master(k->fd); k->master = 0; }
        int got = 0;
        for (int i = 0; i < 40; i++) {
            if (k->set_master(k->fd) == 0) { got = 1; break; }
            struct timespec ts = { 0, 5000000 };
            nanosleep(&ts, NULL);
        }
        if (!got) {
            fprintf(stderr, "[kms] recover: master unavailable; will retry bounded\n");
            return 0;
        }
        k->master = 1;
    }
    if (!make_mode_blobs(k)) {
        fprintf(stderr, "[kms] recover: mode blob failed: %s\n", k->err);
        return 0;
    }
    int e0 = 0, e1 = 0;
    int upright = test_only_variant(k, 0, &e0);
    int reflect = k->prop[0].has_rotation && k->prop[1].has_rotation && test_only_variant(k, 1, &e1);
    int rot = p3_choose_rotation(upright, reflect, k->req_reflect);
    if (rot < 0) {
        fprintf(stderr, "[kms] recover: TEST_ONLY rejected both rotations\n");
        return 0;
    }
    k->rotation_variant = rot;
    if (!activate_live(k, now_ns, 0)) {
        fprintf(stderr, "[kms] recover: re-activate failed: %s\n", k->err);
        return 0;
    }
    if (!p3_present_recover_complete(&k->present, 1)) return 0;
    if (!p3_present_adopt_active_slots(&k->present)) return 0;
    k->active = 1;
    k->recover_attempts = 0;
    k->recover_after_ns = 0;
    fprintf(stderr, "[kms] recovered after timeout/crtc failure; rotation=%s\n",
            rot ? "REFLECT_Y" : "ROTATE_0");
    uint64_t t = kms_mono_ns();
    /* Repaint both screens from persistent GL sources so recovery never
     * leaves black/stale panels while the game is paused. */
    int lower_ok = p3_kms_present_lower(k, t);
    int upper_ok = p3_kms_present_composed_upper(k, t, rgds_perf_overlay_enabled());
    if (lower_ok && upper_ok) k->present.needs_rerender = 0;
    else fprintf(stderr, "[kms] recover repaint pending lower=%d upper=%d\n", lower_ok, upper_ok);
    return 1;
}

int p3_kms_capture_slots(const struct P3Kms *k, int pending_upper_slot,
                         int *upper_slot, int *lower_slot) {
    if (!k || !k->active || !upper_slot || !lower_slot) return 0;
    int u = pending_upper_slot;
    if (u < 0) {
        const struct P3PanelPool *t = &k->present.panel[0];
        u = t->queued >= 0 ? t->queued : t->shown;
    }
    const struct P3PanelPool *b = &k->present.panel[1];
    int l = b->queued >= 0 ? b->queued : b->shown;
    if (u < 0 || u >= P3_UPPER_SLOTS || l < 0 || l >= P3_LOWER_SLOTS) return 0;
    *upper_slot = u; *lower_slot = l;
    return 1;
}

int p3_kms_suspend(struct P3Kms *k) {
    if (!k || !k->active) return 0;
    p3_kms_wait_panel(k, 0, 25, kms_mono_ns());
    p3_kms_wait_panel(k, 1, 25, kms_mono_ns());
    if (!p3_present_suspend(&k->present)) return 0;
    k->active = 0;
    fprintf(stderr, "[kms] suspended (pending flips dropped; re-render required on resume)\n");
    return 1;
}

int p3_kms_resume(struct P3Kms *k, uint64_t now_ns, char *reason, size_t reason_sz) {
    if (reason && reason_sz) reason[0] = 0;
    if (!k) return 0;
    if (p3_present_pending_count(&k->present)) {
        p3_kms_wait_panel(k, 0, 50, now_ns);
        p3_kms_wait_panel(k, 1, 50, now_ns);
    }
    if (!p3_present_resume_begin(&k->present)) {
        if (reason && reason_sz) snprintf(reason, reason_sz, "not suspended");
        return 0;
    }
    if (!k->egl_make_current(k->dpy, P3EGL_NO_SURFACE, P3EGL_NO_SURFACE, k->ctx)) {
        if (reason && reason_sz) snprintf(reason, reason_sz, "eglMakeCurrent failed (0x%x)", k->egl_get_error());
        p3_present_resume_failed(&k->present);
        return 0;
    }
    if (!rgds_gles_verify_state()) {
        if (reason && reason_sz) snprintf(reason, reason_sz, "GLES state invalid after resume: %s", rgds_gles_error());
        p3_present_resume_failed(&k->present);
        return 0;
    }
    if (!k->master) {
        int got = 0;
        for (int i = 0; i < 20; i++) {
            if (k->set_master(k->fd) == 0) { got = 1; break; }
            struct timespec ts = { 0, 5000000 };
            nanosleep(&ts, NULL);
        }
        if (!got) {
            if (reason && reason_sz) snprintf(reason, reason_sz, "DRM master unavailable on resume");
            p3_present_resume_failed(&k->present);
            return 0;
        }
        k->master = 1;
    }
    if (!make_mode_blobs(k)) {
        if (reason && reason_sz) snprintf(reason, reason_sz, "%s", k->err);
        p3_present_resume_failed(&k->present);
        return 0;
    }
    int e0 = 0, e1 = 0;
    int upright = test_only_variant(k, 0, &e0);
    int reflect = k->prop[0].has_rotation && k->prop[1].has_rotation && test_only_variant(k, 1, &e1);
    int rot = p3_choose_rotation(upright, reflect, k->req_reflect);
    if (rot < 0) {
        if (reason && reason_sz) snprintf(reason, reason_sz, "resume TEST_ONLY rejected both rotations");
        p3_present_resume_failed(&k->present);
        return 0;
    }
    k->rotation_variant = rot;
    if (!activate_live(k, now_ns, 0)) {
        if (reason && reason_sz) snprintf(reason, reason_sz, "%s", k->err);
        p3_present_resume_failed(&k->present);
        return 0;
    }
    if (!p3_present_resume_complete(&k->present)) {
        if (reason && reason_sz) snprintf(reason, reason_sz, "resume state rejected");
        p3_present_resume_failed(&k->present);
        return 0;
    }
    k->active = 1;
    if (!p3_present_adopt_active_slots(&k->present)) {
        if (reason && reason_sz) snprintf(reason, reason_sz, "resume slot adoption failed");
        p3_present_resume_failed(&k->present);
        return 0;
    }
    fprintf(stderr, "[kms] resumed: master/mode/planes revalidated, TEST_ONLY passed, rotation=%s\n",
            rot ? "REFLECT_Y" : "ROTATE_0");
    return 1;
}

/* ---- evdev touch for KMS (no SDL_BANANA_PANELS) ------------------------- */
static void touch_close(struct P3Kms *k) {
    for (int i = 0; i < 4; i++)
        if (k->touch.fd[i] >= 0) { close(k->touch.fd[i]); k->touch.fd[i] = -1; }
    k->touch.opened = 0;
    k->touch.qhead = k->touch.qtail = 0;
}

static void touch_enqueue(struct P3Kms *k, int ev, int64_t contact, double x, double y);
static void touch_scan(struct P3Kms *k) {
    if (!k || k->touch.disabled) return;
    for (int i = 0; i < 4; i++) {
        for(int s=0;s<10;s++)if(k->touch.last_active[i][s])
            touch_enqueue(k,2,1000+(int64_t)i*100+s,0.0,0.0);
        if (k->touch.fd[i] >= 0) close(k->touch.fd[i]);
        k->touch.fd[i] = -1;
        memset(k->touch.active[i],0,sizeof k->touch.active[i]);
        memset(k->touch.last_active[i],0,sizeof k->touch.last_active[i]);
    }
    DIR *d = opendir("/dev/input");
    if (!d) return;
    struct dirent *de;
    int n = 0;
    while ((de = readdir(d)) && n < 4) {
        if (strncmp(de->d_name, "event", 5)) continue;
        char path[64];
        snprintf(path, sizeof path, "/dev/input/%.52s", de->d_name);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned long absbits[(ABS_MAX + sizeof(long) * 8) / (sizeof(long) * 8)] = {0};
        if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absbits), absbits) < 0) { close(fd); continue; }
        int have_mt = (absbits[ABS_MT_POSITION_X / (sizeof(long) * 8)] >> (ABS_MT_POSITION_X % (sizeof(long) * 8))) & 1 &&
                      (absbits[ABS_MT_POSITION_Y / (sizeof(long) * 8)] >> (ABS_MT_POSITION_Y % (sizeof(long) * 8))) & 1;
        int have_st = (absbits[ABS_X / (sizeof(long) * 8)] >> (ABS_X % (sizeof(long) * 8))) & 1 &&
                      (absbits[ABS_Y / (sizeof(long) * 8)] >> (ABS_Y % (sizeof(long) * 8))) & 1;
        if (!have_mt && !have_st) { close(fd); continue; }
        unsigned long keybits[(KEY_MAX + sizeof(long) * 8) / (sizeof(long) * 8)] = {0};
        unsigned long propbits[(INPUT_PROP_MAX + sizeof(long) * 8) / (sizeof(long) * 8)] = {0};
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keybits), keybits) < 0 ||
            ioctl(fd, EVIOCGPROP(sizeof propbits), propbits) < 0) {
            close(fd); continue;
        }
        int btn_touch = (keybits[BTN_TOUCH / (sizeof(long) * 8)] >> (BTN_TOUCH % (sizeof(long) * 8))) & 1;
        int mt_tracking = (absbits[ABS_MT_TRACKING_ID / (sizeof(long) * 8)] >>
                           (ABS_MT_TRACKING_ID % (sizeof(long) * 8))) & 1;
        int direct = (propbits[INPUT_PROP_DIRECT / (sizeof(long) * 8)] >>
                      (INPUT_PROP_DIRECT % (sizeof(long) * 8))) & 1;
        /* ABS_X/Y alone is common on the ADC gamepad. Accept only a real
         * direct touchscreen or a BTN_TOUCH/MT tracking touchscreen. */
        if (!p3_kms_touch_capable(have_mt,have_st,btn_touch,mt_tracking,direct)) {
            close(fd); continue;
        }
        if (rgds_evdev_touch_source(fd) == RGDS_TOUCH_SOURCE_UPPER) {
            fprintf(stderr, "[kms-touch] ignoring upper-panel touch device %s\n", path);
            close(fd); continue;
        }
        int ax = have_mt ? ABS_MT_POSITION_X : ABS_X;
        int ay = have_mt ? ABS_MT_POSITION_Y : ABS_Y;
        struct input_absinfo ix, iy;
        if (ioctl(fd, EVIOCGABS(ax), &ix) < 0 || ioctl(fd, EVIOCGABS(ay), &iy) < 0 ||
            ix.maximum <= ix.minimum || iy.maximum <= iy.minimum) { close(fd); continue; }
        int nfd = n;
        k->touch.fd[nfd] = fd;
        snprintf(k->touch.path[nfd], sizeof k->touch.path[nfd], "%s", path);
        k->touch.minx[nfd] = ix.minimum; k->touch.maxx[nfd] = ix.maximum;
        k->touch.miny[nfd] = iy.minimum; k->touch.maxy[nfd] = iy.maximum;
        k->touch.have_mt[nfd] = have_mt;
        k->touch.cur_slot[nfd] = 0;
        memset(k->touch.active[nfd], 0, sizeof k->touch.active[nfd]);
        memset(k->touch.last_active[nfd], 0, sizeof k->touch.last_active[nfd]);
        fprintf(stderr, "[kms-touch] opened lower touch %s mt=%d x=%d..%d y=%d..%d\n",
                path, have_mt, ix.minimum, ix.maximum, iy.minimum, iy.maximum);
        n++;
    }
    closedir(d);
}

void p3_kms_touch_open(struct P3Kms *k) {
    if (!k) return;
    for (int i = 0; i < 4; i++) k->touch.fd[i] = -1;
    k->touch.opened = 1;
    const char *mode = getenv("RGDS_KMS_INPUT");
    if (mode && !strcmp(mode, "none")) {
        k->touch.disabled = 1;
        fprintf(stderr, "[kms-touch] disabled by RGDS_KMS_INPUT=none (input requires external path)\n");
        return;
    }
    touch_scan(k);
    if (k->touch.fd[0] < 0)
        fprintf(stderr, "[kms-touch] no lower touchscreen evdev found; rescanning periodically\n");
}

void p3_kms_touch_close(struct P3Kms *k) { if (k) touch_close(k); }

static void touch_enqueue(struct P3Kms *k, int ev, int64_t contact, double x, double y) {
    int next = (k->touch.qtail + 1) % 32;
    if (next == k->touch.qhead) {
        if(ev!=2)return; /* drop MOVE/DOWN before losing an UP */
        int victim=-1;
        for(int pos=k->touch.qhead;pos!=k->touch.qtail;pos=(pos+1)%32)
            if(k->touch.queue[pos].event==1){victim=pos;break;}
        if(victim<0)victim=k->touch.qhead;
        for(int pos=victim;pos!=k->touch.qtail;pos=(pos+1)%32){
            int following=(pos+1)%32;
            if(following==k->touch.qtail)break;
            k->touch.queue[pos]=k->touch.queue[following];
        }
        k->touch.qtail=(k->touch.qtail+31)%32;
        next=(k->touch.qtail+1)%32;
    }
    k->touch.queue[k->touch.qtail] = (struct P3KmsTouch){ ev, contact, x, y };
    k->touch.qtail = next;
}

int p3_kms_touch_poll(struct P3Kms *k, struct P3KmsTouch *out) {
    if (!k || !out || !k->touch.opened) return 0;
    if (k->touch.qhead != k->touch.qtail) {
        *out = k->touch.queue[k->touch.qhead];
        k->touch.qhead = (k->touch.qhead + 1) % 32;
        return 1;
    }
    if (!k->touch.disabled && k->touch.fd[0] < 0) {
        uint64_t now = kms_mono_ns();
        if (now >= k->touch.rescan_after) {
            k->touch.rescan_after = now + 2000000000ull;
            touch_scan(k);
        }
    }
    for (int di = 0; di < 4; di++) {
        if (k->touch.fd[di] < 0) continue;
        struct input_event ev;
        ssize_t n;
        while ((n = read(k->touch.fd[di], &ev, sizeof ev)) == (ssize_t)sizeof ev) {
            if (ev.type == EV_ABS) {
                int slot = k->touch.have_mt[di] ? k->touch.cur_slot[di] : 0;
                if (slot < 0 || slot > 9) slot = 0;
                if (k->touch.have_mt[di] && ev.code == ABS_MT_SLOT) k->touch.cur_slot[di] = ev.value;
                else if (ev.code == (k->touch.have_mt[di] ? ABS_MT_POSITION_X : ABS_X)) k->touch.sx[di][slot] = ev.value;
                else if (ev.code == (k->touch.have_mt[di] ? ABS_MT_POSITION_Y : ABS_Y)) k->touch.sy[di][slot] = ev.value;
                else if (ev.code == ABS_MT_TRACKING_ID) k->touch.active[di][slot] = ev.value >= 0;
            } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH && !k->touch.have_mt[di]) {
                k->touch.active[di][0] = ev.value != 0;
            } else if (ev.type == EV_SYN && ev.code == SYN_DROPPED) {
                k->touch.syn_dropped[di] = 1;
                memset(k->touch.active[di], 0, sizeof k->touch.active[di]);
                for (int s = 0; s < 10; s++) if (k->touch.last_active[di][s]) {
                    touch_enqueue(k, 2, 1000 + (int64_t)di * 100 + s, 0.0, 0.0);
                    k->touch.last_active[di][s] = 0;
                }
            } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
                if (k->touch.syn_dropped[di]) {
                    k->touch.syn_dropped[di] = 0;
                    continue;
                }
                for (int s = 0; s < 10; s++) {
                    int old = k->touch.last_active[di][s];
                    int now = k->touch.active[di][s];
                    if (!old && !now) continue;
                    double nx = 0, ny = 0;
                    if (now) {
                        if (!p3_kms_touch_axis_scale(k->touch.sx[di][s], k->touch.minx[di], k->touch.maxx[di], &nx) ||
                            !p3_kms_touch_axis_scale(k->touch.sy[di][s], k->touch.miny[di], k->touch.maxy[di], &ny))
                            continue;
                    }
                    int64_t contact = 1000 + (int64_t)di * 100 + s;
                    if (!old && now) touch_enqueue(k, 0, contact, nx, ny);
                    else if (old && !now) touch_enqueue(k, 2, contact, 0.0, 0.0);
                    else if (nx != k->touch.last_x[di][s] || ny != k->touch.last_y[di][s])
                        touch_enqueue(k, 1, contact, nx, ny);
                    k->touch.last_active[di][s] = now;
                    k->touch.last_x[di][s] = k->touch.sx[di][s];
                    k->touch.last_y[di][s] = k->touch.sy[di][s];
                }
            }
        }
        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            fprintf(stderr, "[kms-touch] %s disconnected\n", k->touch.path[di]);
            close(k->touch.fd[di]); k->touch.fd[di] = -1;
            memset(k->touch.active[di], 0, sizeof k->touch.active[di]);
            /* synthesize ups for any contacts still down */
            for (int s = 0; s < 10; s++)
                if (k->touch.last_active[di][s]) {
                    touch_enqueue(k, 2, 1000 + (int64_t)di * 100 + s, 0.0, 0.0);
                    k->touch.last_active[di][s] = 0;
                }
        }
    }
    if (k->touch.qhead != k->touch.qtail) {
        *out = k->touch.queue[k->touch.qhead];
        k->touch.qhead = (k->touch.qhead + 1) % 32;
        return 1;
    }
    return 0;
}
