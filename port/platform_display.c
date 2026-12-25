#define _POSIX_C_SOURCE 200809L
#include "platform_display.h"
#include "gfx_rgds_gles.h"
#include "dobra_frame.h"
#include "perf_overlay.h"
#ifdef RGDS_P3_KMS
#include "p3_kms.h"
#include "p3_present.h"
#endif
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static uint64_t mono_ns(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;}

static int kms_requested(void){
    const char *e=getenv("RGDS_DISPLAY_KMS");
    return e&&!strcmp(e,"1");
}

int rgds_display_protect_zero_copy(void){
    const char *force=getenv("RGDS_DIAG_READBACK");
    if(force&&!strcmp(force,"1")){
        fprintf(stderr,"[platform] explicit diagnostic readback override\n");
        return SDL_setenv("SDL_BANANA_READBACK","1",1)==0;
    }
    if(getenv("SDL_BANANA_READBACK")){
        fprintf(stderr,"[platform] clearing inherited SDL_BANANA_READBACK\n");
        return unsetenv("SDL_BANANA_READBACK")==0;
    }
    return 1;
}

int rgds_display_prepare_handheld(void){
    const char *diag=getenv("RGDS_DIAG_TRACE");
    int trace=diag&&!strcmp(diag,"1");
    int kms=kms_requested();
    /* With KMS the backend owns DRM directly; SDL_BANANA_PANELS must stay
     * unset or SDL's dummy/offscreen driver would open the same DRM card.
     * If KMS fails before activation, rgds_display_open reinitializes the
     * SDL video subsystem with SDL_BANANA_PANELS=stack for safe fallback. */
#ifdef RGDS_P3_KMS
    if(kms){
        if(unsetenv("SDL_BANANA_PANELS"))return 0;
    }else if(SDL_setenv("SDL_BANANA_PANELS","stack",1))return 0;
#else
    if(SDL_setenv("SDL_BANANA_PANELS","stack",1))return 0;
#endif
    /* Preserve an explicit process setting; otherwise SDL's default focus gate
     * can discard joystick state updates for Banana's offscreen window. */
    if(unsetenv("EGL_PLATFORM")||!rgds_display_protect_zero_copy()||
       SDL_setenv("SDL_VIDEODRIVER","offscreen",1)||
       SDL_setenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS","1",0))return 0;
    if(trace&&SDL_setenv("SDL_BANANA_TRACE","1",1))return 0;
    fprintf(stderr,"[native-display] stack=%d kms_requested=%d readback_requested=%d trace=%d\n",
            !kms,getenv("RGDS_DISPLAY_KMS")!=NULL,
            getenv("SDL_BANANA_READBACK")!=NULL,getenv("SDL_BANANA_TRACE")!=NULL);
    return 1;
}

static int egl_has_extension(const char *list,const char *name){
    size_t n=strlen(name);
    if(!list)return 0;
    for(const char *p=list;(p=strstr(p,name))!=NULL;p+=n)
        if((p==list||p[-1]==' ')&&(!p[n]||p[n]==' '))return 1;
    return 0;
}

/* Optional, bounded diagnostics of the EGL display/surface already current
 * on this thread. No new EGL display, no swap policy change, no damage
 * hint, and no EGL SDK dependency. Linux EGL opaque handles / scalar ABI.
 * Querying buffer age may acquire a back buffer; never do it by default. */
static void probe_egl(uint64_t swaps){
    enum { EXTENSIONS=0x3055, DRAW=0x3059, BUFFER_AGE=0x313d };
    void *lib=SDL_LoadObject("libEGL.so.1");
    if(!lib){fprintf(stderr,"[egl-probe] libEGL unavailable\n");return;}
    void *(*current_display)(void)=(void *(*)(void))SDL_LoadFunction(lib,"eglGetCurrentDisplay");
    void *(*current_surface)(int32_t)=(void *(*)(int32_t))SDL_LoadFunction(lib,"eglGetCurrentSurface");
    const char *(*query_string)(void *,int32_t)=(const char *(*)(void *,int32_t))SDL_LoadFunction(lib,"eglQueryString");
    unsigned int (*query_surface)(void *,void *,int32_t,int32_t *)=
        (unsigned int (*)(void *,void *,int32_t,int32_t *))SDL_LoadFunction(lib,"eglQuerySurface");
    void *display=current_display?current_display():NULL;
    void *surface=current_surface?current_surface(DRAW):NULL;
    const char *extensions=display&&surface&&query_string?query_string(display,EXTENSIONS):NULL;
    if(!extensions){
        fprintf(stderr,"[egl-probe] current EGL display/surface unavailable\n");
    }else{
        int buffer_age=egl_has_extension(extensions,"EGL_EXT_buffer_age");
        int partial=egl_has_extension(extensions,"EGL_KHR_partial_update");
        int damage_khr=egl_has_extension(extensions,"EGL_KHR_swap_buffers_with_damage");
        int damage_ext=egl_has_extension(extensions,"EGL_EXT_swap_buffers_with_damage");
        int32_t age=-1;
        int queried=0;
        if((buffer_age||partial)&&query_surface)
            queried=query_surface(display,surface,BUFFER_AGE,&age)!=0;
        fprintf(stderr,"[egl-probe] swap=%llu buffer_age=%d partial_update=%d swap_damage_khr=%d swap_damage_ext=%d age_ok=%d age=%d\n",
            (unsigned long long)swaps,buffer_age,partial,damage_khr,damage_ext,queried,queried?(int)age:-1);
    }
    SDL_UnloadObject(lib);
}

void rgds_display_reset(struct RgdsDisplay *d){
    d->gpu_timer=(struct RgdsGpuTimer){0};
    d->stacked_width=d->stacked_height=0;
    d->swaps=0;d->pending=0;d->egl_probe=0;d->stats=(struct RgdsPoseHostStats){0};
    d->kms=NULL;d->backend=0;d->kms_pending_slot=-1;d->kms_pending_kind=0;
    d->kms_lower_dirty=0;d->kms_menu_key=-1;d->backend_reason[0]=0;
}
int rgds_display_backend(const struct RgdsDisplay *d){return d?d->backend:0;}
const char *rgds_display_backend_reason(const struct RgdsDisplay *d){
    return d&&d->backend_reason[0]?d->backend_reason:"";
}
int rgds_display_is_open(const struct RgdsDisplay *d){return d&&(d->window!=NULL||d->kms!=NULL);}
struct RgdsDisplayGeometry rgds_display_classify_geometry(int w,int h){
    struct RgdsDisplayGeometry g={.width=w,.height=h,.stacked_4_3=dobra_stacked_4_3(w,h)};
    if(g.stacked_4_3){g.panel_width=w;g.panel_height=h/2;}
    return g;
}
void rgds_display_drawable(const struct RgdsDisplay *d,int *w,int *h){
    if(d&&d->kms){
        /* Virtual stacked coordinate space for UI/touch; physical scanout
         * is two independent 1024x768 CRTC/BO pairs. */
        if(w)*w=d->stacked_width?d->stacked_width:1024;
        if(h)*h=d->stacked_height?d->stacked_height:1536;
        return;
    }
    SDL_GL_GetDrawableSize(d->window,w,h);
}
void rgds_display_window_size(const struct RgdsDisplay *d,int *w,int *h){
    if(d&&d->kms){rgds_display_drawable(d,w,h);return;}
    SDL_GetWindowSize(d->window,w,h);
}
struct RgdsDisplayGeometry rgds_display_geometry(const struct RgdsDisplay *d){
    int w=0,h=0;
    if(rgds_display_is_open(d))rgds_display_drawable(d,&w,&h);
    return rgds_display_classify_geometry(w,h);
}

static const char *open_sdl(struct RgdsDisplay *d,int desktop){
    int w=640,h=960;SDL_DisplayMode mode;
    if(!desktop){if(SDL_GetCurrentDisplayMode(0,&mode)<0||!dobra_stacked_4_3(mode.w,mode.h)){return "expected two vertically stacked 4:3 panels";}w=mode.w;h=mode.h;}
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);SDL_GL_SetAttribute(SDL_GL_RED_SIZE,8);SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE,8);SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,8);SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE,8);SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,0);SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
    d->window=SDL_CreateWindow("OoT RGDS native (development)",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,w,h,SDL_WINDOW_OPENGL|SDL_WINDOW_SHOWN|(desktop?0:SDL_WINDOW_FULLSCREEN));
    if(!d->window)return "SDL_CreateWindow";
    {
        const char *input_trace=getenv("RGDS_INPUT_TRACE");
        if(!desktop&&input_trace&&!strcmp(input_trace,"1")){
            const char *driver=SDL_GetCurrentVideoDriver();
            int keyboard_focus=SDL_GetKeyboardFocus()!=NULL;
            int window_keyboard_focus=(SDL_GetWindowFlags(d->window)&SDL_WINDOW_INPUT_FOCUS)!=0;
            int background_joystick=SDL_GetHintBoolean(
                SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,SDL_FALSE)!=SDL_FALSE;
            fprintf(stderr,"[physical-sdl] video_driver=%s keyboard_focus=%d window_keyboard_focus=%d joystick_background=%d\n",
                    driver?driver:"unavailable",keyboard_focus,window_keyboard_focus,background_joystick);
        }
    }
    d->context=SDL_GL_CreateContext(d->window);if(!d->context)return "SDL_GL_CreateContext";
    int dw,dh;SDL_GL_GetDrawableSize(d->window,&dw,&dh);if(!desktop&&(dw!=w||dh!=h))return "unexpected drawable geometry";
    if(!desktop){d->stacked_width=w;d->stacked_height=h;}
    if(!rgds_gles_open(SDL_GL_GetProcAddress))return rgds_gles_error();
    const char *timing=getenv("RGDS_DIAG_GPU_TIMER");
    if(timing&&(!strcmp(timing,"1")||!strcmp(timing,"composition"))){
        d->gpu_timer.composition_only=!strcmp(timing,"composition");
        fprintf(stderr,"[native-gpu] timer=%s\n",
                rgds_gpu_timer_open(&d->gpu_timer,SDL_GL_GetProcAddress)?"enabled":"unavailable");
    }
    const char *probe=getenv("RGDS_EGL_PROBE");
    d->egl_probe=probe&&!strcmp(probe,"1");
    if(d->egl_probe)probe_egl(0);
    return NULL;
}

