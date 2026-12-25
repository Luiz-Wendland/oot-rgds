#define _POSIX_C_SOURCE 200809L
#include "platform_display.h"
#include "platform_display_types.h"
#include "perf_overlay.h"
#include "p3_present.h"
#include "p3_kms.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Host integration fixture for platform_display.c compiled with RGDS_P3_KMS.
 * p3_kms, gfx_rgds_gles and SDL are deterministic mocks: no DRM, GBM, EGL,
 * GLES or real window is opened. */
struct P3Kms { int unused; };
static struct P3Kms fake_kms;
static int kms_open_ok = 1, kms_resume_ok = 1;
static int kms_upper_direct_allowed = 1;
static int kms_begin_direct_result = 2, kms_begin_composed_result = 1;
static int kms_present_upper_result = 1, kms_present_lower_result = 1;
static int calls_kms_open, calls_kms_close, calls_touch_open, calls_poll;
static int calls_begin_direct, calls_discard_upper, calls_present_upper;
static int calls_begin_composed, calls_present_lower, calls_suspend, calls_resume;
static int calls_gles_draw, calls_gles_finish, calls_gles_compose;
static int calls_capture_kms, swaps_sdl, calls_sdl_quitsub;
static int gles_epoch = 1, overlay_enabled;
static int last_discard_slot = -1, last_present_slot = -1;
static int last_capture_upper = -1, last_capture_lower = -1;
static int touch_avail, touch_ev;
static double touch_x, touch_y;

/* SDL stubs */
static int sdl_setenv_calls;
static char env_buffer[256];
int SDL_setenv(const char *n, const char *v, int overwrite) {
    (void)n; (void)overwrite; snprintf(env_buffer, sizeof env_buffer, "%s", v); sdl_setenv_calls++; return 0;
}
SDL_Window *SDL_CreateWindow(const char *t, int x, int y, int w, int h, Uint32 f) {
    (void)t; (void)x; (void)y; (void)w; (void)h; (void)f; return (SDL_Window *)0x1234;
}
void SDL_DestroyWindow(SDL_Window *w) { (void)w; }
void SDL_QuitSubSystem(Uint32 f) { (void)f; calls_sdl_quitsub++; }
int SDL_InitSubSystem(Uint32 f) { (void)f; return 0; }
int SDL_GL_SetAttribute(int a, int v) { (void)a; (void)v; return 0; }
SDL_GLContext SDL_GL_CreateContext(SDL_Window *w) { (void)w; return (SDL_GLContext)0x5678; }
void SDL_GL_DeleteContext(SDL_GLContext c) { (void)c; }
int SDL_GL_MakeCurrent(SDL_Window *w, SDL_GLContext c) { (void)w; (void)c; return 0; }
void *SDL_GL_GetProcAddress(const char *n) { (void)n; return (void *)0x1; }
int SDL_GL_SetSwapInterval(int i) { (void)i; return 0; }
void SDL_GL_SwapWindow(SDL_Window *w) { (void)w; swaps_sdl++; }
int SDL_GetCurrentDisplayMode(int d, SDL_DisplayMode *m) {
    (void)d; m->w = 1024; m->h = 1536; m->refresh_rate = 60; m->format = 0; m->driverdata = NULL; return 0;
}
void SDL_GL_GetDrawableSize(SDL_Window *w, int *dw, int *dh) { (void)w; *dw = 1024; *dh = 1536; }
void SDL_GetWindowSize(SDL_Window *w, int *dw, int *dh) { (void)w; *dw = 1024; *dh = 1536; }
const char *SDL_GetCurrentVideoDriver(void) { return "mock"; }
SDL_Window *SDL_GetKeyboardFocus(void) { return NULL; }
Uint32 SDL_GetWindowFlags(SDL_Window *w) { (void)w; return 0; }
SDL_bool SDL_GetHintBoolean(const char *n, SDL_bool d) { (void)n; return d; }
void *SDL_LoadObject(const char *n) { (void)n; return NULL; }
void *SDL_LoadFunction(void *o, const char *n) { (void)o; (void)n; return NULL; }
void SDL_UnloadObject(void *o) { (void)o; }

