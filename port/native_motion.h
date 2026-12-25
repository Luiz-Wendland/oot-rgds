#ifndef RGDS_NATIVE_MOTION_H
#define RGDS_NATIVE_MOTION_H
#include "rgds_settings.h"
#if defined(RGDS_PUSH_SPEED)
#include "z_math.h"
/* The block already added half a unit. Preserve its endpoint and collision
 * logic and change only acceleration and terminal speed at the clamp. */
static inline float rgds_block_limit(float speed, float limit) {
    if (PortRgds_FastBlockPushEnabled()) {
        speed += 0.5f;
        limit *= 2.0f;
    }
    return speed > limit ? limit : speed;
}
#undef CLAMP_MAX
#define CLAMP_MAX(x,m) rgds_block_limit((x),(m))
#elif defined(RGDS_SCARECROW)
#include "ocarina.h"
#include "play_state.h"
#include "save.h"
/* Match only the current free-play mode, leaving the message state intact.
 * Range, event and switch gates stay with the actor. */
static inline int rgds_summon_mode(const PlayState *state) {
    if (state->msgCtx.ocarinaMode != OCARINA_MODE_0B && PortRgds_InstantScarecrowEnabled() &&
        gSaveContext.save.info.scarecrowSpawnSongSet && state->msgCtx.msgMode == MSGMODE_OCARINA_PLAYING &&
        state->msgCtx.ocarinaAction == OCARINA_ACTION_FREE_PLAY)
        return state->msgCtx.ocarinaMode;
    return OCARINA_MODE_0B;
}
#define OCARINA_MODE_0B rgds_summon_mode(play)
#else
#error Missing motion consumer
#endif
#endif
