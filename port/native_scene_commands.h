#ifndef RGDS_NATIVE_SCENE_COMMANDS_H
#define RGDS_NATIVE_SCENE_COMMANDS_H
#include "native_scene_bounds.h"
#include "scene.h"
#include "segmented_address.h"
#include "save.h"
#include "play_state.h"

/* A native scene/room is a DMA copy of a grouped linked asset.
 * Relocations can still refer to the original linked group. Both spans
 * are valid for command metadata; neither can be walked out of bounds. */
struct NativeSceneSpan { uintptr_t live,linked; u32 size; };
extern const void *PortRgds_MappedFileBase(uintptr_t start,u32 size);
/* Only the loaded scene and the active room own command roots. */
static inline struct NativeSceneSpan NativeScene_ResolveRoot(PlayState *play, SceneCmd *sceneCmd) {
    struct NativeSceneSpan span;
    const RomFile *file;
    if (sceneCmd && sceneCmd == play->sceneSegment && play->loadedScene) {
        file=&play->loadedScene->sceneFile;
    } else if (sceneCmd && sceneCmd == play->roomCtx.curRoom.segment &&
               play->roomList.romFiles && play->roomCtx.curRoom.num>=0 &&
               play->roomCtx.curRoom.num<play->roomList.count) {
        file=&play->roomList.romFiles[play->roomCtx.curRoom.num];
    } else {
        PortRgds_SceneFault("unknown scene command root",(uintptr_t)sceneCmd,play->sceneId);
    }
    span.live=(uintptr_t)sceneCmd;
    span.size=NativeScene_FileSize(file);
#ifdef PORT_RGDS_REPACKED_ASSETS
    span.linked=(uintptr_t)PortRgds_MappedFileBase(file->vromStart,span.size);
    if (!span.linked) PortRgds_SceneFault("scene file missing from native map",file->vromStart,span.size);
#else
    span.linked=0;
#endif
    return span;
}
static inline int NativeScene_Contains(const struct NativeSceneSpan *s,uintptr_t p,size_t n){
    return (s->live && p>=s->live && p-s->live<=s->size && n<=s->size-(p-s->live)) ||
           (s->linked && p>=s->linked && p-s->linked<=s->size && n<=s->size-(p-s->linked));
}
static inline void *NativeScene_CommandPointer(const struct NativeSceneSpan *s,uintptr_t ptr,size_t n){
    uintptr_t p;
    if(!ptr)PortRgds_SceneFault("null scene command reference",n,0);
    p=(uintptr_t)PortSegmentedToVirtual(ptr);
    if((p&7u)||!NativeScene_Contains(s,p,n))
        PortRgds_SceneFault("scene command reference bounds",ptr,n);
    return (void*)p;
}
static inline SceneCmd *NativeScene_Alternate(const struct NativeSceneSpan *s,const SceneCmd *cmd,s32 layer){
    SceneCmd *const *table;
    SceneCmd *next;
    if(layer==SCENE_LAYER_CHILD_DAY)return 0;
    if(layer<0||layer>SCENE_LAYER_CUTSCENE_FIRST+15)
        PortRgds_SceneFault("invalid scene layer",layer,0);
    table=NativeScene_CommandPointer(s,(uintptr_t)cmd->altHeaders.data,(size_t)layer*sizeof *table);
    next=table[layer-1];
    if(!next&&layer==SCENE_LAYER_ADULT_NIGHT)next=table[SCENE_LAYER_ADULT_DAY-1];
    return next?NativeScene_CommandPointer(s,(uintptr_t)next,sizeof *next):0;
}
/* Choosing an alternate header replaces the rest of the current list,
 * just as the donor's recursive call followed by END used to do, but
 * never writes into any command stream. */
static inline s32 NativeScene_Run(struct PlayState *play,SceneCmd *root,
                                  const struct NativeSceneSpan *s,s32 layer,
                                  SceneCmdHandlerFunc *handlers){
    SceneCmd *cmd=root,*visited[32];
    size_t left=(size_t)s->size/sizeof *cmd*2;
    unsigned used=1,i;
    visited[0]=root;
    while(left--){
        u32 code;
        SceneCmd *next;
        if(((uintptr_t)cmd&7u)||!NativeScene_Contains(s,(uintptr_t)cmd,sizeof *cmd))
            PortRgds_SceneFault("unterminated scene command list",(uintptr_t)cmd,s->size);
        code=cmd->base.code;
        if(code==SCENE_CMD_ID_END)return 0;
        if(code>=SCENE_CMD_ID_MAX)
            PortRgds_SceneFault("invalid scene command",code,(uintptr_t)cmd);
        if(code==SCENE_CMD_ID_ALTERNATE_HEADER_LIST){
            next=NativeScene_Alternate(s,cmd,layer);
            if(next){
                for(i=0;i<used;i++)if(visited[i]==next)
                    PortRgds_SceneFault("alternate scene header cycle",(uintptr_t)next,layer);
                if(used==sizeof visited/sizeof visited[0])
                    PortRgds_SceneFault("alternate scene header depth",used,layer);
                visited[used++]=next;
                cmd=next;
                continue;
            }
        }else{
            if(!handlers[code])PortRgds_SceneFault("missing scene command handler",code,0);
            handlers[code](play,cmd);
        }
        cmd++;
    }
    PortRgds_SceneFault("scene command budget exhausted",s->size,layer);
}
#endif