/* gfx stubs */
int rgds_gles_open(SDL_GLContext (*get)(const char *)) { (void)get; return 1; }
const char *rgds_gles_error(void) { return "mock-gfx-error"; }
int rgds_gles_draw_recorded(unsigned pose) { (void)pose; calls_gles_draw++; return 1; }
int rgds_gles_draw_hidden_canonical(void) { return 1; }
int rgds_gles_finish_top(void) { calls_gles_finish++; return 1; }
int rgds_gles_compose(int w, int h) { (void)w; (void)h; calls_gles_compose++; return 1; }
int rgds_gles_select_scanout_upper(int s) { (void)s; return s < 0 ? 0 : 1; }
int rgds_gles_presentation_epoch(void) { return gles_epoch; }
int rgds_gles_verify_state(void) { return 1; }
void rgds_gles_close(void) {}
int rgds_gles_debug_capture_stacked(int w, int h, uint8_t *rgba, size_t bytes) {
    (void)w; (void)h; memset(rgba, 0x33, bytes); return 1;
}
int rgds_gles_debug_capture_kms(int us, int ls, int w, int h, uint8_t *rgba, size_t bytes) {
    last_capture_upper = us; last_capture_lower = ls;
    assert(w == 1024 && h == 1536 && bytes == (size_t)w * (size_t)h * 4u);
    memset(rgba, 0x5a, bytes); calls_capture_kms++; return 1;
}
int rgds_perf_overlay_enabled(void) { return overlay_enabled; }

/* p3_kms stubs */
int p3_kms_open(struct P3Kms **out, char *reason, size_t sz) {
    calls_kms_open++;
    if (!kms_open_ok) { *out = NULL; snprintf(reason, sz, "mock kms open failure"); return 0; }
    *out = &fake_kms; return 1;
}
void p3_kms_close(struct P3Kms *k) { (void)k; calls_kms_close++; }
void p3_kms_touch_open(struct P3Kms *k) { (void)k; calls_touch_open++; }
int p3_kms_touch_poll(struct P3Kms *k, struct P3KmsTouch *out) {
    (void)k;
    if (!touch_avail) return 0;
    touch_avail = 0; out->event = touch_ev; out->contact = 42; out->x = touch_x; out->y = touch_y; return 1;
}
int p3_kms_upper_direct_allowed(const struct P3Kms *k, int w, int h, int f, int d, int o) {
    (void)k; (void)f; (void)d; (void)o; return kms_upper_direct_allowed && w == 1024 && h == 768;
}
int p3_kms_begin_direct_upper(struct P3Kms *k, uint64_t now) {
    (void)k; (void)now; calls_begin_direct++; return calls_begin_direct ? kms_begin_direct_result : -1;
}
void p3_kms_discard_upper(struct P3Kms *k, int slot, uint64_t now) {
    (void)k; (void)now; calls_discard_upper++; last_discard_slot = slot;
}
int p3_kms_present_upper(struct P3Kms *k, int slot, uint64_t now) {
    (void)k; (void)now; calls_present_upper++; last_present_slot = slot; return kms_present_upper_result;
}
int p3_kms_begin_composed_upper(struct P3Kms *k, uint64_t now, int overlay) {
    (void)k; (void)now; (void)overlay; calls_begin_composed++; return kms_begin_composed_result;
}
int p3_kms_present_lower(struct P3Kms *k, uint64_t now) {
    (void)k; (void)now; calls_present_lower++; return kms_present_lower_result;
}
void p3_kms_poll(struct P3Kms *k, uint64_t now) { (void)k; (void)now; calls_poll++; }
int p3_kms_capture_slots(const struct P3Kms *k, int pending, int *us, int *ls) {
    (void)k; assert(pending == 2); *us = pending; *ls = 0; return 1;
}
int p3_kms_take_rerender(struct P3Kms *k) { (void)k; return 0; }
int p3_kms_suspend(struct P3Kms *k) { (void)k; calls_suspend++; return 1; }
int p3_kms_resume(struct P3Kms *k, uint64_t now, char *reason, size_t sz) {
    (void)k; (void)now;
    calls_resume++;
    if (!kms_resume_ok) { snprintf(reason, sz, "mock resume failure"); return 0; }
    return 1;
}

