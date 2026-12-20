#include "play_state.h"
#include "animation.h"
#include "segment_symbols.h"
#include "segmented_address.h"
#include <string.h>
extern int memcmp(const void *, const void *, size_t);

#define STRIDE (22*sizeof(Vec3s)+2)
static PlayState play;
static u8 bank[4*STRIDE] __attribute__((aligned(16)));
static u8 out[STRIDE+16] __attribute__((aligned(16)));
static LinkAnimationHeader header;
uintptr_t gSegments[NUM_SEGMENTS];
static unsigned sends,receives;
extern void AnimTask_LoadPlayerFrame(PlayState*,AnimTaskData*);
const void *PortRgds_MappedFileBase(uintptr_t start,u32 size){
    if(start!=(uintptr_t)_link_animetionSegmentRomStart ||
       size!=(uintptr_t)_link_animetionSegmentRomEnd-start)return NULL;
    return bank;
}
void PortRgds_SceneFault(const char *reason,uintptr_t a,uintptr_t b){
    (void)reason;(void)a;(void)b;__builtin_trap();
}
void osCreateMesgQueue(OSMesgQueue* q,OSMesg* msg,s32 count){
    memset(q,0,sizeof *q);q->msg=msg;q->msgCount=count;
}
s32 osSendMesg(OSMesgQueue* q,OSMesg msg,s32 flag){
    (void)flag;if(q->validCount>=q->msgCount)return -1;
    q->msg[q->validCount++]=msg;sends++;return 0;
}
s32 osRecvMesg(OSMesgQueue* q,OSMesg* msg,s32 flag){
    (void)msg;(void)flag;if(!q->validCount)return -1;
    q->validCount--;receives++;return 0;
}
#define CHECK(c,n) do{if(!(c))return n;}while(0)
int main(int argc,char **argv){
    unsigned f,i;
    _Static_assert(STRIDE==0x86,"actual Link frame stride");
    for(i=0;i<sizeof bank;i++)bank[i]=(u8)(i*17+i/STRIDE);
    header.common.frameCount=4;header.segment=bank;
    if(argc>1){
        if(argv[1][0]=='p')header.segment=(void*)((uintptr_t)bank-2);
        if(argv[1][0]=='e')header.segment=bank+((uintptr_t)_link_animetionSegmentRomEnd-(uintptr_t)_link_animetionSegmentRomStart)-2;
        if(argv[1][0]=='o')header.segment=bank+1;
        AnimTaskQueue_AddLoadPlayerFrame(&play,&header,argv[1][0]=='f'?4:0,
            argv[1][0]=='l'?256:22,(Vec3s*)out);
        return 2;
    }
    for(f=0;f<4;f++){
        memset(out,0x5a,sizeof out);
        AnimTaskQueue_AddLoadPlayerFrame(&play,&header,f,22,(Vec3s*)out);
        CHECK(play.animTaskQueue.count==f+1&&sends==f+1,1);
        CHECK(!memcmp(out,bank+f*STRIDE,STRIDE),2);
        for(i=STRIDE;i<sizeof out;i++)CHECK(out[i]==0x5a,3);
        AnimTask_LoadPlayerFrame(&play,&play.animTaskQueue.tasks[f].data);
        CHECK(receives==f+1&&play.animTaskQueue.tasks[f].data.loadPlayerFrame.msgQueue.validCount==0,4);
    }
    return 0;
}
