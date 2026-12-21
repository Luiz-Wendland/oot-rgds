#ifndef RGDS_NATIVE_SCENE_BIND_H
#define RGDS_NATIVE_SCENE_BIND_H
/* Keep calls from the original scene loader interposable, including
 * calls between functions defined in the same translation unit. The
 * port translation unit supplies the strong replacements; the native
 * interpreter owns alternate-header dispatch, so the donor table remains
 * intact and its alternate handler is never called. */
#pragma weak Object_SpawnPersistent
#pragma weak Object_InitContext
#pragma weak Object_UpdateEntries
#pragma weak Object_IsLoaded
#pragma weak func_800981B8
#pragma weak func_800982FC
#pragma weak Scene_ExecuteCommands
#pragma weak Scene_CommandObjectList
#pragma weak Scene_CommandCutsceneData
#endif