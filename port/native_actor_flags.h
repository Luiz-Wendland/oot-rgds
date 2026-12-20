#ifndef RGDS_NATIVE_ACTOR_FLAGS_H
#define RGDS_NATIVE_ACTOR_FLAGS_H
#include "save.h"
#include "inventory.h"
#include "rgds_settings.h"
#include "rgds_fix_rules.h"

/* Retain raw bitmask reads for every unrelated flag. Neither query writes
 * to the save or changes how a reward is recorded by the engine. */
#if defined(RGDS_ZORA_HINT)
static inline int rgds_zora_event(int flag) {
    int bits = GET_EVENTCHKINF(flag);
    if (!bits && flag == EVENTCHKINF_GAVE_LETTER_TO_KING_ZORA &&
        PortRgds_FixZoraHintEnabled() && GET_EVENTCHKINF(EVENTCHKINF_31))
        return EVENTCHKINF_MASK(flag);
    return bits;
}
#undef GET_EVENTCHKINF
#define GET_EVENTCHKINF(flag) rgds_zora_event(flag)
#elif defined(RGDS_FOREST_STAGE)
static inline int rgds_stage_claimed(int flag) {
    int bits = GET_ITEMGETINF(flag);
    if (flag != ITEMGETINF_FOREST_STAGE_NUT_UPGRADE) return bits;
    return !rgds_fix_nut_reward_allowed(PortRgds_FixDekuNutUpgradeEnabled(), bits,
        INV_CONTENT(ITEM_DEKU_NUT) == ITEM_DEKU_NUT,
        GET_INFTABLE(INFTABLE_HAS_DEKU_NUT_UPGRADE), CUR_UPG_VALUE(UPG_DEKU_NUTS));
}
#undef GET_ITEMGETINF
#define GET_ITEMGETINF(flag) rgds_stage_claimed(flag)
#else
#error Missing actor selection
#endif
#endif