static void reset_mocks(void) {
    kms_open_ok = 1; kms_resume_ok = 1; kms_upper_direct_allowed = 1;
    kms_begin_direct_result = 2; kms_begin_composed_result = 1;
    kms_present_upper_result = 1; kms_present_lower_result = 1;
    calls_kms_open = calls_kms_close = calls_touch_open = calls_poll = 0;
    calls_begin_direct = calls_discard_upper = calls_present_upper = 0;
    calls_begin_composed = calls_present_lower = calls_suspend = calls_resume = 0;
    calls_gles_draw = calls_gles_finish = calls_gles_compose = 0;
    calls_capture_kms = swaps_sdl = calls_sdl_quitsub = 0;
    gles_epoch = 1; overlay_enabled = 0; touch_avail = 0;
    last_discard_slot = last_present_slot = last_capture_upper = last_capture_lower = -1;
}

int main(void) {
    setenv("RGDS_DISPLAY_KMS", "1", 1);
    /* prepare_handheld must not leave SDL_BANANA_PANELS=stack active for KMS. */
    setenv("SDL_BANANA_PANELS", "stack", 1);
    assert(rgds_display_prepare_handheld());
    assert(!getenv("SDL_BANANA_PANELS"));

    reset_mocks();
    struct RgdsDisplay d; memset(&d, 0, sizeof d);
    rgds_display_reset(&d);
    assert(rgds_display_open(&d, 0) == NULL);
    assert(calls_kms_open == 1 && calls_touch_open == 0);
    assert(rgds_display_backend(&d) == 1 && rgds_display_is_open(&d));
    assert(strstr(rgds_display_backend_reason(&d), "kms"));
    int w = 0, h = 0; rgds_display_drawable(&d, &w, &h);
    assert(w == 1024 && h == 1536);
    struct RgdsDisplayGeometry geo = rgds_display_geometry(&d);
    assert(geo.stacked_4_3 && geo.panel_width == 1024 && geo.panel_height == 768);

    /* Direct upper pose: acquire slot, render, pending; consume -> flip. */
    assert(rgds_display_draw_pose(&d, 3) == 1);
    assert(calls_begin_direct == 1 && calls_gles_draw == 1 && calls_gles_finish == 1);
    assert(rgds_display_pending(&d) == 1 && d.kms_pending_slot == 2);
    int cw = 0, ch = 0;
    uint8_t *cap = rgds_display_capture(&d, &cw, &ch);
    assert(cap && cw == 1024 && ch == 1536 && calls_capture_kms == 1);
    assert(last_capture_upper == 2 && last_capture_lower == 0 && cap[0] == 0x5a);
    free(cap);
    rgds_display_consume(&d, 1);
    assert(calls_present_upper == 1 && last_present_slot == 2);
    assert(d.swaps == 1 && rgds_display_pending(&d) == 0);

    /* Discard releases the acquired slot without a flip. */
    assert(rgds_display_draw_pose(&d, 2) == 1);
    rgds_display_discard(&d);
    assert(calls_discard_upper == 1 && last_discard_slot == 2 && d.swaps == 1);
    /* Consume disallowed releases the slot too. */
    assert(rgds_display_draw_pose(&d, 1) == 1);
    rgds_display_consume(&d, 0);
    assert(calls_discard_upper == 2 && calls_present_upper == 1);

    /* Composed path when direct not allowed (filter/dim/preset). */
    kms_upper_direct_allowed = 0;
    assert(rgds_display_draw_pose(&d, 3) == 1);
    assert(calls_begin_composed == 1 && d.kms_pending_slot == 1 &&
           d.kms_pending_kind == 2 && d.pending == 1);
    rgds_display_consume(&d, 1);
    assert(calls_present_upper == 2 && last_present_slot == 1 && d.swaps == 2);

    /* Lower dirty independent: no call when clean, retry retained on reject. */
    assert(rgds_display_present_lower(&d, 0) == 1 && calls_present_lower == 0);
    assert(rgds_display_present_lower(&d, 1) == 1 && calls_present_lower == 1);
    kms_present_lower_result = 0;
    assert(rgds_display_present_lower(&d, 1) == 1 && calls_present_lower == 2);
    assert(d.kms_lower_dirty == 1);
    kms_present_lower_result = 1;
    assert(rgds_display_present_lower(&d, 0) == 1 && calls_present_lower == 3);
    assert(d.kms_lower_dirty == 0);
    assert(rgds_display_present_lower(&d, 0) == 1 && calls_present_lower == 3);

    /* Menu composition is dirty/epoch driven, not every UI change. */
    memset(&d.kms_menu_key, 0, sizeof d.kms_menu_key);
    d.kms_menu_key = -1;
    assert(rgds_display_present_menu(&d, 0) == 1 && calls_begin_composed == 2);
    assert(rgds_display_present_menu(&d, 0) == 1 && calls_begin_composed == 2);
    gles_epoch++;
    assert(rgds_display_present_menu(&d, 0) == 1 && calls_begin_composed == 3);
    assert(rgds_display_present_menu(&d, 1) == 1 && calls_begin_composed == 4);
    overlay_enabled = 1;
    assert(rgds_display_present_menu(&d, 0) == 1 && calls_begin_composed == 5);
    overlay_enabled = 0;
    kms_present_upper_result = 0;
    assert(rgds_display_present_menu(&d, 1) == 0);
    kms_present_upper_result = 1;

    /* Suspend and resume revalidate; resume failure is surfaced. */
    rgds_display_suspend(&d);
    assert(calls_suspend == 1);
    assert(rgds_display_restore_context(&d) == 1);
    assert(calls_resume == 1 && d.kms_lower_dirty == 1 && d.kms_menu_key == -1);
    kms_resume_ok = 0;
    assert(rgds_display_restore_context(&d) == 0);
    assert(strstr(rgds_display_backend_reason(&d), "mock resume failure"));
    kms_resume_ok = 1;

    /* Touch mapping lower normalized -> stacked virtual coordinates. */
    touch_avail = 1; touch_ev = 0; touch_x = 0.25; touch_y = 0.5;
    int tev = -1; int64_t tcontact = -1; double tx = -1, ty = -1;
    assert(rgds_display_poll_touch(&d, &tev, &tcontact, &tx, &ty));
    assert(tev == 0 && tcontact == 42 && tx == 0.25 && ty == 0.75);

    calls_kms_close = 0;
    rgds_display_close_context(&d);
    assert(calls_kms_close == 1 && !rgds_display_is_open(&d));

    /* Fallback path before activation: SDL PANELS env restored, reason kept. */
    reset_mocks();
    kms_open_ok = 0;
    memset(&d, 0, sizeof d);
    rgds_display_reset(&d);
    setenv("RGDS_DISPLAY_KMS", "1", 1);
    setenv("SDL_BANANA_PANELS", "stack", 1);
    assert(rgds_display_prepare_handheld());
    assert(!getenv("SDL_BANANA_PANELS"));
    assert(rgds_display_open(&d, 0) == NULL); /* SDL mock window opens */
    assert(calls_kms_open == 1 && calls_sdl_quitsub == 1 && sdl_setenv_calls >= 1);
    assert(!strcmp(env_buffer, "stack"));
    assert(rgds_display_backend(&d) == 0);
    assert(strstr(rgds_display_backend_reason(&d), "mock kms open failure"));
    assert(rgds_display_is_open(&d) && d.kms == NULL);
    rgds_display_drawable(&d, &w, &h); assert(w == 1024 && h == 1536);
    /* SDL path still composes/composes-menu as before. */
    assert(rgds_display_present_menu(&d, 0) == 1);
    assert(calls_gles_compose == 1 && swaps_sdl == 1 && d.swaps == 1);
    rgds_display_close_context(&d);
    rgds_display_close_window(&d);
    assert(d.window == NULL);
    puts("PASS: KMS display selection, fallback, direct/composed pending, lower dirty, menu epoch, capture, touch, resume");
    return 0;
}
