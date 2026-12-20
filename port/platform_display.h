#ifndef RGDS_PLATFORM_DISPLAY_H
#define RGDS_PLATFORM_DISPLAY_H
#include <SDL.h>
#include "platform_display_types.h"
#include "rgds_gpu_timer.h"

/* One game/render owner; no SDL window, GL context or swap token is
 * stored by gameplay. Context destruction and window destruction are
 * separate to retain shutdown ordering relative to the controller. */
struct RgdsDisplay {
    SDL_Window *window;
    SDL_GLContext context;
    int pending,egl_probe;
    int stacked_width,stacked_height;
    struct RgdsGpuTimer gpu_timer;
    uint64_t swaps;
    struct RgdsPoseHostStats stats;
};
void rgds_display_reset(struct RgdsDisplay *d);
int rgds_display_is_open(const struct RgdsDisplay *d);
/* Handheld-only: remove inherited readback fallback unless explicitly requested. */
int rgds_display_protect_zero_copy(void);
int rgds_display_prepare_handheld(void);
/* NULL means success. On error the owner closes any partial resources. */
const char *rgds_display_open(struct RgdsDisplay *d,int desktop);
void rgds_display_close_context(struct RgdsDisplay *d);
void rgds_display_close_window(struct RgdsDisplay *d);
int rgds_display_restore_context(struct RgdsDisplay *d);
int rgds_display_set_vsync(void);
void rgds_display_drawable(const struct RgdsDisplay *d,int *w,int *h);
void rgds_display_window_size(const struct RgdsDisplay *d,int *w,int *h);
struct RgdsDisplayGeometry rgds_display_geometry(const struct RgdsDisplay *d);
struct RgdsDisplayGeometry rgds_display_classify_geometry(int w,int h);
int rgds_display_pending(const struct RgdsDisplay *d);
void rgds_display_discard(struct RgdsDisplay *d);
/* Finish the actual upper image and compose; result owns exactly one token. */
int rgds_display_finish_compose(struct RgdsDisplay *d,int measured,
                                uint64_t start,uint64_t drawn);
/* 1=ready, 0=recorded draw rejected, -1=composition failed. */
int rgds_display_draw_pose(struct RgdsDisplay *d,unsigned pose);
int rgds_display_draw_hidden(struct RgdsDisplay *d);
/* Consume before swap, including when the caller forbids presentation. */
void rgds_display_consume(struct RgdsDisplay *d,int allowed);
/* Menu/resume/probe use a direct swap after their own composition. */
void rgds_display_swap(struct RgdsDisplay *d);
uint8_t *rgds_display_capture(struct RgdsDisplay *d,int *w,int *h);
#endif
