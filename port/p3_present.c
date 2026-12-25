#include "p3_present.h"
#include <stdio.h>
#include <string.h>

static void set_reason(struct P3Present *p, const char *reason) {
    if (!reason) reason = "";
    snprintf(p->reason, sizeof p->reason, "%s", reason);
}

static void clear_panel(struct P3PanelPool *pool) {
    memset(pool->slot, 0, sizeof pool->slot);
    pool->shown = -1;
    pool->queued = -1;
    memset(&pool->flip, 0, sizeof pool->flip);
}

static int valid_panel(int panel) {
    return panel == P3_PANEL_TOP || panel == P3_PANEL_BOTTOM;
}

static void fail_cleanup(struct P3Present *p) {
    for (int i = 0; i < P3_PANEL_COUNT; i++) clear_panel(&p->panel[i]);
    p->needs_rerender = 0;
    p->dim_active = 0;
    p->dim_snapshot_slot = -1;
}

void p3_present_init(struct P3Present *p) {
    if (!p) return;
    memset(p, 0, sizeof *p);
    p->state = P3_STATE_IDLE;
    p->requested = P3_BACKEND_SDL;
    p->effective = P3_BACKEND_SDL;
    p->max_attempts = P3_MAX_ATTEMPTS;
    p->dim_snapshot_slot = -1;
    for (int i = 0; i < P3_PANEL_COUNT; i++) {
        clear_panel(&p->panel[i]);
        p->panel[i].count = i == P3_PANEL_TOP ? P3_UPPER_SLOTS : P3_LOWER_SLOTS;
    }
}

void p3_present_request(struct P3Present *p, int requested_by_env,
                        uint64_t now_ns, int max_attempts) {
    if (!p) return;
    p->requested = requested_by_env ? P3_BACKEND_KMS : P3_BACKEND_SDL;
    p->effective = P3_BACKEND_SDL;
    p->max_attempts = max_attempts > 0 ? max_attempts : P3_MAX_ATTEMPTS;
    p->retry_after_ns = now_ns;
    if (p->requested == P3_BACKEND_SDL) {
        p->state = P3_STATE_IDLE;
        set_reason(p, "sdl default");
    } else if (p->fallback_locked) {
        p->state = P3_STATE_FALLBACK;
        if (!p->reason[0]) set_reason(p, "kms fallback locked");
    }
}

int p3_present_may_attempt(struct P3Present *p, uint64_t now_ns) {
    if (!p || p->requested != P3_BACKEND_KMS) return 0;
    if (p->fallback_locked) return 0;
    if (p->attempts >= p->max_attempts) return 0;
    if (now_ns < p->retry_after_ns) return 0;
    if (p->state == P3_STATE_ACTIVE || p->state == P3_STATE_SUSPENDED ||
        p->state == P3_STATE_RECOVERING || p->state == P3_STATE_DISCOVERING ||
        p->state == P3_STATE_ACQUIRED || p->state == P3_STATE_PREPARING ||
        p->state == P3_STATE_TESTING) return 0;
    fail_cleanup(p);
    p->attempts++;
    p->state = P3_STATE_DISCOVERING;
    return 1;
}

int p3_present_mark_acquired(struct P3Present *p) {
    if (!p || p->state != P3_STATE_DISCOVERING) return 0;
    p->state = P3_STATE_ACQUIRED;
    return 1;
}

int p3_present_mark_preparing(struct P3Present *p) {
    if (!p || p->state != P3_STATE_ACQUIRED) return 0;
    p->state = P3_STATE_PREPARING;
    return 1;
}

int p3_present_mark_prepared(struct P3Present *p) {
    if (!p || p->state != P3_STATE_PREPARING) return 0;
    p->state = P3_STATE_TESTING;
    return 1;
}

static int queue_slot(struct P3Present *p, int panel, int slot, uint64_t seq,
                      uint32_t fb, uint64_t now_ns, int from_acquire) {
    if (!p || !valid_panel(panel)) return 0;
    struct P3PanelPool *pool = &p->panel[panel];
    if (slot < 0 || slot >= pool->count) return 0;
    struct P3Slot *s = &pool->slot[slot];
    if (from_acquire) {
        if (s->state != P3_SLOT_DRAWING) return 0;
    } else {
        if (s->state != P3_SLOT_FREE) return 0;
        s->state = P3_SLOT_DRAWING;
    }
    if (pool->flip.pending) return 0;
    s->state = P3_SLOT_QUEUED;
    s->seq = seq;
    pool->queued = slot;
    pool->flip.pending = 1;
    pool->flip.slot = slot;
    pool->flip.timed_out = 0;
    pool->flip.fb = fb;
    pool->flip.seq = seq;
    pool->flip.submit_ns = now_ns;
    p->flip_requests[panel]++;
    return 1;
}

