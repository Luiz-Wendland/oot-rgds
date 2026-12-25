/* The freestanding game ABI owns scene command dispatch and object bank
 * admission. The donor keeps the original definitions as weak fallbacks
 * (native_scene_bind.h); this module supplies the strong native ones. */
#include "play_state.h"
#include "scene.h"
#include "native_scene_bounds.h"
#include "native_scene_commands.h"
#include "avoid_ub.h"
#include "native_cutscene.h"
#include "array_count.h"
#include "versions.h"

extern SceneCmdHandlerFunc sSceneCmdHandlers[SCENE_CMD_ID_MAX];

s32 Object_SpawnPersistent(ObjectContext* objectCtx, s16 objectId) {
    u32 size;
    /* Validate the id and the rounded span before the slot is committed
     * and before any DMA touches the bank. */
    NativeObject_CheckSlot(objectCtx, objectCtx->numEntries, objectId);
    objectCtx->slots[objectCtx->numEntries].id = objectId;
    size = gObjectTable[objectId].vromEnd - gObjectTable[objectId].vromStart;
    if (DMA_REQUEST_SYNC(objectCtx->slots[objectCtx->numEntries].segment, gObjectTable[objectId].vromStart, size,
                         "../z_scene.c", 145) != 0)
        PortRgds_SceneFault("persistent object DMA", objectId, size);
    if (objectCtx->numEntries < (ARRAY_COUNT(objectCtx->slots) - 1)) {
        objectCtx->slots[objectCtx->numEntries + 1].segment =
            (void*)ALIGN16((uintptr_t)objectCtx->slots[objectCtx->numEntries].segment + size);
    }
    objectCtx->numEntries++;
    objectCtx->numPersistentEntries = objectCtx->numEntries;
    return objectCtx->numEntries - 1;
}

void Object_InitContext(PlayState* play, ObjectContext* objectCtx) {
    u32 spaceSize;
    s32 i;

    if (play->sceneId == SCENE_GANON_BOSS) {
        spaceSize = gSaveContext.sceneLayer != 4 ? 1150 * 1024 : 1000 * 1024;
    } else if (play->sceneId == SCENE_SPIRIT_TEMPLE_BOSS || play->sceneId == SCENE_CHAMBER_OF_THE_SAGES ||
               play->sceneId == SCENE_GANONDORF_BOSS) {
        spaceSize = 1050 * 1024;
    } else {
        spaceSize = 1000 * 1024;
    }
#if OOT_PAL_N64
    /* PAL N64 gives 4 KiB back to the Zelda arena ("Hyrule Field Glitch"). */
    spaceSize -= 4 * 1024;
#endif

    objectCtx->numEntries = objectCtx->numPersistentEntries = 0;
    objectCtx->mainKeepSlot = objectCtx->subKeepSlot = 0;
    for (i = 0; i < ARRAY_COUNT(objectCtx->slots); i++) {
        objectCtx->slots[i].id = OBJECT_INVALID;
    }
    objectCtx->spaceStart = objectCtx->slots[0].segment =
        GAME_STATE_ALLOC(&play->state, spaceSize, "../z_scene.c", 219);
    if (!objectCtx->spaceStart) {
        PortRgds_SceneFault("object bank allocation", spaceSize, 0);
    }
    objectCtx->spaceEnd = (void*)((uintptr_t)objectCtx->spaceStart + spaceSize);
    objectCtx->mainKeepSlot = Object_SpawnPersistent(objectCtx, OBJECT_GAMEPLAY_KEEP);
    gSegments[4] = OS_K0_TO_PHYSICAL(objectCtx->slots[objectCtx->mainKeepSlot].segment);
}

void Object_UpdateEntries(ObjectContext* objectCtx) {
    s32 i;
    ObjectEntry* entry = &objectCtx->slots[0];
    RomFile* objectFile;
    u32 size;

    for (i = 0; i < objectCtx->numEntries; i++) {
        if (entry->id < 0) {
            if (entry->dmaRequest.vromAddr == 0) {
                osCreateMesgQueue(&entry->loadQueue, &entry->loadMsg, 1);
                NativeObject_CheckSlot(objectCtx, i, -entry->id);
                objectFile = &gObjectTable[-entry->id];
                size = objectFile->vromEnd - objectFile->vromStart;
                /* Native DMA copies synchronously and posts to the fresh
                 * queue; a rejected request must not look loaded. */
                if (DMA_REQUEST_ASYNC(&entry->dmaRequest, entry->segment, objectFile->vromStart, size, 0,
                                      &entry->loadQueue, NULL, "../z_scene.c", 266) != 0)
                    PortRgds_SceneFault("room object DMA", i, -entry->id);
            } else if (osRecvMesg(&entry->loadQueue, NULL, OS_MESG_NOBLOCK) == 0) {
                entry->id = -entry->id;
            }
        }
        entry++;
    }
}

