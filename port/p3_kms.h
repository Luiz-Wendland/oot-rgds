#ifndef RGDS_P3_KMS_H
#define RGDS_P3_KMS_H
#include <stdint.h>
#include <stddef.h>
#include "p3_present.h"

/* Phase 3 opt-in KMS/DRM backend for RG DS Plus (1024x768 x2).
 * No hardcoded card0/connector/CRTC/plane IDs. Libraries (libdrm,
 * libgbm, libEGL) are resolved at runtime through SDL_LoadObject so the
 * final ELF adds no DT_NEEDED beyond the existing SDL2/libc/libm baseline.
 * All calls stay on the owning game thread. */
struct P3Kms;
/* Exported runtime symbol corresponding to an internal loader field. */
const char *p3_kms_loader_symbol(const char *library, const char *field);
struct P3KmsTouch { int event; int64_t contact; double x, y; }; /* event: 0 down, 1 move, 2 up */

/* Opens one /dev/dri/card* (scanned, never fixed), acquires master with a
 * short non-stealing retry, validates UNIVERSAL_PLANES+ATOMIC, finds two
 * connected 1024x768 panels with distinct CRTCs/primary planes, creates
 * 3+2 LINEAR GBM BOs/FBs, initializes EGL/GLES and scanout FBOs, runs
 * TEST_ONLY for ROTATE_0 and REFLECT_Y, then activates. Any failure frees
 * every resource, drops master if held, and returns 0 with a reason so the
 * caller can fall back to SDL before taking the display. */
int p3_kms_open(struct P3Kms **out, char *reason, size_t reason_sz);
/* Drains flips best-effort, resets plane rotation to ROTATE_0, closes
 * EGL/GLES, EGLImages/textures, BOs/FBs/blobs, drops master and closes fd.
 * Idempotent; NULL safe. */
void p3_kms_close(struct P3Kms *k);

const struct P3Present *p3_kms_present(const struct P3Kms *k);
int p3_kms_upper_direct_allowed(const struct P3Kms *k, int width, int height,
                                int filter_active, int menu_dim, int overlay_active);
/* Direct upper path: acquires a free upper slot (waits for flip events if
 * needed), selects it as the GL scanout target, and returns its slot. */
int p3_kms_begin_direct_upper(struct P3Kms *k, uint64_t now_ns);
void p3_kms_discard_upper(struct P3Kms *k, int slot, uint64_t now_ns);
/* Submits the atomic flip for an already-rendered upper slot with a native
 * fence fd when supported (or glFinish fallback). Returns 1 submitted. */
int p3_kms_present_upper(struct P3Kms *k, int slot, uint64_t now_ns);
/* Composed compatibility path: acquires an upper slot and draws the current
 * RGBA8 upper texture (same effects/dim/filter/overlay shader) into the BO
 * FBO, then fences/submits like the direct path. */
int p3_kms_begin_composed_upper(struct P3Kms *k, uint64_t now_ns, int with_overlay);
int p3_kms_present_composed_upper(struct P3Kms *k, uint64_t now_ns, int with_overlay);

/* Independent lower path: only called when the UI/panel produced changed
 * pixels. Draws nearest 320x240 -> 1024x768 into a free lower slot and
 * submits a bottom-CRTC-only atomic flip. Never discards an update: returns
 * 0 if busy/timeout/rejected so the caller can retry the dirty update. */
int p3_kms_present_lower(struct P3Kms *k, uint64_t now_ns);
/* Poll DRM events (nonblocking) and update flip/retire state. */
void p3_kms_poll(struct P3Kms *k, uint64_t now_ns);
void p3_kms_wait_panel(struct P3Kms *k, int panel, int timeout_ms, uint64_t now_ns);
int p3_kms_take_rerender(struct P3Kms *k); /* consumes needs_rerender after recovery/resume */
int p3_kms_capture_slots(const struct P3Kms *k, int pending_upper_slot,
                         int *upper_slot, int *lower_slot);
int p3_kms_suspend(struct P3Kms *k);
int p3_kms_resume(struct P3Kms *k, uint64_t now_ns, char *reason, size_t reason_sz);

/* Lower-panel touch evdev fallback for KMS (SDL_BANANA_PANELS is not active,
 * so SDL does not open DRM/evdev panels). Rejects the upper I2C3 device. */
void p3_kms_touch_open(struct P3Kms *k);
void p3_kms_touch_close(struct P3Kms *k);
int p3_kms_touch_poll(struct P3Kms *k, struct P3KmsTouch *out);

/* Pure helpers covered by host tests. */
int p3_kms_scan_cards(const char *dir, char paths[][64], int max_paths);
int p3_kms_touch_axis_scale(int value, int min, int max, double *out);
int p3_kms_touch_capable(int have_mt, int have_st, int btn_touch,
                         int mt_tracking, int input_prop_direct);
int p3_kms_validate_bo_geometry(int width, int height, uint32_t stride,
                                uint64_t modifier, uint32_t offset);

#endif
