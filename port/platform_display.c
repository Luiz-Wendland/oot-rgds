#define _POSIX_C_SOURCE 200809L
#include "platform_display.h"
#include "gfx_rgds_gles.h"
#include "dobra_frame.h"
#include <stdlib.h>
#include <time.h>

static uint64_t mono_ns(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;}

void rgds_display_reset(struct RgdsDisplay *d){
    d->swaps=0;d->pending=0;d->stats=(struct RgdsPoseHostStats){0};
}
int rgds_display_is_open(const struct RgdsDisplay *d){return d->window!=NULL;}
struct RgdsDisplayGeometry rgds_display_classify_geometry(int w,int h){
    struct RgdsDisplayGeometry g={.width=w,.height=h,.stacked_4_3=dobra_stacked_4_3(w,h)};
    if(g.stacked_4_3){g.panel_width=w;g.panel_height=h/2;}
    return g;
}
void rgds_display_drawable(const struct RgdsDisplay *d,int *w,int *h){SDL_GL_GetDrawableSize(d->window,w,h);}
void rgds_display_window_size(const struct RgdsDisplay *d,int *w,int *h){SDL_GetWindowSize(d->window,w,h);}
struct RgdsDisplayGeometry rgds_display_geometry(const struct RgdsDisplay *d){
    int w=0,h=0;
    if(d->window)rgds_display_drawable(d,&w,&h);
    return rgds_display_classify_geometry(w,h);
}
const char *rgds_display_open(struct RgdsDisplay *d,int desktop){
    int w=640,h=960;SDL_DisplayMode mode;
    if(!desktop){if(SDL_GetCurrentDisplayMode(0,&mode)<0||!dobra_stacked_4_3(mode.w,mode.h)){return "expected two vertically stacked 4:3 panels";}w=mode.w;h=mode.h;}
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);SDL_GL_SetAttribute(SDL_GL_RED_SIZE,8);SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE,8);SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,8);SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE,8);SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,0);SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
    d->window=SDL_CreateWindow("OoT RGDS native (development)",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,w,h,SDL_WINDOW_OPENGL|SDL_WINDOW_SHOWN|(desktop?0:SDL_WINDOW_FULLSCREEN));
    if(!d->window)return "SDL_CreateWindow";
    d->context=SDL_GL_CreateContext(d->window);if(!d->context)return "SDL_GL_CreateContext";
    int dw,dh;SDL_GL_GetDrawableSize(d->window,&dw,&dh);if(!desktop&&(dw!=w||dh!=h))return "unexpected drawable geometry";
    if(!rgds_gles_open(SDL_GL_GetProcAddress))return rgds_gles_error();
    return NULL;
}
void rgds_display_close_context(struct RgdsDisplay *d){
    if(d->context){
        if(d->window)rgds_gles_close();
        SDL_GL_DeleteContext(d->context);d->context=NULL;
    }
}
void rgds_display_close_window(struct RgdsDisplay *d){
    if(d->window){SDL_DestroyWindow(d->window);d->window=NULL;}
}
int rgds_display_restore_context(struct RgdsDisplay *d){
    return SDL_GL_MakeCurrent(d->window,d->context)==0&&rgds_gles_verify_state();
}
int rgds_display_set_vsync(void){return SDL_GL_SetSwapInterval(1)==0;}
int rgds_display_pending(const struct RgdsDisplay *d){return d->pending;}
void rgds_display_discard(struct RgdsDisplay *d){d->pending=0;}
void rgds_display_swap(struct RgdsDisplay *d){
    SDL_GL_SwapWindow(d->window);d->swaps++;
}
void rgds_display_consume(struct RgdsDisplay *d,int allowed){
    if(!d->pending)return;
    d->pending=0; /* consume exactly once, before requesting the swap */
    if(d->window&&allowed)rgds_display_swap(d);
}
int rgds_display_finish_compose(struct RgdsDisplay *d,int measured,uint64_t start,uint64_t drawn){
    int w,h;SDL_GL_GetDrawableSize(d->window,&w,&h);
    int ok=rgds_gles_finish_top();
    uint64_t finished=measured?mono_ns():0;
    d->pending=ok&&rgds_gles_compose(w,h);
    uint64_t composed=measured?mono_ns():0;
    if(measured&&d->pending){
        d->stats.composed++;
        if(start&&drawn>=start&&finished>=drawn&&composed>=finished){
            d->stats.geometry_ns+=drawn-start;
            d->stats.finish_ns+=finished-drawn;
            d->stats.compose_ns+=composed-finished;
            d->stats.timed++;
        }else d->stats.clock_invalid++;
    }
    return d->pending;
}

int rgds_display_draw_pose(struct RgdsDisplay *d,unsigned pose){
    if(d->pending)return 0;
    uint64_t start=mono_ns();
    if(!rgds_gles_draw_recorded(pose))return 0;
    return rgds_display_finish_compose(d,1,start,mono_ns())?1:-1;
}
int rgds_display_draw_hidden(struct RgdsDisplay *d){
    if(d->pending)return 0;
    uint64_t start=mono_ns();
    if(!rgds_gles_draw_hidden_canonical())return 0;
    uint64_t drawn=mono_ns();
    if(!rgds_gles_finish_top())return 0;
    uint64_t finished=mono_ns();
    d->stats.hidden++;
    if(start&&drawn>=start&&finished>=drawn){
        d->stats.geometry_ns+=drawn-start;
        d->stats.finish_ns+=finished-drawn;d->stats.timed++;
    }else d->stats.clock_invalid++;
    /* No composition, no pending swap. Canonical game depth remains. */
    return 1;
}

uint8_t *rgds_display_capture(struct RgdsDisplay *d,int *w,int *h){
    if(!d->window||!d->pending||!w||!h)return NULL;
    SDL_GL_GetDrawableSize(d->window,w,h);
    if(*w<=0||*h<=0||*w>4096||*h>4096)return NULL;
    size_t bytes=(size_t)*w**h*4u;
    uint8_t *rgba=malloc(bytes);
    if(rgba&&!rgds_gles_debug_capture_stacked(*w,*h,rgba,bytes)){free(rgba);return NULL;}
    return rgba;
}