const char *rgds_display_open(struct RgdsDisplay *d,int desktop){
#ifdef RGDS_P3_KMS
    if(!desktop&&kms_requested()){
        char reason[P3_REASON_MAX]={0};
        struct P3Kms *kms=NULL;
        if(p3_kms_open(&kms,reason,sizeof reason)){
            d->kms=kms;d->backend=P3_BACKEND_KMS;
            d->stacked_width=1024;d->stacked_height=1536;
            d->kms_pending_slot=-1;d->kms_pending_kind=0;
            snprintf(d->backend_reason,sizeof d->backend_reason,"kms active");
            fprintf(stderr,"[native-display] backend_requested=kms backend_effective=kms\n");
            return NULL;
        }
        snprintf(d->backend_reason,sizeof d->backend_reason,"%s",
                 reason[0]?reason:"kms init failed");
        fprintf(stderr,"[native-display] backend_requested=kms backend_effective=sdl reason=%s\n",
                d->backend_reason);
        /* KMS failed before activation and released its DRM master/fd.
         * Reinitialize SDL video with the panel mapping for safe fallback. */
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        if(SDL_setenv("SDL_BANANA_PANELS","stack",1)||SDL_InitSubSystem(SDL_INIT_VIDEO)<0)
            return "SDL video reinit for KMS fallback";
        d->backend=P3_BACKEND_SDL;d->kms=NULL;
    }else{
        d->backend=P3_BACKEND_SDL;
        if(!desktop&&kms_requested()==0&&getenv("RGDS_DISPLAY_KMS"))
            fprintf(stderr,"[native-display] backend_requested=%s backend_effective=sdl\n",
                    getenv("RGDS_DISPLAY_KMS"));
        if(!d->backend_reason[0])snprintf(d->backend_reason,sizeof d->backend_reason,"sdl default");
    }
#else
    if(!desktop&&kms_requested())
        fprintf(stderr,"[native-display] RGDS_DISPLAY_KMS=1 requested but built without RGDS_P3_KMS; effective=sdl\n");
    d->backend=0;
    snprintf(d->backend_reason,sizeof d->backend_reason,"sdl default");
#endif
    return open_sdl(d,desktop);
}

