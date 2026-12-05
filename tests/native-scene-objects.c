#include "play_state.h"
#include "scene.h"
#include "native_scene_bounds.h"
#include "segmented_address.h"
#include <string.h>

static PlayState play;
static u8 bank[256] __attribute__((aligned(16)));
static s16 ids[]={2,3};
RomFile gObjectTable[OBJECT_ID_MAX];
uintptr_t gSegments[NUM_SEGMENTS];
static unsigned killed,copied;
extern s32 Object_SpawnPersistent(ObjectContext*,s16);
extern BAD_RETURN(s32) Scene_CommandObjectList(PlayState*,SceneCmd*);
void PortRgds_SceneFault(const char *reason,uintptr_t a,uintptr_t b){
    (void)reason;(void)a;(void)b;
    __builtin_trap();
}
void Actor_KillAllWithMissingObject(PlayState* p,ActorContext* ctx){
    (void)p;(void)ctx;killed++;
}
s32 DmaMgr_RequestSync(void* dst,uintptr_t vrom,size_t size){
    (void)vrom;memset(dst,0x5a,size);copied++;return 0;
}
#define CHECK(c,n) do{if(!(c))return n;}while(0)
int main(int argc,char **argv){
    ObjectContext *ctx=&play.objectCtx;
    SceneCmd cmd=SCENE_CMD_OBJECT_LIST(2,ids);
    ctx->spaceStart=ctx->slots[0].segment=bank;ctx->spaceEnd=bank+sizeof bank;
    gObjectTable[1]=(RomFile){0x100,0x120};
    gObjectTable[2]=(RomFile){0x200,0x221};
    gObjectTable[3]=(RomFile){0x300,0x330};
    CHECK(Object_SpawnPersistent(ctx,1)==0&&copied==1&&ctx->numPersistentEntries==1,1);
    if(argc>1){
        if(argv[1][0]=='c')cmd.objectList.length=19;
        if(argv[1][0]=='i')ids[0]=OBJECT_ID_MAX;
        if(argv[1][0]=='s')ctx->spaceEnd=bank+64;
        Scene_CommandObjectList(&play,&cmd);
        return 2;
    }
    Scene_CommandObjectList(&play,&cmd);
    CHECK(ctx->numEntries==3&&ctx->slots[1].id==-2&&ctx->slots[2].id==-3,3);
    CHECK(ctx->slots[1].segment==bank+32&&ctx->slots[2].segment==bank+80,4);
    ctx->slots[1].id=2;ctx->slots[2].id=3;
    cmd.objectList.length=1;Scene_CommandObjectList(&play,&cmd);
    CHECK(ctx->numEntries==2&&ctx->slots[2].id==OBJECT_INVALID&&killed==1,5);
    cmd.objectList.length=0;cmd.objectList.data=0;
    Scene_CommandObjectList(&play,&cmd);
    CHECK(ctx->numEntries==1&&ctx->slots[1].id==OBJECT_INVALID&&killed==2,6);
    CHECK(Object_IsLoaded(ctx,0)&&!Object_IsLoaded(ctx,-1)&&!Object_IsLoaded(ctx,1),7);
    cmd.objectList.data=ids;cmd.objectList.length=2;Scene_CommandObjectList(&play,&cmd);
    CHECK(ctx->numEntries==3&&ctx->slots[2].segment==bank+80,8);
    /* 47 raw bytes fit an exactly 48-byte remaining aligned slot. */
    gObjectTable[3].vromEnd=0x32f;
    ctx->spaceEnd=bank+128;
    Scene_CommandObjectList(&play,&cmd);
    CHECK(ctx->numEntries==3&&ctx->slots[2].segment==bank+80,9);
    CHECK(NativeObject_End(ctx,(uintptr_t)ctx->slots[2].segment,3)==(uintptr_t)(bank+128),10);
    return 0;
}
