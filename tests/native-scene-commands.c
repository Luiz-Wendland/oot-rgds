#include "native_scene_commands.h"
#include <string.h>
extern int memcmp(const void *,const void *,size_t);
extern void exit(int) __attribute__((noreturn));

typedef struct {
    SceneCmd root[3],night[2],adult[2];
    SceneCmd *alts[3];
} Group;
static Group linked,live,original;
static PlayState play;
static SceneTableEntry scene;
static RomFile rooms[2];
static int missing;
const void *PortRgds_MappedFileBase(uintptr_t start,u32 size){
    return !missing && (start==100 || start==500) && size==sizeof live ? &linked : NULL;
}
uintptr_t gSegments[NUM_SEGMENTS];
static unsigned value,calls;
static SceneCmdHandlerFunc handlers[SCENE_CMD_ID_MAX];
void PortRgds_SceneFault(const char *reason,uintptr_t a,uintptr_t b){
    (void)reason;(void)a;(void)b;exit(7);
}
static void record(struct PlayState *play,SceneCmd *cmd){
    (void)play;value=cmd->base.data1;calls++;
}
static void set(SceneCmd *cmd,u8 code,u8 value,uintptr_t data){
    memset(cmd,0,sizeof *cmd);cmd->base.code=code;cmd->base.data1=value;cmd->base.data2=data;
}
#define CHECK(c,n) do{if(!(c))return n;}while(0)
int main(int argc,char **argv){
    struct NativeSceneSpan span;
    play.sceneSegment=&live;
    play.loadedScene=&scene;
    scene.sceneFile=(RomFile){100,100+sizeof live};
    span=NativeScene_ResolveRoot(&play,live.root);
    CHECK(span.live==(uintptr_t)&live && span.size==sizeof live && span.linked==(uintptr_t)&linked,5);
    play.sceneSegment=NULL;
    play.roomCtx.curRoom.segment=(void*)&live;
    play.roomCtx.curRoom.num=1;
    play.roomList.count=2;
    play.roomList.romFiles=rooms;
    rooms[1]=(RomFile){500,500+sizeof live};
    if(argc>1){
        if(argv[1][0]=='r')play.roomCtx.curRoom.num=2;
        if(argv[1][0]=='n')play.roomCtx.curRoom.num=-1;
        if(argv[1][0]=='m')missing=1;
        if(argv[1][0]=='v')rooms[1].vromEnd=500;
        if(argv[1][0]=='u')play.roomCtx.curRoom.segment=NULL;
    }
    span=NativeScene_ResolveRoot(&play,live.root);
    CHECK(span.live==(uintptr_t)&live && span.size==sizeof live && span.linked==(uintptr_t)&linked,6);
    set(&linked.root[0],SCENE_CMD_ID_ALTERNATE_HEADER_LIST,0,(uintptr_t)linked.alts);
    set(&linked.root[1],SCENE_CMD_ID_ECHO_SETTINGS,10,0);
    set(&linked.root[2],SCENE_CMD_ID_END,0,0);
    set(&linked.night[0],SCENE_CMD_ID_ECHO_SETTINGS,20,0);
    set(&linked.night[1],SCENE_CMD_ID_END,0,0);
    set(&linked.adult[0],SCENE_CMD_ID_ECHO_SETTINGS,30,0);
    set(&linked.adult[1],SCENE_CMD_ID_END,0,0);
    linked.alts[0]=linked.night;
    linked.alts[1]=(SceneCmd*)(uintptr_t)(0x02000000u+offsetof(Group,adult));
    linked.alts[2]=0;
    memcpy(&live,&linked,sizeof live);memcpy(&original,&linked,sizeof original);
    gSegments[2]=(uintptr_t)&live;
    {
        unsigned draws=0;
        void *resolved=SEGMENTED_TO_VIRTUAL((++draws,0x02000000u));
        CHECK(draws==2 && resolved==&live,8);
    }
    handlers[SCENE_CMD_ID_ECHO_SETTINGS]=record;
    if(argc>1){
        s32 layer=SCENE_LAYER_CHILD_NIGHT;
        /* One past linked can alias live on targets with tighter alignment.
         * original is a distinct object outside both admitted spans. */
        if(argv[1][0]=='t')live.root[0].altHeaders.data=(void*)original.alts;
        if(argv[1][0]=='c')linked.alts[0]=live.root;
        if(argv[1][0]=='l')layer=-1;
        if(argv[1][0]=='p')linked.alts[0]=original.root;
        NativeScene_Run(0,live.root,&span,layer,handlers);return 2;
    }
    for(s32 layer=0;layer<4;layer++){
        calls=value=0;
        CHECK(!NativeScene_Run(0,live.root,&span,layer,handlers),1);
        CHECK(calls==1&&value==(layer==0?10:layer==1?20:30),2);
        CHECK(!memcmp(&live,&original,sizeof live)&&!memcmp(&linked,&original,sizeof linked),3);
    }
    /* A second visit in another layer must not observe a mutated END. */
    calls=value=0;CHECK(!NativeScene_Run(0,live.root,&span,0,handlers)&&calls==1&&value==10,4);
    return 0;
}