void rgds_display_close_context(struct RgdsDisplay *d){
#ifdef RGDS_P3_KMS
    if(d->kms){
        struct P3Kms *kms=d->kms;
        d->kms=NULL;d->kms_pending_slot=-1;d->kms_pending_kind=0;
        d->pending=0;d->kms_lower_dirty=0;
        p3_kms_close(kms);
        d->backend=0;
        if(d->window){SDL_DestroyWindow(d->window);d->window=NULL;}
        return;
    }
#endif
    if(d->context){
        rgds_gpu_timer_close(&d->gpu_timer);
        if(d->window)rgds_gles_close();
        SDL_GL_DeleteContext(d->context);d->context=NULL;
    }
}
void rgds_display_close_window(struct RgdsDisplay *d){
    if(d->window){SDL_DestroyWindow(d->window);d->window=NULL;}
}
int rgds_display_restore_context(struct RgdsDisplay *d){
#ifdef RGDS_P3_KMS
    if(d->kms){
        rgds_display_discard(d);
        p3_kms_poll(d->kms,mono_ns());
        char reason[P3_REASON_MAX]={0};
        if(!p3_kms_resume(d->kms,mono_ns(),reason,sizeof reason)){
            snprintf(d->backend_reason,sizeof d->backend_reason,"%s",
                     reason[0]?reason:"kms resume failed");
            fprintf(stderr,"[native-display] kms resume failed: %s\n",d->backend_reason);
            return 0;
        }
        d->kms_lower_dirty=1;d->kms_menu_key=-1;
        return 1;
    }
#endif
    rgds_display_discard(d);
    if(d->gpu_timer.pending)d->gpu_timer.pending=2;
    if(!d->window||!d->context||SDL_GL_MakeCurrent(d->window,d->context)!=0)return 0;
    if(d->stacked_width){
        int w=0,h=0;
        rgds_display_drawable(d,&w,&h);
        if(w!=d->stacked_width||h!=d->stacked_height){
            fprintf(stderr,"[native-display] resume geometry changed: %dx%d -> %dx%d\n",
                    d->stacked_width,d->stacked_height,w,h);
            return 0;
        }
    }
    if(!rgds_gles_verify_state())return 0;
    if(d->egl_probe)probe_egl(d->swaps);
    return 1;
}
int rgds_display_set_vsync(const struct RgdsDisplay *d){
    if(d&&d->kms)return 1;
    return SDL_GL_SetSwapInterval(1)==0;
}
int rgds_display_pending(const struct RgdsDisplay *d){return d->pending;}
void rgds_display_discard(struct RgdsDisplay *d){
#ifdef RGDS_P3_KMS
    if(d->kms&&d->kms_pending_slot>=0){
        p3_kms_discard_upper(d->kms,d->kms_pending_slot,mono_ns());
    }
#endif
    d->kms_pending_slot=-1;d->kms_pending_kind=0;d->pending=0;
}
void rgds_display_swap(struct RgdsDisplay *d){
    if(d->kms){rgds_display_consume(d,1);return;}
    SDL_GL_SwapWindow(d->window);d->swaps++;
    if(d->egl_probe&&d->swaps<=4)probe_egl(d->swaps);
}
int rgds_display_consume(struct RgdsDisplay *d,int allowed){
    d->pending=0; /* consume exactly once, before requesting the swap */
#ifdef RGDS_P3_KMS
    if(d->kms){
        int slot=d->kms_pending_slot;
        d->kms_pending_slot=-1;d->kms_pending_kind=0;
        if(slot>=0){
            if(!allowed){p3_kms_discard_upper(d->kms,slot,mono_ns());return 0;}
            /* Retry a retained lower dirty update independently if needed. */
            if(d->kms_lower_dirty)rgds_display_present_lower(d,0);
            int accepted=p3_kms_present_upper(d->kms,slot,mono_ns());
            if(accepted)d->swaps++;
            else fprintf(stderr,"[native-display] kms upper flip rejected (slot=%d)\n",slot);
            p3_kms_poll(d->kms,mono_ns());
            return accepted;
        }
        return 0;
    }
#endif
    if(d->window&&allowed){rgds_display_swap(d);return 1;}
    return 0;
}

