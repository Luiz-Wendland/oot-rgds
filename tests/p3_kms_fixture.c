#define _POSIX_C_SOURCE 200809L
#include "p3_kms.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

/* Host stubs for hardware-facing symbols referenced by p3_kms.c. The
 * fixture intentionally exercises only the pure helpers and mock discovery
 * state; no DRM/GBM/EGL library is loaded or touched. */
void *SDL_LoadObject(const char *name) { (void)name; return NULL; }
void *SDL_LoadFunction(void *lib, const char *name) { (void)lib; (void)name; return NULL; }
void SDL_UnloadObject(void *lib) { (void)lib; }
int rgds_evdev_touch_source(int64_t id) { (void)id; return -1; }
int rgds_perf_overlay_enabled(void) { return 0; }
int rgds_gles_open(void *get) { (void)get; return 0; }
void rgds_gles_close(void) {}
int rgds_gles_verify_state(void) { return 0; }
const char *rgds_gles_error(void) { return "stub"; }
const char *rgds_gles_renderer(void) { return "stub"; }
int rgds_gles_open_scanout_upper(const unsigned *c, int n, int w, int h) { (void)c; (void)n; (void)w; (void)h; return 0; }
int rgds_gles_open_scanout_lower(const unsigned *c, int n, int w, int h) { (void)c; (void)n; (void)w; (void)h; return 0; }
int rgds_gles_select_scanout_upper(int s) { (void)s; return 0; }
int rgds_gles_present_top_scanout_slot(void) { return -1; }
void rgds_gles_restore_present_top(int s) { (void)s; }
int rgds_gles_bind_scanout_fbo(int p, int s) { (void)p; (void)s; return 0; }
int rgds_gles_can_direct_upper(int w, int h) { (void)w; (void)h; return 0; }
int rgds_gles_compose_scanout_upper(int s, int w, int h, int o) { (void)s; (void)w; (void)h; (void)o; return 0; }
int rgds_gles_draw_lower_scanout(int s, int w, int h) { (void)s; (void)w; (void)h; return 0; }
int rgds_gles_debug_capture_kms(int u, int l, int w, int h, unsigned char *p, size_t b) { (void)u; (void)l; (void)w; (void)h; (void)p; (void)b; return 0; }

int main(void) {
    assert(!strcmp(p3_kms_loader_symbol("drm","set_client_cap"),"drmSetClientCap"));
    assert(!strcmp(p3_kms_loader_symbol("drm","atomic_commit"),"drmModeAtomicCommit"));
    assert(!strcmp(p3_kms_loader_symbol("gbm","gbm_bo_get_modifier"),"gbm_bo_get_modifier"));
    assert(!strcmp(p3_kms_loader_symbol("egl","egl_get_display"),"eglGetDisplay"));
    assert(!strcmp(p3_kms_loader_symbol("egl","egl_get_proc_address"),"eglGetProcAddress"));
    assert(p3_kms_loader_symbol("drm","set_client_cap")!=NULL);
    assert(p3_kms_loader_symbol("egl","missing_symbol")==NULL);
    /* Early KMS failure must not mistake calloc-zeroed touch fds for open
     * descriptors and close the host process stdio. */
    struct P3Kms *failed_kms=NULL;
    char failure_reason[160];
    for(int fd=0;fd<=2;fd++)assert(fcntl(fd,F_GETFD)>=0);
    int sentinel_fd=open("/dev/null",O_RDONLY|O_CLOEXEC);
    assert(sentinel_fd>=3);
    assert(!p3_kms_open(&failed_kms,failure_reason,sizeof failure_reason));
    assert(failed_kms==NULL);
    for(int fd=0;fd<=2;fd++)assert(fcntl(fd,F_GETFD)>=0);
    assert(fcntl(sentinel_fd,F_GETFD)>=0);
    close(sentinel_fd);
    /* Card scan: enumerate and sort numerically; no card0 assumption. */
    char dir[] = "/tmp/p3kms-cards-XXXXXX";
    assert(mkdtemp(dir));
    const char *names[] = { "card3", "card1", "card10", "card0", "renderD128", "cardx", "card4" };
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
        char p[128]; snprintf(p, sizeof p, "%s/%s", dir, names[i]);
        FILE *f = fopen(p, "wb"); assert(f); fclose(f);
    }
    char paths[16][64];
    int n = p3_kms_scan_cards(dir, paths, 16);
    assert(n == 5);
    char expect[64];
    snprintf(expect, sizeof expect, "%s/card0", dir); assert(!strcmp(paths[0], expect));
    snprintf(expect, sizeof expect, "%s/card1", dir); assert(!strcmp(paths[1], expect));
    snprintf(expect, sizeof expect, "%s/card3", dir); assert(!strcmp(paths[2], expect));
    snprintf(expect, sizeof expect, "%s/card4", dir); assert(!strcmp(paths[3], expect));
    snprintf(expect, sizeof expect, "%s/card10", dir); assert(!strcmp(paths[4], expect));
    /* Only a non-zero card present must still be selected. */
    char dir2[] = "/tmp/p3kms-cards-XXXXXX";
    assert(mkdtemp(dir2));
    char p[128]; snprintf(p, sizeof p, "%s/card7", dir2);
    FILE *f = fopen(p, "wb"); assert(f); fclose(f);
    n = p3_kms_scan_cards(dir2, paths, 16);
    assert(n == 1);
    snprintf(expect, sizeof expect, "%s/card7", dir2); assert(!strcmp(paths[0], expect));
    n = p3_kms_scan_cards("/nonexistent-p3kms-dir", paths, 16);
    assert(n == 0);
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
        snprintf(p, sizeof p, "%s/%s", dir, names[i]); unlink(p);
    }
    rmdir(dir);
    snprintf(p, sizeof p, "%s/card7", dir2); unlink(p); rmdir(dir2);

    /* BO geometry validation: LINEAR only, stride >= w*4, aligned, offset 0. */
    assert(p3_kms_validate_bo_geometry(1024, 768, 4096, 0, 0));
    assert(p3_kms_validate_bo_geometry(1024, 768, 4160, 0, 0));
    assert(!p3_kms_validate_bo_geometry(1024, 768, 4095, 0, 0));
    assert(!p3_kms_validate_bo_geometry(1024, 768, 4096, 1, 0));
    assert(!p3_kms_validate_bo_geometry(1024, 768, 4096, 0, 64));
    assert(!p3_kms_validate_bo_geometry(0, 768, 4096, 0, 0));

    /* Touch axis scaling clamps and rejects inverted ranges. */
    double x = -1;
    assert(p3_kms_touch_axis_scale(500, 0, 1000, &x) && x == 0.5);
    assert(p3_kms_touch_axis_scale(-50, 0, 1000, &x) && x == 0.0);
    assert(p3_kms_touch_axis_scale(2000, 0, 1000, &x) && x == 1.0);
    assert(!p3_kms_touch_axis_scale(5, 10, 10, &x));
    assert(!p3_kms_touch_axis_scale(5, 0, 10, NULL));
    assert(!p3_kms_touch_capable(0,1,0,0,0)); /* ADC gamepad ABS_X/Y */
    assert(p3_kms_touch_capable(1,0,0,1,0));   /* MT tracking */
    assert(p3_kms_touch_capable(0,1,1,0,0));   /* BTN_TOUCH */
    assert(p3_kms_touch_capable(0,1,0,0,1));   /* direct property */

    puts("PASS: P3 KMS pure helpers (card discovery scan, BO geometry validation, touch axis scaling)");
    return 0;
}
