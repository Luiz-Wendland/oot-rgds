#include "play_state.h"
#include "scene.h"
#include "player.h"
#include "save.h"
#include "native_scene_bounds.h"
#include <string.h>
#include "regs.h"
#include "ultra64/gs2dex.h"

static RegEditor registers;
RegEditor *gRegEditor=&registers;
static Gfx commands[32];
static int decode_result, copies;
int PortJpeg_DecodeRoomImageInPlace(void *data) {
    if (data != (void*)0x20001000) __builtin_trap();
    return decode_result;
}
void guS2DInitBg(uObjBg *record) { (void)record; ++copies; }
extern void Room_DrawBackground2D(Gfx**,void*,void*,u16,u16,u8,u8,u16,u16,f32,f32);

static PlayState play;
static Spawn spawn;
static TransitionActorEntry door;
static RomFile rooms[2]={{0x100,0x121},{0x200,0x231}};
static u8 bank[128] __attribute__((aligned(16)));
SaveContext gSaveContext;
uintptr_t gSegments[NUM_SEGMENTS];
static unsigned loads,scene_calls;
static int reject_dma;
extern void exit(int) __attribute__((noreturn));
static size_t allocated;
void PortRgds_SceneFault(const char *reason,uintptr_t a,uintptr_t b){
    if(reject_dma) {
        RoomContext *ctx=&play.roomCtx;
        exit(a==1 && b==49 && ctx->status==0 && ctx->activeBufPage==1 &&
             ctx->curRoom.num==0 && ctx->curRoom.segment==bank && loads==1 ? 0 : 12);
    }
    (void)reason;(void)a;(void)b;__builtin_trap();
}
s32 THA_GetRemaining(TwoHeadArena* tha){(void)tha;return sizeof bank;}
void* THA_AllocTailAlign16(TwoHeadArena* tha,size_t n){
    (void)tha;allocated=n;return n<=sizeof bank?bank:NULL;
}
void osCreateMesgQueue(OSMesgQueue* q,OSMesg* msg,s32 count){
    q->msg=msg;q->msgCount=count;q->validCount=0;
}
s32 osRecvMesg(OSMesgQueue* q,OSMesg* msg,s32 flags){
    (void)msg;(void)flags;
    if(!q->validCount)return -1;
    q->validCount--;return 0;
}
s32 DmaMgr_RequestAsync(DmaRequest* req,void* ram,uintptr_t vrom,size_t size,u32 unk,OSMesgQueue* q,OSMesg msg){
    (void)unk;(void)msg;
    if(q->validCount || reject_dma)return -1;
    req->vromAddr=vrom;req->dramAddr=ram;req->size=size;
    memset(ram,vrom==0x100?0x11:0x22,size);
    q->validCount++;loads++;return 0;
}
s32 Scene_ExecuteCommands(PlayState* p,SceneCmd* cmds){(void)p;(void)cmds;scene_calls++;return 0;}
void Player_SetBootData(PlayState* p,Player* player){(void)p;(void)player;}
void Actor_SpawnTransitionActors(PlayState* p,ActorContext* ctx){(void)p;(void)ctx;}
#define CHECK(c,n) do{if(!(c))return n;}while(0)
int main(int argc,char **argv){
    RoomContext *ctx=&play.roomCtx;
    Gfx *cursor=commands;
    uObjBg *bg=(uObjBg*)(commands+1);
    decode_result=-1;
    Room_DrawBackground2D(&cursor,(void*)0x20001000,NULL,320,240,G_IM_FMT_RGBA,2,0,0,1,2);
    CHECK(cursor==commands && copies==0 && commands[0].words.w0==0,20);
    decode_result=1;
    Room_DrawBackground2D(&cursor,(void*)0x20001000,NULL,320,240,G_IM_FMT_RGBA,2,0,0,1,2);
    CHECK(cursor>commands && copies==1 && bg->b.imagePtr==0x20001000,21);
    CHECK(bg->b.frameW==1280 && bg->b.frameH==960 && bg->b.frameX==4 && bg->b.frameY==8,22);
    cursor=commands;
    R_ROOM_BG2D_FORCE_SCALEBG=1;
    Room_DrawBackground2D(&cursor,(void*)0x20001000,NULL,320,240,G_IM_FMT_RGBA,2,0,0,0,0);
    CHECK(cursor>commands && copies==1 && bg->s.scaleW==1024 && bg->s.scaleH==1024,23);
    play.roomList.count=2;play.roomList.romFiles=rooms;
    play.spawnList=&spawn;play.transitionActors.count=1;play.transitionActors.list=&door;
    door.sides[0].room=0;door.sides[1].room=1;
    Room_Init(&play,&ctx->curRoom);
    if(argc>1 && argv[1][0]=='i')door.sides[1].room=2;
    CHECK(Room_SetupFirstRoom(&play,ctx)==112&&allocated==112,1);
    CHECK(ctx->status==1&&ctx->activeBufPage==1&&ctx->curRoom.num==0&&loads==1,2);
    CHECK(!Room_RequestNewRoom(&play,ctx,1),3);
    CHECK(Room_ProcessRoomRequest(&play,ctx)&&ctx->curRoom.segment==bank&&scene_calls==1,4);
    CHECK(!Room_RequestNewRoom(&play,ctx,-1)&&!Room_RequestNewRoom(&play,ctx,2)&&!Room_RequestNewRoom(&play,ctx,0),5);
    if(argc>1 && argv[1][0]=='o')ctx->bufPtrs[1]=bank+80;
    if(argc>1 && argv[1][0]=='d'){
        reject_dma=1;
        Room_RequestNewRoom(&play,ctx,1);
        return 11;
    }
    CHECK(Room_RequestNewRoom(&play,ctx,1)&&ctx->roomRequestAddr==bank+48,6);
    CHECK(ctx->prevRoom.segment==bank&&bank[32]==0x11&&bank[48]==0x22&&bank[96]==0x22,7);
    CHECK(Room_ProcessRoomRequest(&play,ctx)&&ctx->curRoom.segment==bank+48&&gSegments[3]==(uintptr_t)(bank+48),8);
    CHECK(Room_RequestNewRoom(&play,ctx,0)&&ctx->roomRequestAddr==bank,9);
    CHECK(Room_ProcessRoomRequest(&play,ctx)&&loads==3&&scene_calls==3&&bank[48]==0x22,10);
    return 0;
}
