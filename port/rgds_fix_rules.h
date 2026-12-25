#ifndef RGDS_FIX_RULES_H
#define RGDS_FIX_RULES_H
/* Freestanding rules shared by the actual native donor and host fixtures.
 * Pinned donor z_map_data.c has 20 base flags and 24 extended positions.
 * Zero Y is an absent position; negative Y is valid in the 3DS map layout.
 * The visibility flag ALWAYS belongs to the base map, not an extended skin.
 */
#define RGDS_OW_BASE_MAPS 20
#define RGDS_OW_POSITION_MAPS 24
static inline int rgds_fix_entrance_visible(int base, int extended,
    const unsigned short *flags, const short *positions_y, unsigned info,
    int hide_missing) {
    unsigned flag;
    if (!flags || !positions_y || base < 0 || base >= RGDS_OW_BASE_MAPS ||
        extended < 0 || extended >= RGDS_OW_POSITION_MAPS) return 0;
    if (hide_missing && positions_y[extended] == 0) return 0;
    flag = flags[base];
    return flag == 0xFFFFu || (flag < 16u && (info & (1u << flag)) != 0);
}

/* depthInWater = waterSurfaceY - actorY in z_actor.c. The caller has
 * already checked the no-water sentinel. Preserve vanilla if disabled. */
static inline int rgds_fix_floor_under_water(float floor_y, float actor_y,
    float depth, int enabled) {
    return floor_y < (enabled ? actor_y + depth : actor_y - depth);
}

/* Keep the original restriction when disabled. When enabled, a swing needs
 * a real melee weapon; shield adjustment needs an actual equipped shield.
 * Unrelated fidgets remain available. */
static inline int rgds_fix_fidget_allowed(int swing, int adjust, int shield_hand,
    int shield_equipped, int melee, int enabled) {
    if (!swing && !adjust) return 1;
    if (!enabled) return shield_hand && (adjust || melee);
    return swing ? melee != 0 : shield_hand && shield_equipped;
}
/* Forest Stage and the business scrub each grant one capacity upgrade.
 * First acquisition of nuts establishes capacity level 1. The saw shares the
 * stage reward flag but grants no capacity. A level equal to the inventory
 * baseline plus the merchant flag proves the stage increment is still absent.
 * Reject inconsistent/maxed states rather than clearing any persistent flag.
 * In disabled mode the original flag check is exact. */
static inline int rgds_fix_nut_reward_allowed(int enabled, int stage_flag,
    int owns_nuts, int merchant_flag, int level) {
    if (!enabled) return !stage_flag;
    if (merchant_flag && !owns_nuts) return 0;
    if (level < 0 || level >= 3) return 0;
    return level == (!!owns_nuts + !!merchant_flag);
}
/* Rupee accumulator steps used by Interface_Update. Vanilla consumes one
 * unit (or ten at the negative threshold); the optional fast path moves
 * five at a time and preserves clamping at both wallet limits and zero. */
static inline void rgds_fix_rupee_gain_step(int fast, short *acc, short *rupees, int capacity) {
    int step = fast ? 5 : 1;
    int room = capacity - (int)*rupees;
    if (step > (int)*acc) step = (int)*acc;
    if (step > room) step = room;
    if (step < 1) step = 1;
    *acc = (short)((int)*acc - step);
    *rupees = (short)((int)*rupees + step);
}

static inline void rgds_fix_rupee_loss_step(int fast, short *acc, short *rupees) {
    if (fast && *acc > -50) {
        int step = 5;
        if (step > -(int)*acc) step = -(int)*acc;
        if (step > (int)*rupees) step = (int)*rupees;
        *acc = (short)((int)*acc + step);
        *rupees = (short)((int)*rupees - step);
    } else if (*acc <= -50) {
        *acc = (short)((int)*acc + 10);
        *rupees = (short)((int)*rupees - 10);
        if (*rupees < 0) *rupees = 0;
    } else {
        *acc = (short)((int)*acc + 1);
        *rupees = (short)((int)*rupees - 1);
    }
}
/* Speed and action rules for optional gameplay fixes. Keep vanilla
 * arithmetic exact while exposing each decision to host tests. */
static inline float rgds_fix_fast_climb_speed(float speed, float extra, int enabled) {
    return enabled ? speed + extra : speed;
}
static inline float rgds_fix_fast_crawl_speed(float speed, int enabled) {
    return enabled ? speed * 1.5f : speed;
}
static inline float rgds_fix_fast_bottle_speed(float speed, float frame, int enabled) {
    if (enabled || speed == 3.0f) return enabled && frame <= 60.0f ? 3.0f : 1.0f;
    return speed;
}
static inline int rgds_fix_fast_farore_timer(int timer, int enabled) {
    return timer == 2 && enabled ? 20 : timer;
}
static inline int rgds_fix_putaway_action(int action, int putaway, int none,
                                          int enabled, unsigned char *cooldown) {
    if (action != putaway) {
        *cooldown = 20;
    } else if (*cooldown != 0) {
        if (enabled) *cooldown = 0;
        else { action = none; (*cooldown)--; }
    }
    return action;
}
static inline int rgds_fix_aim_stick_y(int stickY, int invert) {
    return invert ? -stickY : stickY;
}
#endif
