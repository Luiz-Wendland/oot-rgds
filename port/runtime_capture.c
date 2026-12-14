#include "runtime_capture.h"
#include "gfx_rgds_gles.h"
#include "banana_platform.h"
#include "native_texture_order.h"
#include <stdio.h>
#include <stdlib.h>

extern void gfx_texture_cache_invalidate_range(const void*,uint32_t);
int rgds_capture_add_tick(struct RgdsCaptureState *c,unsigned tick){
    if(!tick||c->count==64||
       (c->count&&tick<=c->ticks[c->count-1]))return 0;
    c->ticks[c->count++]=tick;return 1;
}
/* Explicit desktop only, in the private data directory; never overwrite. */
static int write_ppm(const char *path,const uint8_t *rgba,int w,int h){
    uint8_t *row=malloc((size_t)w*3);
    if(!row)return 0;
    FILE *out=fopen(path,"wbx");
    if(!out){free(row);return 0;}
    int ok=fprintf(out,"P6\n%d %d\n255\n",w,h)>0;
    for(int y=0;ok&&y<h;y++){
        const uint8_t *src=rgba+(size_t)(h-1-y)*w*4u;
        for(int x=0;x<w;x++){
            row[x*3]=src[x*4];row[x*3+1]=src[x*4+1];row[x*3+2]=src[x*4+2];
        }
        ok=fwrite(row,1,(size_t)w*3,out)==(size_t)w*3;
    }
    if(fclose(out))ok=0;
    free(row);
    if(!ok)remove(path); /* only this newly-created incomplete output */
    return ok;
}
static int desktop_capture(unsigned tick){
    const size_t bytes=RGDS_W*RGDS_H*4u;
    uint8_t *top=malloc(bytes);
    int w=0,h=0;
    uint8_t *stack=rgds_platform_debug_capture_stack(&w,&h);
    int ok=top&&stack&&rgds_gles_debug_capture_top(top,bytes);
    char top_path[64],stack_path[64];
    snprintf(top_path,sizeof top_path,"desktop-top-%u.ppm",tick);
    snprintf(stack_path,sizeof stack_path,"desktop-stack-%u.ppm",tick);
    if(ok)ok=write_ppm(top_path,top,RGDS_W,RGDS_H)&&write_ppm(stack_path,stack,w,h);
    free(top);free(stack);
    if(ok)fprintf(stderr,"[desktop] private canonical capture tick=%u files=%s,%s\n",tick,top_path,stack_path);
    return ok;
}

int rgds_capture_request_preview(struct RgdsCaptureState *c,int in_update,int recorded,
                                 void *dst,unsigned w,unsigned h){
    (void)c; /* Renderer owns the actual preview allocation and completion. */
    if(!in_update||recorded||!rgds_gles_request_preview(dst,w,h)){
        fprintf(stderr,"[native-game] invalid equipment preview request\n");return 0;
    }
    return 1;
}
int rgds_capture_request_frame(struct RgdsCaptureState *c,int in_update,int recorded,void *dst){
    if(!in_update||recorded||c->frame_dst||!dst||((uintptr_t)dst&7u)){
        fprintf(stderr,"[native-game] invalid pause/transition capture request\n");return 0;
    }
    c->frame_dst=dst;return 1;
}
int rgds_capture_pending(const struct RgdsCaptureState *c){
    return c->frame_dst!=NULL||rgds_gles_preview_pending();
}
int rgds_capture_needs_visible(const struct RgdsCaptureState *c,uint64_t tick){
    return rgds_capture_pending(c)||(c->next<c->count&&tick==c->ticks[c->next]);
}
int rgds_capture_complete(struct RgdsCaptureState *c,uint64_t tick){
    int ok=1;
    if(ok&&c->frame_dst){
        const size_t bytes=RGDS_W*RGDS_H*2u;
        ok=rgds_gles_capture_top5551(c->frame_dst,bytes);
        if(ok){
            PortRgds_ForgetTextureRange(c->frame_dst,bytes);
            gfx_texture_cache_invalidate_range(c->frame_dst,(uint32_t)bytes);
        }
        c->frame_dst=NULL;
        if(!ok){fprintf(stderr,"[native-game] canonical pause/transition capture failed\n");}
    }
    if(ok&&rgds_gles_preview_pending()){
        size_t bytes=0;void *dst=rgds_gles_take_preview(&bytes);
        if(!dst||!bytes){fprintf(stderr,"[native-game] equipment preview missing canonical completion\n");ok=0;}
        else{PortRgds_ForgetTextureRange(dst,bytes);gfx_texture_cache_invalidate_range(dst,(uint32_t)bytes);}
    }
    if(ok&&c->next<c->count&&
       tick==c->ticks[c->next]){
        if(!desktop_capture(c->ticks[c->next])){
            fprintf(stderr,"[desktop] requested canonical capture failed (use a fresh private data directory)\n");
            ok=0;
        }
        c->next++;
    }
    return ok;
}