int p3_present_activate_begin(struct P3Present *p, int upper_slot, int lower_slot,
                              uint64_t seq, uint64_t now_ns) {
    if (!p || p->state != P3_STATE_TESTING) return 0;
    fail_cleanup(p);
    if (!queue_slot(p, P3_PANEL_TOP, upper_slot, seq, 0, now_ns, 0)) return 0;
    if (!queue_slot(p, P3_PANEL_BOTTOM, lower_slot, seq, 0, now_ns, 0)) {
        clear_panel(&p->panel[P3_PANEL_TOP]);
        return 0;
    }
    return 1;
}

int p3_present_activate_complete(struct P3Present *p) {
    if (!p || p->state != P3_STATE_TESTING) return 0;
    p->state = P3_STATE_ACTIVE;
    p->effective = P3_BACKEND_KMS;
    p->fallback_count = 0; /* successful activation clears prior fallback */
    set_reason(p, "kms active");
    return 1;
}

int p3_present_fail(struct P3Present *p, const char *reason, uint64_t now_ns) {
    if (!p) return 0;
    /* Once active the backend never swaps to SDL mid-session: failures are
     * handled by recover/timeout without freeing BOs possibly in scanout. */
    if (p->state == P3_STATE_ACTIVE || p->state == P3_STATE_SUSPENDED ||
        p->state == P3_STATE_RECOVERING) {
        set_reason(p, reason ? reason : "active failure");
        return 0;
    }
    fail_cleanup(p);
    p->effective = P3_BACKEND_SDL;
    p->state = P3_STATE_FALLBACK;
    p->fallback_count++;
    set_reason(p, reason ? reason : "kms init failed");
    uint64_t backoff = 100000000u; /* 100 ms */
    for (int i = 1; i < p->attempts && backoff < 1000000000u; i++) backoff <<= 1;
    p->retry_after_ns = now_ns + backoff;
    if (p->attempts >= p->max_attempts) p->fallback_locked = 1;
    return 1;
}

static int acquire_slot(struct P3Present *p, int panel, int *slot) {
    if (!p || !slot || !valid_panel(panel)) return 0;
    if (p->state != P3_STATE_ACTIVE || p->effective != P3_BACKEND_KMS) return 0;
    p3_present_reap(p);
    struct P3PanelPool *pool = &p->panel[panel];
    for (int i = 0; i < pool->count; i++) {
        if (pool->slot[i].state == P3_SLOT_FREE) {
            pool->slot[i].state = P3_SLOT_DRAWING;
            pool->slot[i].seq = 0;
            pool->slot[i].ever_shown = 0;
            *slot = i;
            return 1;
        }
    }
    return 0; /* pool exhausted: caller waits for flip event, never discards */
}

int p3_present_acquire_upper(struct P3Present *p, uint64_t now_ns, int *slot) {
    (void)now_ns;
    return acquire_slot(p, P3_PANEL_TOP, slot);
}
int p3_present_acquire_upper_excluding(struct P3Present *p, uint64_t now_ns,
                                       int excluded_slot, int *slot) {
    (void)now_ns;
    if (!p || !slot || p->state != P3_STATE_ACTIVE ||
        p->effective != P3_BACKEND_KMS) return 0;
    p3_present_reap(p);
    struct P3PanelPool *pool=&p->panel[P3_PANEL_TOP];
    for(int i=0;i<pool->count;i++) {
        if(i==excluded_slot)continue;
        if(pool->slot[i].state==P3_SLOT_FREE) {
            pool->slot[i].state=P3_SLOT_DRAWING;
            pool->slot[i].seq=0;
            pool->slot[i].ever_shown=0;
            *slot=i;
            return 1;
        }
    }
    return 0;
}

int p3_present_acquire_lower(struct P3Present *p, uint64_t now_ns, int *slot) {
    (void)now_ns;
    return acquire_slot(p, P3_PANEL_BOTTOM, slot);
}

int p3_present_cancel_slot(struct P3Present *p, int panel, int slot) {
    if (!p || !valid_panel(panel)) return 0;
    struct P3PanelPool *pool = &p->panel[panel];
    if (slot < 0 || slot >= pool->count) return 0;
    if (pool->flip.pending && pool->flip.slot == slot) return 0;
    if (pool->slot[slot].state != P3_SLOT_DRAWING &&
        pool->slot[slot].state != P3_SLOT_QUEUED) return 0;
    if (pool->queued == slot) pool->queued = -1;
    memset(&pool->slot[slot], 0, sizeof pool->slot[slot]);
    p->dropped_flips++;
    return 1;
}

