#ifndef RGDS_KALEIDO_POLICY_H
#define RGDS_KALEIDO_POLICY_H

/* Pure rules extracted from the native Kaleido pause-menu path.
 * No donor headers, assets, GL or SDL dependencies; host-testable. */

#if defined(ULTRA64_ULTRATYPES_H)
typedef u8 RgdsKaleidoU8;
typedef s16 RgdsKaleidoI16;
#else
#include <stdint.h>
typedef uint8_t RgdsKaleidoU8;
typedef int16_t RgdsKaleidoI16;
#endif

#define RGDS_KALEIDO_FAST_ANIM_DURATION 4
#define RGDS_KALEIDO_SAVE_DELAY_SLOW 90
#define RGDS_KALEIDO_SAVE_DELAY_FAST 3

typedef struct RgdsKaleidoAnimSession {
    RgdsKaleidoI16 saved_duration;
} RgdsKaleidoAnimSession;

typedef struct RgdsKaleidoRgba {
    RgdsKaleidoU8 r;
    RgdsKaleidoU8 g;
    RgdsKaleidoU8 b;
    RgdsKaleidoU8 a;
} RgdsKaleidoRgba;

static inline void rgds_kaleido_anim_session_init(RgdsKaleidoAnimSession *session) {
    session->saved_duration = 0;
}

/* Mirrors the native pause-session hook: a positive live duration is
 * captured only when fast pause is enabled, and the animation duration
 * becomes four ticks for the session. */
static inline RgdsKaleidoI16 rgds_kaleido_anim_session_begin(RgdsKaleidoAnimSession *session,
                                                             RgdsKaleidoI16 duration,
                                                             int fast_enabled) {
    if (fast_enabled && duration > 0) {
        session->saved_duration = duration;
        return RGDS_KALEIDO_FAST_ANIM_DURATION;
    }
    return duration;
}

/* Restores the exact captured duration once, then clears the capture. */
static inline RgdsKaleidoI16 rgds_kaleido_anim_session_end(RgdsKaleidoAnimSession *session,
                                                           RgdsKaleidoI16 current_duration) {
    if (session->saved_duration > 0) {
        RgdsKaleidoI16 restored = session->saved_duration;
        session->saved_duration = 0;
        return restored;
    }
    return current_duration;
}

static inline RgdsKaleidoI16 rgds_kaleido_save_delay_value(int fast_enabled) {
    return fast_enabled ? RGDS_KALEIDO_SAVE_DELAY_FAST : RGDS_KALEIDO_SAVE_DELAY_SLOW;
}

/* right_button=1 returns the original R-button color. right_button=0
 * returns the original info-panel color, unless the pause L/R fix is
 * enabled, in which case it matches the R-button color. */
static inline RgdsKaleidoRgba rgds_kaleido_lr_default_color(int fix_enabled, int right_button) {
    RgdsKaleidoRgba color;
    if (right_button || fix_enabled) {
        color.r = 180;
        color.g = 210;
        color.b = 255;
        color.a = 220;
    } else {
        color.r = 90;
        color.g = 100;
        color.b = 130;
        color.a = 255;
    }
    return color;
}

#endif