s32 Object_IsLoaded(ObjectContext* objectCtx, s32 slot) {
    /* A pending or out-of-range slot is never loaded; never index the bank
     * with an unvalidated slot. */
    if (slot < 0 || slot >= objectCtx->numEntries || slot >= ARRAY_COUNT(objectCtx->slots)) {
        return false;
    }
    return objectCtx->slots[slot].id > 0;
}

void func_800981B8(ObjectContext* objectCtx) {
    s32 i;
    s32 id;
    u32 size;

    for (i = 0; i < objectCtx->numEntries; i++) {
        id = objectCtx->slots[i].id;
        /* Pending room objects are owned by Object_UpdateEntries. */
        if (id <= 0) {
            continue;
        }
        NativeObject_CheckSlot(objectCtx, i, id);
        size = gObjectTable[id].vromEnd - gObjectTable[id].vromStart;
        DMA_REQUEST_SYNC(objectCtx->slots[i].segment, gObjectTable[id].vromStart, size, "../z_scene.c", 342);
    }
}

void* func_800982FC(ObjectContext* objectCtx, s32 slot, s16 objectId) {
    ObjectEntry *entry;
    uintptr_t end;
    if ((unsigned)slot >= ARRAY_COUNT(objectCtx->slots))
        PortRgds_SceneFault("object slot", slot, objectId);
    entry=&objectCtx->slots[slot];
    end=NativeObject_End(objectCtx,(uintptr_t)entry->segment,objectId);
    entry->id=-objectId;
    entry->dmaRequest.vromAddr=0;
    return (void*)end;
}

s32 Scene_ExecuteCommands(PlayState* play, SceneCmd* sceneCmd) {
    struct NativeSceneSpan span = NativeScene_ResolveRoot(play, sceneCmd);
    return NativeScene_Run(play, sceneCmd, &span, gSaveContext.sceneLayer, sSceneCmdHandlers);
}

BAD_RETURN(s32) Scene_CommandObjectList(PlayState* play, SceneCmd* cmd) {
    ObjectContext *ctx=&play->objectCtx;
    const s16 *ids=SEGMENTED_TO_VIRTUAL(cmd->objectList.data);
    unsigned count=cmd->objectList.length, keep=ctx->numPersistentEntries, i, n=0;
    NativeObject_CheckList(ctx,ids,count);
    /* Only the common prefix keeps its addresses. Drop the suffix before
     * recycling its slots so stale actors cannot observe the new objects. */
    while (n<count && keep<ctx->numEntries && ctx->slots[keep].id==ids[n]) {
        ++keep;
        ++n;
    }
    if (keep<ctx->numEntries) {
        for (i=keep;i<ctx->numEntries;++i) ctx->slots[i].id=OBJECT_INVALID;
        ctx->numEntries=keep;
        Actor_KillAllWithMissingObject(play,&play->actorCtx);
    }
    for (;n<count;++n,++keep) {
        void *end=func_800982FC(ctx,keep,ids[n]);
        if (keep+1<ARRAY_COUNT(ctx->slots)) ctx->slots[keep+1].segment=end;
    }
    ctx->numEntries=keep;
}

BAD_RETURN(s32) Scene_CommandCutsceneData(PlayState* play, SceneCmd* cmd) {
    play->csCtx.script = SEGMENTED_TO_VIRTUAL(cmd->cutsceneData.data);
    /* Scene cutscene data is DMA'd big-endian-packed and byte-order-reversed
     * versus the C structs; normalize once per scene load. The single-slot
     * guard lives in Cutscene_InitContext, so an alternate-header re-run does
     * not double-swap, but a scene reload does. */
    Cutscene_NormalizeSceneScript(play->csCtx.script);
}
