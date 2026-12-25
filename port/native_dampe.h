#ifndef RGDS_NATIVE_DAMPE_H
#define RGDS_NATIVE_DAMPE_H
#include "play_state.h"
#include "save.h"
#include "z_en_item00.h"
#include "rgds_settings.h"

/* A distinct update callback tags the live prize. Actor_Kill clears it;
 * there is no process-global actor pointer to survive a scene change. */
void rgds_dampe_update(Actor *actor, PlayState *play);
#ifdef RGDS_DAMPE_DROP
static inline int rgds_dampe_pending(PlayState *play) {
    Actor *a;
    if (GET_ITEMGETINF(ITEMGETINF_1C)) return 1;
    for (a=play->actorCtx.actorLists[ACTORCAT_MISC].head; a; a=a->next)
        if (a->id==ACTOR_EN_ITEM00 && a->update==rgds_dampe_update) return 1;
    return 0;
}
static inline void rgds_dampe_reserve(void) {
    if (!PortRgds_FixGravediggingTourEnabled()) SET_ITEMGETINF(ITEMGETINF_1C);
}
static inline void rgds_dampe_drop(PlayState *play, Vec3f *pos, s16 params, s32 *reward, u8 *valid) {
    EnItem00 *prize;
    if (*reward!=4 || GET_ITEMGETINF(ITEMGETINF_1C)) {
        Item_DropCollectible(play,pos,params);
        return;
    }
    prize=Item_DropCollectible(play,pos,params);
    if (prize && prize->actor.update) prize->actor.update=rgds_dampe_update;
    else { *reward=-1; *valid=0; }
}
/* EnTk_Dig only checks and sets 1C. Only the legacy path commits
 * before spawning the prize. */
#undef GET_ITEMGETINF
#undef SET_ITEMGETINF
#define GET_ITEMGETINF(f) ((void)sizeof(char[(f)==ITEMGETINF_1C?1:-1]),rgds_dampe_pending(play))
#define SET_ITEMGETINF(f) ((void)sizeof(char[(f)==ITEMGETINF_1C?1:-1]),rgds_dampe_reserve())
#define Item_DropCollectible(p,v,id) rgds_dampe_drop((p),(v),(id),&this->currentReward,&this->validDigHere)
#else
static inline void rgds_dampe_collect(PlayState *play,EnItem00 *item,s32 flag) {
    if (item->actor.update==rgds_dampe_update && item->actor.params==ITEM00_HEART_PIECE &&
        play->sceneId==SCENE_GRAVEYARD) SET_ITEMGETINF(ITEMGETINF_1C);
    Flags_SetCollectible(play,flag);
}
#define Flags_SetCollectible(p,f) rgds_dampe_collect((p),this,(f))
#endif
#endif
