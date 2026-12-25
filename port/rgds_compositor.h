#ifndef RGDS_COMPOSITOR_H
#define RGDS_COMPOSITOR_H
#include "gfx_rgds_gles.h"
#include "gl_dispatch.h"

/* Context-owned lower screen image and fullscreen drawing resources.
 * The upper image is borrowed from the target owner for each draw.
 * No gameplay, canonical readback, SDL or swap policy here. */
struct RgdsCompositor {
    GLuint compose,cvao,bottom;
    GLint compose_flip,compose_dim,compose_filter_mode,compose_filter_intensity;
    GLuint compose_plain;
    GLint compose_plain_flip;
    int bottom_shadow_valid;
    /* CPU-owned snapshot of the last successful panel publication.
     * No readback, separate texture or change of panel update cadence. */
    uint8_t bottom_shadow[RGDS_W*RGDS_H*4];
    int menu_visible,filter_mode,force_compose_clear;
    float filter_intensity;
};
struct RgdsComposeServices {
    const struct rgds_gl_dispatch *gl;
    struct RgdsRenderStats *stats;
    int (*fail)(const char *,...);
    int (*check)(const char *);
};
/* Compile in the original order and share the fullscreen vertex shader.
 * Depth program belongs to the target owner; VAO is borrowed for depth
 * readback until context teardown. Partial failure is closed by owner. */
int rgds_compositor_open_programs(struct RgdsCompositor *c,
    const struct RgdsComposeServices *svc,GLuint *depth_program,
    GLuint (*shader)(GLenum,const char *),GLuint (*link_program)(GLuint,GLuint));
int rgds_compositor_open_bottom(struct RgdsCompositor *c,
    const struct RgdsComposeServices *svc,void (*init_tex)(GLuint,int,int,const void *));
void rgds_compositor_close_programs(struct RgdsCompositor *c,const struct rgds_gl_dispatch *gl);
void rgds_compositor_close_vao(struct RgdsCompositor *c,const struct rgds_gl_dispatch *gl);
void rgds_compositor_close_bottom(struct RgdsCompositor *c,const struct rgds_gl_dispatch *gl);
void rgds_compositor_invalidate_bottom(struct RgdsCompositor *c);
void rgds_compositor_set_filter(struct RgdsCompositor *c,int mode,int intensity_pct);
void rgds_compositor_set_menu(struct RgdsCompositor *c,int visible);
int rgds_compositor_bottom(struct RgdsCompositor *c,const struct RgdsComposeServices *svc,
                           const uint8_t rgba[RGDS_W*RGDS_H*4]);
/* On success the caller restores game draw state and checks GL before
 * counting a completed composition. No global state cache survives. */
int rgds_compositor_draw(struct RgdsCompositor *c,const struct RgdsComposeServices *svc,
                         GLuint top,int w,int h);
/* Phase 3 KMS scanout helpers: same shaders/mapping as compose_draw, but
 * each layer goes to its own color attachment (no stacked FBO). Upper uses
 * flip_y=0 and optional effects/overlay; lower is nearest flip_y=1. */
int rgds_compositor_upper_to_fbo(struct RgdsCompositor *c,const struct RgdsComposeServices *svc,
                                 GLuint top,GLuint fbo,int w,int h,int with_overlay);
int rgds_compositor_lower_to_fbo(struct RgdsCompositor *c,const struct RgdsComposeServices *svc,
                                 GLuint fbo,int w,int h);
#endif