int p3_present_commit_begin(struct P3Present *p, int panel, int slot,
                            uint64_t seq, uint32_t fb, uint64_t now_ns) {
    if (!p || p->state != P3_STATE_ACTIVE || p->effective != P3_BACKEND_KMS)
        return 0;
    return queue_slot(p, panel, slot, seq, fb, now_ns, 1);
}

int p3_present_commit_result(struct P3Present *p, int panel, int ok) {
    if (!p || !valid_panel(panel)) return 0;
    struct P3PanelPool *pool = &p->panel[panel];
    if (!pool->flip.pending) return 0;
    if (ok) return 1;
    int slot = pool->flip.slot;
    memset(&pool->slot[slot], 0, sizeof pool->slot[slot]);
    if (pool->queued == slot) pool->queued = -1;
    memset(&pool->flip, 0, sizeof pool->flip);
    p->commit_rejected++;
    return 1;
}

int p3_present_flip_event(struct P3Present *p, int panel, uint64_t seq,
                          uint64_t timestamp_ns) {
    if (!p || !valid_panel(panel)) return 0;
    struct P3PanelPool *pool = &p->panel[panel];
    if (!pool->flip.pending) {
        p->stale_events++;
        return 0;
    }
    if (pool->flip.seq != seq) {
        /* Out-of-order/stale event never retires the current shown BO. */
        p->out_of_order_events++;
        return 0;
    }
    int slot = pool->flip.slot;
    int old = pool->shown;
    struct P3Slot *s = &pool->slot[slot];
    if (s->state != P3_SLOT_QUEUED) {
        p->out_of_order_events++;
        return 0;
    }
    if (old >= 0 && old != slot && pool->slot[old].state == P3_SLOT_SHOWN)
        pool->slot[old].state = P3_SLOT_RETIRING;
    s->state = P3_SLOT_SHOWN;
    s->ever_shown = 1;
    pool->shown = slot;
    pool->queued = -1;
    memset(&pool->flip, 0, sizeof pool->flip);
    p->flip_events[panel]++;
    if (timestamp_ns) {
        p->last_flip_ns[panel] = timestamp_ns;
        p->have_flip_ns[panel] = 1;
        if (p->have_flip_ns[P3_PANEL_TOP] && p->have_flip_ns[P3_PANEL_BOTTOM]) {
            int64_t skew = (int64_t)p->last_flip_ns[P3_PANEL_TOP] -
                           (int64_t)p->last_flip_ns[P3_PANEL_BOTTOM];
            p->last_skew_ns = skew;
            int64_t mag = skew < 0 ? -skew : skew;
            if (p->skew_samples == 0 || mag > p->max_abs_skew_ns)
                p->max_abs_skew_ns = mag;
            p->skew_samples++;
        }
    }
    if (p->state == P3_STATE_RECOVERING && !p3_present_pending_count(p))
        p->state = P3_STATE_ACTIVE;
    return 1;
}

int p3_present_timeout(struct P3Present *p, int panel, uint64_t now_ns,
                       uint64_t timeout_ns) {
    if (!p || !valid_panel(panel)) return 0;
    struct P3PanelPool *pool = &p->panel[panel];
    if (!pool->flip.pending || pool->flip.timed_out) return 0;
    if (now_ns < pool->flip.submit_ns) return 0;
    if (now_ns - pool->flip.submit_ns < timeout_ns) return 0;
    /* Never free or recycle a BO that may still be in scanout. The pending
     * record and QUEUED slot stay until a late event or safe teardown. */
    pool->flip.timed_out = 1;
    p->timeouts++;
    if (p->state == P3_STATE_ACTIVE) {
        p->state = P3_STATE_RECOVERING;
        p->recoveries++;
    }
    set_reason(p, "flip timeout; BO retained until safe release");
    return 1;
}

int p3_present_pending_count(const struct P3Present *p) {
    if (!p) return 0;
    int n = 0;
    for (int i = 0; i < P3_PANEL_COUNT; i++)
        n += p->panel[i].flip.pending ? 1 : 0;
    return n;
}

int p3_present_reap(struct P3Present *p) {
    if (!p) return 0;
    int freed = 0;
    for (int i = 0; i < P3_PANEL_COUNT; i++) {
        struct P3PanelPool *pool = &p->panel[i];
        for (int j = 0; j < pool->count; j++) {
            if (pool->slot[j].state == P3_SLOT_RETIRING) {
                memset(&pool->slot[j], 0, sizeof pool->slot[j]);
                freed++;
            }
        }
    }
    return freed;
}

