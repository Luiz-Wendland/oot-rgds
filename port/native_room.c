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

#include "save.h"
#include "segmented_address.h"
#include "regs.h"
#include "ultra64/gs2dex.h"

/* Each page grows from an opposite end. Reserve the largest simultaneous
 * pair, counting a self-transition once and exterior endpoints as empty. */
u32 Room_SetupFirstRoom(PlayState *play, RoomContext *ctx) {
    u32 sizes[128], bytes=0, count=play->roomList.count, i;
    s32 remaining, first, flag=gSaveContext.respawnFlag;
    if (!play->roomList.romFiles || !count || count>128 ||
        (play->transitionActors.count && !play->transitionActors.list))
        PortRgds_SceneFault("invalid room inventory",count,play->transitionActors.count);
    for (i=0; i<count; ++i) {
        sizes[i]=NativeRoom_RoundedSize(play->roomList.romFiles+i);
        if (sizes[i]>bytes) bytes=sizes[i];
    }
    for (i=0; i<play->transitionActors.count; ++i) {
        TransitionActorEntry *door=play->transitionActors.list+i;
        s32 a=door->sides[0].room, b=door->sides[1].room;
        if (a>=(s32)count || b>=(s32)count)
            PortRgds_SceneFault("transition room index",a,b);
        if (a>=0 && b>=0 && a!=b && sizes[a]+sizes[b]>bytes) bytes=sizes[a]+sizes[b];
    }
    remaining=THA_GetRemaining(&play->state.tha);
    if (remaining<0 || bytes>(u32)remaining) PortRgds_SceneFault("room bank allocation",bytes,remaining);
    ctx->bufPtrs[0]=GAME_STATE_ALLOC(&play->state,bytes,__FILE__,__LINE__);
    if (!ctx->bufPtrs[0] || ((uintptr_t)ctx->bufPtrs[0]&15))
        PortRgds_SceneFault("invalid room bank base",(uintptr_t)ctx->bufPtrs[0],bytes);
    ctx->bufPtrs[1]=(u8*)ctx->bufPtrs[0]+bytes;
    ctx->activeBufPage=ctx->status=0;
    first=flag>0 ? gSaveContext.respawn[flag-1].roomIndex : play->spawnList[play->spawn].room;
    if (!Room_RequestNewRoom(play,ctx,first)) PortRgds_SceneFault("first room rejected",first,count);
    return bytes;
}

extern int PortJpeg_DecodeRoomImageInPlace(void *);
s32 Room_DecodeJpeg(void *data) {
    return PortJpeg_DecodeRoomImageInPlace(data)<0 ? -1 : 0;
}

void Room_DrawBackground2D(Gfx **out, void *texture, void *palette, u16 w, u16 h,
                           u8 fmt, u8 size, u16 mode, u16 colors, f32 x, f32 y) {
    Gfx *p=*out;
    uObjBg *record=(uObjBg*)(p+1);
    if (Room_DecodeJpeg(SEGMENTED_TO_VIRTUAL(texture))<0) return;
    gSPBranchList(p,(Gfx*)(record+1));
    p=(Gfx*)(record+1);
    record->b.imageX=record->b.imageY=0;
    record->b.imageW=record->b.frameW=w*4;
    record->b.imageH=record->b.frameH=h*4;
    record->b.frameX=x*4;
    record->b.frameY=y*4;
    record->b.imagePtr=RGDS_DYNAMIC_ADDRESS(texture);
    record->b.imageLoad=G_BGLT_LOADTILE;
    record->b.imageFmt=fmt;
    record->b.imageSiz=size;
    record->b.imagePal=record->b.imageFlip=0;
    if (fmt==G_IM_FMT_CI) { gDPLoadTLUT(p++,colors,256,palette); }
    else { gDPPipeSync(p++); }
    if (fmt==G_IM_FMT_RGBA && !R_ROOM_BG2D_FORCE_SCALEBG) {
        guS2DInitBg(record);
        gDPSetOtherMode(p++,mode|G_TL_TILE|G_TD_CLAMP|G_TP_NONE|G_CYC_COPY|G_PM_NPRIMITIVE,
                        G_AC_THRESHOLD|G_ZS_PIXEL|G_RM_NOOP|G_RM_NOOP2);
        gSPBgRectCopy(p++,record);
    } else {
        record->s.scaleW=record->s.scaleH=1024;
        record->s.imageYorig=0;
        gDPSetOtherMode(p++,mode|G_AD_DISABLE|G_CD_DISABLE|G_CK_NONE|G_TC_FILT|G_TF_POINT|G_TL_TILE|
                        G_TD_CLAMP|G_TP_NONE|G_CYC_1CYCLE|G_PM_NPRIMITIVE,
                        G_AC_THRESHOLD|G_ZS_PIXEL|AA_EN|CVG_DST_CLAMP|ZMODE_OPA|CVG_X_ALPHA|ALPHA_CVG_SEL|
                        GBL_c1(G_BL_CLR_IN,G_BL_A_IN,G_BL_CLR_BL,G_BL_1MA)|
                        GBL_c2(G_BL_CLR_IN,G_BL_A_IN,G_BL_CLR_BL,G_BL_1MA));
        gDPSetCombineLERP(p++,0,0,0,TEXEL0,0,0,0,1,0,0,0,TEXEL0,0,0,0,1);
        gSPObjRenderMode(p++,G_OBJRM_ANTIALIAS|G_OBJRM_BILERP);
        gSPBgRect1Cyc(p++,record);
    }
    gDPPipeSync(p++);
    *out=p;
}