#ifdef RGDS_P3_KMS
static void sync_kms_rerender(struct RgdsDisplay *d);
#endif
int rgds_display_present_lower(struct RgdsDisplay *d,int force){
#ifdef RGDS_P3_KMS
    if(d->kms){
        if(!force&&!d->kms_lower_dirty)return 1;
        uint64_t now=mono_ns();
        p3_kms_poll(d->kms,now);
        sync_kms_rerender(d);
        if(p3_kms_present_lower(d->kms,now))d->kms_lower_dirty=0;
        else d->kms_lower_dirty=1; /* retained: dirty update never discarded */
        return 1;
    }
#else
    (void)d;(void)force;
#endif
    return 1;
}

int rgds_display_present_menu(struct RgdsDisplay *d,int force){
    (void)force;
    if(!d->kms){
        rgds_display_discard(d);
        int w=0,h=0;
        if(d->window)rgds_display_drawable(d,&w,&h);
        if(!d->window||!rgds_gles_compose(w,h))return 0;
        rgds_display_swap(d);
        return 1;
    }
#ifdef RGDS_P3_KMS
    uint64_t now=mono_ns();
    p3_kms_poll(d->kms,now);
    sync_kms_rerender(d);
    int overlay=rgds_perf_overlay_enabled();
    int key=rgds_gles_presentation_epoch()*2+(overlay?1:0);
    if(!force&&d->kms_menu_key==key)return 1;
    rgds_display_discard(d);
    int slot=p3_kms_begin_composed_upper(d->kms,mono_ns(),overlay);
    if(slot<0)return 0;
    if(!p3_kms_present_upper(d->kms,slot,mono_ns())){
        fprintf(stderr,"[native-display] kms menu upper flip rejected\n");
        return 0;
    }
    d->swaps++;d->kms_menu_key=key;
    return 1;
#else
    return 0;
#endif
}