int p3_present_suspend(struct P3Present *p) {
    if (!p) return 0;
    if (p->state == P3_STATE_SUSPENDED) return 1;
    if (p->state != P3_STATE_ACTIVE && p->state != P3_STATE_RECOVERING)
        return 0;
    if (p3_present_pending_count(p)) p->dropped_flips++;
    fail_cleanup(p);
    p->state = P3_STATE_SUSPENDED;
    p->needs_rerender = 1;
    p->suspends++;
    return 1;
}

int p3_present_resume_begin(struct P3Present *p) {
    if (!p || p->state != P3_STATE_SUSPENDED) return 0;
    p->state = P3_STATE_RECOVERING;
    return 1;
}

int p3_present_resume_complete(struct P3Present *p) {
    if (!p || p->state != P3_STATE_RECOVERING) return 0;
    if (p3_present_pending_count(p)) return 0;
    p->state = P3_STATE_ACTIVE;
    p->effective = P3_BACKEND_KMS;
    p->needs_rerender = 1;
    p->resumes++;
    set_reason(p, "kms resumed");
    return 1;
}

int p3_present_resume_failed(struct P3Present *p) {
    if(!p || p->state!=P3_STATE_RECOVERING)return 0;
    clear_panel(&p->panel[0]);clear_panel(&p->panel[1]);
    p->state=P3_STATE_SUSPENDED;
    return 1;
}

int p3_present_adopt_active_slots(struct P3Present *p) {
    if(!p || p->state!=P3_STATE_ACTIVE)return 0;
    for(int i=0;i<P3_PANEL_COUNT;i++) {
        struct P3PanelPool *pool=&p->panel[i];
        clear_panel(pool);
        pool->slot[0].state=P3_SLOT_SHOWN;
        pool->slot[0].ever_shown=1;
        pool->shown=0;
    }
    return 1;
}

int p3_present_recover_begin(struct P3Present *p, const char *reason) {
    if (!p) return 0;
    if (p->state != P3_STATE_ACTIVE && p->state != P3_STATE_RECOVERING)
        return 0;
    if (p->state == P3_STATE_ACTIVE) p->recoveries++;
    p->state = P3_STATE_RECOVERING;
    set_reason(p, reason ? reason : "recover");
    return 1;
}

int p3_present_recover_complete(struct P3Present *p, int dropped) {
    if (!p || p->state != P3_STATE_RECOVERING) return 0;
    if (dropped) {
        int pending = p3_present_pending_count(p);
        if (pending) p->dropped_flips += (uint64_t)pending;
        for (int i = 0; i < P3_PANEL_COUNT; i++) clear_panel(&p->panel[i]);
        p->state = P3_STATE_ACTIVE;
        p->effective = P3_BACKEND_KMS;
        p->needs_rerender = 1;
        set_reason(p, "kms recovered after display reacquire");
        return 1;
    }
    if (p3_present_pending_count(p)) return 0;
    p->state = P3_STATE_ACTIVE;
    set_reason(p, "kms recovered");
    return 1;
}

int p3_present_teardown(struct P3Present *p) {
    if (!p) return 0;
    if (p->state == P3_STATE_TORN_DOWN) return 1; /* idempotent */
    fail_cleanup(p);
    p->state = P3_STATE_TORN_DOWN;
    p->effective = P3_BACKEND_SDL;
    p->teardown_calls++;
    set_reason(p, "torn down; SDL ownership restored");
    return 1;
}

enum P3UpperMode p3_present_upper_mode(const struct P3Present *p,
                                       int preset_native, int filter_active,
                                       int dim_active, int overlay_active) {
    if (!p || p->state != P3_STATE_ACTIVE ||
        p->effective != P3_BACKEND_KMS) return P3_UPPER_SDL;
    if (preset_native && !filter_active && !dim_active && !overlay_active)
        return P3_UPPER_KMS_DIRECT;
    return P3_UPPER_KMS_COMPOSED;
}

void p3_present_note_dim(struct P3Present *p, int active) {
    if (!p) return;
    active = active != 0;
    if (active && !p->dim_active)
        p->dim_snapshot_slot = p->panel[P3_PANEL_TOP].shown;
    if (!active) p->dim_snapshot_slot = -1;
    p->dim_active = active;
}

int p3_present_dim_snapshot_slot(const struct P3Present *p) {
    if (!p || !p->dim_active) return -1;
    return p->dim_snapshot_slot;
}

