#include "runtime_capture.h"
#include "gfx_rgds_gles.h"
#include "banana_platform.h"
#include "native_texture_order.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static _Alignas(8) uint8_t frame[RGDS_W*RGDS_H*2],preview[64*112*2];
static void *preview_dst;
static int fail_frame,fail_preview,frame_calls,preview_calls,order;
static int desktop_top,desktop_stack;
int rgds_gles_request_preview(void *dst,unsigned w,unsigned h){
    if(preview_dst||!dst||w!=64||h!=112)return 0;
    preview_dst=dst;return 1;
}
int rgds_gles_preview_pending(void){return preview_dst!=NULL;}
void *rgds_gles_take_preview(size_t *bytes){
    preview_calls++;
    void *p=preview_dst;preview_dst=NULL;
    *bytes=fail_preview?0:sizeof preview;return fail_preview?NULL:p;
}
int rgds_gles_capture_top5551(void *dst,size_t bytes){
    frame_calls++;assert(dst==frame&&bytes==sizeof frame);
    if(fail_frame)return 0;
    memset(dst,0x5a,bytes);return 1;
}
void PortRgds_ForgetTextureRange(void *p,size_t n){
    assert((p==frame&&n==sizeof frame)||(p==preview&&n==sizeof preview));
    assert(!(order&1));order++;
}
void gfx_texture_cache_invalidate_range(const void *p,uint32_t n){
    assert((p==frame&&n==sizeof frame)||(p==preview&&n==sizeof preview));
    assert(order&1);order++;
}
uint8_t *rgds_platform_debug_capture_stack(int *w,int *h){
    desktop_stack++;*w=*h=0;return NULL;
}
int rgds_gles_debug_capture_top(uint8_t *p,size_t n){
    (void)p;(void)n;desktop_top++;return 0;
}
int main(void){
    struct RgdsCaptureState c={0};
    assert(!rgds_capture_pending(&c));
    assert(!rgds_capture_add_tick(&c,0));
    assert(rgds_capture_add_tick(&c,9));
    assert(!rgds_capture_add_tick(&c,9)&&!rgds_capture_add_tick(&c,8));
    assert(rgds_capture_add_tick(&c,20));
    assert(!rgds_capture_pending(&c)&&rgds_capture_needs_visible(&c,9));
    assert(!rgds_capture_needs_visible(&c,8));
    assert(!rgds_capture_request_frame(&c,0,0,frame));
    assert(!rgds_capture_request_frame(&c,1,1,frame));
    assert(!rgds_capture_request_frame(&c,1,0,frame+1));
    assert(!rgds_capture_request_frame(&c,1,0,NULL));
    assert(rgds_capture_request_frame(&c,1,0,frame));
    assert(!rgds_capture_request_frame(&c,1,0,frame));
    assert(!rgds_capture_request_preview(&c,0,0,preview,64,112));
    assert(!rgds_capture_request_preview(&c,1,1,preview,64,112));
    assert(rgds_capture_request_preview(&c,1,0,preview,64,112));
    assert(rgds_capture_pending(&c)&&rgds_capture_needs_visible(&c,1));
    assert(rgds_capture_complete(&c,1)&&!rgds_capture_pending(&c));
    assert(frame_calls==1&&preview_calls==1&&order==4&&frame[0]==0x5a);
    assert(rgds_capture_complete(&c,1)&&frame_calls==1&&preview_calls==1);
    fail_frame=1;
    assert(rgds_capture_request_frame(&c,1,0,frame));
    assert(rgds_capture_request_preview(&c,1,0,preview,64,112));
    assert(!rgds_capture_complete(&c,2)&&!c.frame_dst&&preview_dst);
    assert(frame_calls==2&&preview_calls==1&&order==4);
    fail_preview=1;
    assert(!rgds_capture_complete(&c,2)&&!rgds_capture_pending(&c)&&order==4);
    assert(!rgds_capture_complete(&c,9)&&c.next==1&&desktop_stack==1&&desktop_top==0);
    assert(!rgds_capture_needs_visible(&c,9)&&rgds_capture_needs_visible(&c,20));
    for(unsigned t=21;t<=82;t++)assert(rgds_capture_add_tick(&c,t));
    assert(c.count==64&&!rgds_capture_add_tick(&c,83));
    puts("PASS: canonical capture ownership, failure ordering, preview and diagnostic queue");
    return 0;
}
