#ifndef RGDS_NATIVE_CUTSCENE_H
#define RGDS_NATIVE_CUTSCENE_H
#include "cutscene.h"
#include "play_state.h"
extern void *gCsSceneNormalized;
void Cutscene_NormalizePackedFields(void *script);
void Cutscene_NormalizeSceneScript(void *script);
void Cutscene_NormalizePackedFieldsOnce(void *script);
s32 Cutscene_TrySkipScripted(PlayState *, CutsceneContext *, u8 *, u8 *, s32, s32);
s32 Cutscene_TrySkipOnepoint(PlayState *, CutsceneContext *);
s32 Cutscene_DestinationStartEligible(PlayState *, CutsceneContext *, CsCmdDestination *);
#endif