int p3_present_skew_within(const struct P3Present *p, int64_t limit_ns) {
    if (!p || p->skew_samples == 0) return 1;
    if (limit_ns < 0) limit_ns = -limit_ns;
    int64_t mag = p->last_skew_ns < 0 ? -p->last_skew_ns : p->last_skew_ns;
    return mag <= limit_ns;
}

static int candidate_valid(const struct P3DiscoveredPanel *c,
                           const uint32_t *crtc_ids, int n_crtcs) {
    if (!c->connected || !c->has_mode_1024x768) return 0;
    if (!c->plane_primary || !c->plane_id) return 0;
    if ((c->props & P3_PROPS_REQUIRED) != P3_PROPS_REQUIRED) return 0;
    if (!(c->plane_formats & (P3_FMT_XRGB8888 | P3_FMT_ARGB8888))) return 0;
    if (c->crtc_index < 0 || c->crtc_index >= n_crtcs) return 0;
    if (c->crtc_id != crtc_ids[c->crtc_index]) return 0;
    if (!(c->plane_possible_crtcs & (1u << c->crtc_index))) return 0;
    if (!c->crtc_id || !c->connector_id) return 0;
    return 1;
}

int p3_discovery_select(const struct P3DiscoveredPanel *cand, int n,
                        const uint32_t *crtc_ids, int n_crtcs,
                        uint32_t top_connector_id,
                        struct P3DiscoveredPanel out[2], char *reason,
                        size_t reason_sz) {
    if (!out || !reason || !reason_sz) return 0;
    reason[0] = 0;
    if (!cand || n <= 0 || !crtc_ids || n_crtcs < 2) {
        snprintf(reason, reason_sz, "insufficient crtc/candidate description");
        return 0;
    }
    int picked[2] = {-1, -1};
    int count = 0;
    for (int i = 0; i < n && count < 2; i++) {
        if (!candidate_valid(&cand[i], crtc_ids, n_crtcs)) continue;
        int duplicate = 0;
        for (int k = 0; k < count; k++) {
            if (cand[picked[k]].crtc_id == cand[i].crtc_id ||
                cand[picked[k]].plane_id == cand[i].plane_id ||
                cand[picked[k]].connector_id == cand[i].connector_id) {
                duplicate = 1;
                break;
            }
        }
        if (duplicate) continue;
        picked[count++] = i;
    }
    if (count != 2) {
        snprintf(reason, reason_sz,
                 "need 2 connected panels with 1024x768, distinct CRTC and primary plane (found %d)",
                 count);
        return 0;
    }
    int top = 0, bottom = 1;
    if (top_connector_id) {
        if (cand[picked[0]].connector_id == top_connector_id) {
            top = 0; bottom = 1;
        } else if (cand[picked[1]].connector_id == top_connector_id) {
            top = 1; bottom = 0;
        } else {
            snprintf(reason, reason_sz,
                     "top connector %u not among selected panels", top_connector_id);
            return 0;
        }
    } else if (cand[picked[1]].connector_id > cand[picked[0]].connector_id) {
        top = 1; bottom = 0;
    }
    out[0] = cand[picked[top]];
    out[1] = cand[picked[bottom]];
    snprintf(reason, reason_sz, "selected connectors %u(top),%u(bottom)",
             out[0].connector_id, out[1].connector_id);
    return 1;
}

uint32_t p3_choose_format(int xrgb_ok, int argb_ok, int request_argb) {
    if (request_argb) {
        if (argb_ok) return P3_FMT_ARGB8888;
        if (xrgb_ok) return P3_FMT_XRGB8888;
    } else {
        if (xrgb_ok) return P3_FMT_XRGB8888;
        if (argb_ok) return P3_FMT_ARGB8888;
    }
    return 0;
}

int p3_choose_rotation(int upright_ok, int reflect_ok, int request_reflect) {
    if (request_reflect) {
        if (reflect_ok) return 1;
        if (upright_ok) return 0;
    } else {
        if (upright_ok) return 0;
        if (reflect_ok) return 1;
    }
    return -1;
}

int p3_touch_lower_to_stacked(double lower_x, double lower_y,
                              double *stack_x, double *stack_y) {
    if (!stack_x || !stack_y) return 0;
    /* NaN-safe inclusive range check. */
    if (!(lower_x >= 0.0 && lower_x <= 1.0 &&
          lower_y >= 0.0 && lower_y <= 1.0)) return 0;
    *stack_x = lower_x;
    *stack_y = 0.5 + 0.5 * lower_y;
    return 1;
}
