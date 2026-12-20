/* The freestanding game ABI owns room admission and publication. */
#include "play_state.h"
#include "room.h"
#include "native_scene_bounds.h"

s32 Room_RequestNewRoom(PlayState* play, RoomContext* roomCtx, s32 roomNum) {
    const RomFile *file;
    u32 size, liveSize=0;
    uintptr_t address;
    if (roomCtx->status || roomNum<0 || roomNum>=play->roomList.count ||
        roomNum>127 || roomNum==roomCtx->curRoom.num) return false;
    if (!play->roomList.romFiles) PortRgds_SceneFault("missing room files",roomNum,0);
    file=&play->roomList.romFiles[roomNum];
    size=NativeScene_FileSize(file);
    if (roomCtx->curRoom.segment) {
        if (roomCtx->curRoom.num<0 || roomCtx->curRoom.num>=play->roomList.count)
            PortRgds_SceneFault("invalid live room index",roomCtx->curRoom.num,roomNum);
        liveSize=NativeScene_FileSize(&play->roomList.romFiles[roomCtx->curRoom.num]);
    }
    address=NativeRoom_Address((uintptr_t)roomCtx->bufPtrs[0],(uintptr_t)roomCtx->bufPtrs[1],
        roomCtx->activeBufPage,size,(uintptr_t)roomCtx->curRoom.segment,liveSize);
    if (!address) PortRgds_SceneFault("room bank overlap or bounds",roomNum,size);
    osCreateMesgQueue(&roomCtx->loadQueue,&roomCtx->loadMsg,1);
    if (DMA_REQUEST_ASYNC(&roomCtx->dmaRequest,(void*)address,file->vromStart,size,0,
                         &roomCtx->loadQueue,NULL,"../z_room.c",1036)!=0)
        PortRgds_SceneFault("room DMA admission",roomNum,size);
    /* Native DMA copies synchronously and posts to the fresh queue.
     * Only publish the new room state after successful admission. */
    roomCtx->prevRoom=roomCtx->curRoom;
    roomCtx->curRoom.num=roomNum;
    roomCtx->curRoom.segment=NULL;
    roomCtx->roomRequestAddr=(void*)address;
    roomCtx->status=1;
    roomCtx->activeBufPage^=1;
    return true;
}
