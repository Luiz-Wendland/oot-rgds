#ifndef RGDS_NATIVE_KALEIDO_H
#define RGDS_NATIVE_KALEIDO_H

#include "gfx.h"
#include "prerender.h"

struct PlayState;

/* Native pause-menu adapter for z_kaleido_scope.c. Pure rules live in
 * rgds_kaleido_policy; this module binds them to donor state and services. */

/* Pause-session animation duration. begin is called once from
 * PAUSE_STATE_OPENING_1 after the player prerender step; end is called
 * from PAUSE_STATE_RESUME_GAMEPLAY before R_UPDATE_RATE is restored. */
void rgds_kaleido_fast_pause_begin(void);
void rgds_kaleido_fast_pause_end(void);

/* Verified manual save used by PAUSE_SAVE_PROMPT_STATE_WAIT_CHOICE.
 * Plays the heart sound only after PortSram_FlushVerified succeeds; on
 * failure plays the error sound and returns 0 so the caller stays at the
 * choice prompt and may retry. */
int rgds_kaleido_manual_save(struct PlayState *play);

/* Save confirmation delay: 3 when fast save is enabled, otherwise 90. */
s16 rgds_kaleido_save_delay(void);

/* Emits the native info-panel color override when the pause L/R fix is
 * enabled. Leaves the display-list cursor untouched when the fix is off. */
void rgds_kaleido_lr_override(Gfx **dlp);

/* Native player-preview completion: skip the 50 ms sleep and filter pass
 * used by the software prerender, but still release the prerender object. */
void rgds_kaleido_process_player_prerender(PreRender *preRender);

#endif