int rgds_display_poll_touch(struct RgdsDisplay *d,int *event,int64_t *contact,
                            double *stack_x,double *stack_y){
#ifdef RGDS_P3_KMS
    if(d&&d->kms&&event&&contact&&stack_x&&stack_y){
        struct P3KmsTouch t;
        if(!p3_kms_touch_poll(d->kms,&t))return 0;
        double sy=0;
        if(!p3_touch_lower_to_stacked(t.x,t.y,stack_x,&sy))return 0;
        *event=t.event;*contact=t.contact;*stack_y=sy;
        return 1;
    }
#endif
    (void)d;(void)event;(void)contact;(void)stack_x;(void)stack_y;
    return 0;
}

void rgds_display_suspend(struct RgdsDisplay *d){
#ifdef RGDS_P3_KMS
    if(d&&d->kms){
        rgds_display_discard(d);
        p3_kms_suspend(d->kms);
        d->kms_lower_dirty=0;
    }
#else
    (void)d;
#endif
}

int rgds_display_finish_compose(struct RgdsDisplay *d,int measured,uint64_t start,uint64_t drawn){
#ifdef RGDS_P3_KMS
    if(d->kms){
        if(!rgds_gles_finish_top())return 0;
        uint64_t finished=measured?mono_ns():0;
        int slot=p3_kms_begin_composed_upper(d->kms,mono_ns(),rgds_perf_overlay_enabled());
        if(slot<0) {
            /* A busy pool/pending flip is a skipped presentation, not a GL
             * failure. Keep the game loop alive and retry on a later tick. */
            d->pending=0;
            d->kms_pending_slot=-1;
            d->kms_pending_kind=0;
            return 1;
        }
        d->pending=slot>=0;
        d->kms_pending_slot=slot;
        d->kms_pending_kind=slot>=0?2:0;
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
#endif
    int w,h;SDL_GL_GetDrawableSize(d->window,&w,&h);
    int ok=rgds_gles_finish_top();
    uint64_t finished=measured?mono_ns():0;
    int timing=ok&&measured&&d->gpu_timer.composition_only&&rgds_gpu_timer_start(&d->gpu_timer);
    d->pending=ok&&rgds_gles_compose(w,h);
    if(timing)rgds_gpu_timer_end(&d->gpu_timer,d->pending);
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

#ifdef RGDS_P3_KMS
static void sync_kms_rerender(struct RgdsDisplay *d){
    if(!d->kms)return;
    if(p3_kms_take_rerender(d->kms)){
        d->kms_lower_dirty=1;d->kms_menu_key=-1;
    }
}
#endif
int rgds_display_draw_pose(struct RgdsDisplay *d,unsigned pose){
    if(d->pending)return 0;
#ifdef RGDS_P3_KMS
    if(d->kms){
        uint64_t now=mono_ns();
        p3_kms_poll(d->kms,now);
        sync_kms_rerender(d);
        if(p3_kms_upper_direct_allowed(d->kms,1024,768,0,0,0)){
            int timing=d->gpu_timer.id&&!d->gpu_timer.composition_only&&rgds_gpu_timer_start(&d->gpu_timer);
            uint64_t start=mono_ns();
            int slot=p3_kms_begin_direct_upper(d->kms,mono_ns());
            if(slot<0){
                if(timing)rgds_gpu_timer_end(&d->gpu_timer,0);
                /* Temporary pool pressure is a skipped pose, not a platform
                 * failure. The next scheduled pose will retry. */
                return 1;
            }
            int ok=rgds_gles_draw_recorded(pose);
            uint64_t drawn=mono_ns();
            if(ok&&!rgds_gles_finish_top())ok=0;
            uint64_t finished=mono_ns();
            if(!ok){
                p3_kms_discard_upper(d->kms,slot,mono_ns());
                if(timing)rgds_gpu_timer_end(&d->gpu_timer,0);
                return 0;
            }
            d->kms_pending_slot=slot;d->kms_pending_kind=1;d->pending=1;
            if(start&&drawn>=start&&finished>=drawn){
                d->stats.geometry_ns+=drawn-start;
                d->stats.finish_ns+=finished-drawn;d->stats.timed++;
            }else d->stats.clock_invalid++;
            if(timing)rgds_gpu_timer_end(&d->gpu_timer,1);
            return 1;
        }
        /* Non-native preset or filter/dim/menu/overlay active: compatible
         * composed path through RGBA8 upper target into a top scanout slot. */
        rgds_gles_select_scanout_upper(-1);
    }
#endif
    int timing=d->gpu_timer.id&&!d->gpu_timer.composition_only&&rgds_gpu_timer_start(&d->gpu_timer);
    uint64_t start=mono_ns();
    int result=0;
    if(rgds_gles_draw_recorded(pose))
        result=rgds_display_finish_compose(d,1,start,mono_ns())?1:-1;
    if(timing)rgds_gpu_timer_end(&d->gpu_timer,result==1);
    return result;
}
int rgds_display_draw_hidden(struct RgdsDisplay *d){
    if(d->pending)return 0;
#ifdef RGDS_P3_KMS
    if(d->kms)rgds_gles_select_scanout_upper(-1);
#endif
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
    if(!rgds_display_is_open(d)||!d->pending||!w||!h)return NULL;
    if(d->kms){
#ifdef RGDS_P3_KMS
        *w=1024;*h=1536;
        if(*w<=0||*h<=0||*w>4096||*h>4096)return NULL;
        size_t bytes=(size_t)*w*(size_t)*h*4u;
        uint8_t *rgba=malloc(bytes);
        if(!rgba)return NULL;
        int us=-1,ls=-1;
        int pending=d->kms_pending_slot>=0?d->kms_pending_slot:-1;
        if(!p3_kms_capture_slots(d->kms,pending,&us,&ls)||
           !rgds_gles_debug_capture_kms(us,ls,*w,*h,rgba,bytes)){
            free(rgba);return NULL;
        }
        return rgba;
#else
        return NULL;
#endif
    }
    if(!d->window)return NULL;
    SDL_GL_GetDrawableSize(d->window,w,h);
    if(*w<=0||*h<=0||*w>4096||*h>4096)return NULL;
    size_t bytes=(size_t)*w**h*4u;
    uint8_t *rgba=malloc(bytes);
    if(rgba&&!rgds_gles_debug_capture_stacked(*w,*h,rgba,bytes)){free(rgba);return NULL;}
    return rgba;
}
