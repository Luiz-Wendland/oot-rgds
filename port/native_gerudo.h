#ifndef RGDS_GERUDO_H
#define RGDS_GERUDO_H
#include "play_state.h"
#include "animation.h"
#include "gfx.h"
#include "rgds_settings.h"
#include "assets/objects/object_geldb/object_geldb.h"

extern s32 EnGe3_OverrideLimbDraw(PlayState *, s32, Gfx **, Vec3f *, Vec3s *, void *);
/* Preserve pose and visibility from the NTSC callback. Hidden accessories
 * must not change the material seen by the following limb. */
static s32 rgds_gerudo_limb(PlayState *play, s32 limb, Gfx **dl, Vec3f *pos, Vec3s *rot, void *actor) {
    s32 result = EnGe3_OverrideLimbDraw(play, limb, dl, pos, rot, actor);
    if (limb == GERUDO_RED_LIMB_NECK || limb == GERUDO_RED_LIMB_VEIL ||
        limb == GERUDO_RED_LIMB_R_SWORD || limb == GERUDO_RED_LIMB_L_SWORD ||
        !PortRgds_FixGerudoClothesEnabled()) return result;
    OPEN_DISPS(play->state.gfxCtx, "native_gerudo.h", __LINE__);
    gDPPipeSync(POLY_OPA_DISP++);
    if (limb == GERUDO_RED_LIMB_HEAD) {
        gDPSetEnvColor(POLY_OPA_DISP++, 80, 60, 10, 255);
    } else {
        gDPSetEnvColor(POLY_OPA_DISP++, 140, 0, 0, 255);
    }
    CLOSE_DISPS(play->state.gfxCtx, "native_gerudo.h", __LINE__);
    return result;
}
static inline void rgds_draw_gerudo(PlayState *play, void **skeleton, Vec3s *joints, s32 count,
                                    OverrideLimbDrawOpa before, PostLimbDrawOpa after, void *actor) {
    if (before == EnGe3_OverrideLimbDraw) before = rgds_gerudo_limb;
    SkelAnime_DrawFlexOpa(play, skeleton, joints, count, before, after, actor);
}
#define SkelAnime_DrawFlexOpa rgds_draw_gerudo
#endif
