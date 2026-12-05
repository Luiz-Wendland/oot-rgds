#ifndef RGDS_NATIVE_SCENE_BOUNDS_H
#define RGDS_NATIVE_SCENE_BOUNDS_H
#include "object.h"

/* Always active in retail NDEBUG builds. The plan guarantees VROM
 * offsets below 0x10000000; use subtraction before narrowing. */
extern void PortRgds_SceneFault(const char*,uintptr_t,uintptr_t) __attribute__((noreturn));
static inline u32 NativeScene_FileSize(const RomFile *file){
    if(!file||file->vromStart>=file->vromEnd||file->vromEnd>0x10000000u)
        PortRgds_SceneFault("invalid scene/object VROM",file?file->vromStart:0,file?file->vromEnd:0);
    return (u32)(file->vromEnd-file->vromStart);
}
static inline uintptr_t NativeObject_End(const ObjectContext *ctx,uintptr_t begin,s32 id){
    uintptr_t lo=(uintptr_t)ctx->spaceStart,hi=(uintptr_t)ctx->spaceEnd;
    u32 size,rounded;
    if(id<=OBJECT_INVALID||id>=OBJECT_ID_MAX)
        PortRgds_SceneFault("object id",id,OBJECT_ID_MAX);
    size=NativeScene_FileSize(&gObjectTable[id]);
    if(!lo||hi<lo||begin<lo||begin>hi||(begin&15u)||size>hi-begin)
        PortRgds_SceneFault("object bank overflow",id,size);
    /* Check the actual rounded span, not size + worst-case padding:
     * a 47-byte object legitimately fits exactly 48 bytes. */
    rounded=(size+15u)&~15u;
    if(rounded>hi-begin)PortRgds_SceneFault("object bank alignment",id,size);
    return begin+rounded;
}
static inline void NativeObject_CheckSlot(const ObjectContext *ctx,s32 slot,s32 id){
    if(slot<0||slot>=19)PortRgds_SceneFault("object slot",slot,19);
    (void)NativeObject_End(ctx,(uintptr_t)ctx->slots[slot].segment,id);
}
static inline void NativeObject_CheckList(const ObjectContext *ctx,const s16 *ids,unsigned count){
    uintptr_t cursor;
    unsigned i,p=ctx->numPersistentEntries;
    if(p>19||ctx->numEntries>19||p>ctx->numEntries||count>19-p||(!ids&&count))
        PortRgds_SceneFault("object list capacity",p,count);
    if(!count)return;
    cursor=(uintptr_t)ctx->slots[p].segment;
    for(i=0;i<count;i++)cursor=NativeObject_End(ctx,cursor,ids[i]);
}
/* Page 0 starts at the bottom, page 1 ends at the top of the shared
 * bank. Reserve rounded sizes independently for both live rooms. */
static inline u32 NativeRoom_RoundedSize(const RomFile *file){
    return (NativeScene_FileSize(file)+15u)&~15u;
}
static inline uintptr_t NativeRoom_Address(uintptr_t lo,uintptr_t hi,unsigned page,u32 size,
                                           uintptr_t live,u32 liveSize){
    uintptr_t rounded=((uintptr_t)size+15u)&~(uintptr_t)15u,addr;
    if(!lo||hi<lo||(lo&15u)||(hi&15u)||page>1||!size||rounded>hi-lo)return 0;
    addr=page?hi-rounded:lo;
    if(live){
        if(!liveSize||live<lo||live>hi||liveSize>hi-live)return 0;
        if(addr<live+liveSize&&live<addr+size)return 0;
    }else if(liveSize)return 0;
    return addr;
}
#endif
