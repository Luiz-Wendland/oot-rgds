#include "p3_present.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void activate(struct P3Present *p, uint64_t now) {
    p3_present_init(p);
    p3_present_request(p, 1, now, 3);
    assert(p3_present_may_attempt(p, now));
    assert(p3_present_mark_acquired(p));
    assert(p3_present_mark_preparing(p));
    assert(p3_present_mark_prepared(p));
    assert(p3_present_activate_begin(p, 0, 0, 100, now));
    assert(p3_present_activate_complete(p));
    assert(p->state == P3_STATE_ACTIVE && p->effective == P3_BACKEND_KMS);
    assert(p3_present_flip_event(p, P3_PANEL_TOP, 100, now + 1000));
    assert(p3_present_flip_event(p, P3_PANEL_BOTTOM, 100, now + 2000));
    assert(p->panel[P3_PANEL_TOP].shown == 0 &&
           p->panel[P3_PANEL_BOTTOM].shown == 0);
}

static void test_defaults_and_fallback_retry(void) {
    struct P3Present p;
    p3_present_init(&p);
    p3_present_request(&p, 0, 1000, 3);
    assert(p.effective == P3_BACKEND_SDL && p.state == P3_STATE_IDLE);
    assert(!p3_present_may_attempt(&p, 1000));

    p3_present_request(&p, 1, 1000, 3);
    assert(p3_present_may_attempt(&p, 1000));
    assert(p.state == P3_STATE_DISCOVERING);
    assert(!p3_present_may_attempt(&p, 1000)); /* one attempt in flight */
    assert(p3_present_fail(&p, "no master", 1000));
    assert(p.state == P3_STATE_FALLBACK && p.effective == P3_BACKEND_SDL);
    assert(strstr(p.reason, "no master"));
    uint64_t retry1 = p.retry_after_ns;
    assert(retry1 == 1000 + 100000000);
    assert(!p3_present_may_attempt(&p, 1001));    /* backoff pending */
    assert(!p3_present_may_attempt(&p, retry1 - 1));
    assert(p3_present_may_attempt(&p, retry1));
    assert(p.attempts == 2);
    assert(p3_present_fail(&p, "test only rejected", retry1));
    uint64_t retry2 = p.retry_after_ns;
    assert(retry2 == retry1 + 200000000);
    assert(!p3_present_may_attempt(&p, retry2 - 1));
    assert(p3_present_may_attempt(&p, retry2));
    assert(p.attempts == 3);
    assert(p3_present_fail(&p, "fbo incomplete", retry2));
    assert(p.fallback_locked && p.effective == P3_BACKEND_SDL);
    assert(!p3_present_may_attempt(&p, UINT64_C(9000000000)));
    assert(p.fallback_count == 3);
}

static void test_failed_progression_cleans_up(void) {
    struct P3Present p;
    p3_present_init(&p);
    p3_present_request(&p, 1, 10, 3);
    assert(p3_present_may_attempt(&p, 10));
    assert(!p3_present_mark_preparing(&p)); /* cannot skip acquired */
    assert(p3_present_mark_acquired(&p));
    assert(p3_present_mark_preparing(&p));
    assert(p3_present_mark_prepared(&p));
    assert(p3_present_activate_begin(&p, 0, 0, 1, 10));
    assert(p.panel[0].flip.pending && p.panel[1].flip.pending);
    assert(p.state == P3_STATE_TESTING);
    /* Failure before ACTIVE releases pending activation state. */
    assert(p3_present_fail(&p, "activate ioctl rejected", 10));
    assert(p.state == P3_STATE_FALLBACK && p.effective == P3_BACKEND_SDL);
    assert(p3_present_pending_count(&p) == 0);
    for (int i = 0; i < 3; i++) assert(p.panel[0].slot[i].state == P3_SLOT_FREE);
    for (int i = 0; i < 2; i++) assert(p.panel[1].slot[i].state == P3_SLOT_FREE);
    assert(!p3_present_acquire_upper(&p, 10, NULL));
}

static void test_pool_reject_out_of_order_timeout_retire(void) {
    struct P3Present p;
    activate(&p, 1000000);
    int a = -1, b = -1, c = -1, d = -1;
    /* 3 BOs: one shown (0) leaves two free drawing/queued slots. */
    assert(p3_present_acquire_upper(&p, 0, &a) && a != 0);
    assert(p3_present_acquire_upper(&p, 0, &b) && b != a && b != 0);
    assert(!p3_present_acquire_upper(&p, 0, &c)); /* exhausted: shown never reused */
    /* Draw slot a, commit rejected: frees slot, keeps old shown BO. */
    assert(p3_present_commit_begin(&p, P3_PANEL_TOP, a, 201, 71, 1000));
    assert(p.panel[0].slot[a].state == P3_SLOT_QUEUED);
    assert(p3_present_commit_result(&p, P3_PANEL_TOP, 0));
    assert(p.commit_rejected == 1 && !p.panel[0].flip.pending);
    assert(p.panel[0].slot[a].state == P3_SLOT_FREE);
    assert(p.panel[0].shown == 0 && p.panel[0].slot[0].state == P3_SLOT_SHOWN);
    /* Commit b; pending slot cannot be cancelled. */
    assert(p3_present_commit_begin(&p, P3_PANEL_TOP, b, 202, 72, 1100));
    assert(!p3_present_cancel_slot(&p, P3_PANEL_TOP, b));
    /* Wrong/older sequence event must not retire shown BO or pending slot. */
    assert(!p3_present_flip_event(&p, P3_PANEL_TOP, 199, 1200));
    assert(!p3_present_flip_event(&p, P3_PANEL_TOP, 100, 1200));
    assert(p.panel[0].flip.pending && p.panel[0].flip.slot == b);
    assert(p.panel[0].shown == 0 && p.panel[0].slot[0].state == P3_SLOT_SHOWN);
    assert(p.out_of_order_events == 2);
    /* Substitute flip event: b shown, old shown 0 retiring. */
    assert(p3_present_flip_event(&p, P3_PANEL_TOP, 202, 1300));
    assert(p.panel[0].shown == b && p.panel[0].slot[b].state == P3_SLOT_SHOWN);
    assert(p.panel[0].slot[0].state == P3_SLOT_RETIRING);
    assert(!p3_present_flip_event(&p, P3_PANEL_TOP, 202, 1310));
    assert(p.stale_events == 1 && p.panel[0].slot[0].state == P3_SLOT_RETIRING);
    /* Retiring is freed only by reap after substitute flip. */
    assert(p3_present_reap(&p) == 1);
    assert(p.panel[0].slot[0].state == P3_SLOT_FREE);
    assert(p3_present_acquire_upper(&p, 0, &d) && d == 0);
    /* Slot a was still free before this acquire; take it and hold queue. */
    assert(p3_present_acquire_upper(&p, 0, &c) && c == a);

    /* Timeout: pending stays, slot stays QUEUED, backend never falls to SDL. */
    assert(p3_present_commit_begin(&p, P3_PANEL_TOP, a, 203, 73, 2000));
    assert(!p3_present_timeout(&p, P3_PANEL_TOP, 2000 + 100, 500));
    assert(p3_present_timeout(&p, P3_PANEL_TOP, 2000 + 500, 500));
    assert(p.state == P3_STATE_RECOVERING);
    assert(p.effective == P3_BACKEND_KMS);
    assert(p.panel[0].flip.pending && p.panel[0].flip.timed_out);
    assert(p.panel[0].slot[a].state == P3_SLOT_QUEUED);
    /* No new commit may overwrite the unresolved flip. */
    assert(!p3_present_commit_begin(&p, P3_PANEL_TOP, d, 204, 74, 3000));
    /* Calling fail() while active/recovering must not switch to SDL or free. */
    assert(!p3_present_fail(&p, "late failure", 3000));
    assert(p.effective == P3_BACKEND_KMS &&
           p.panel[0].slot[a].state == P3_SLOT_QUEUED);
    /* Late flip event resolves timeout safely and retires previous shown. */
    assert(p3_present_flip_event(&p, P3_PANEL_TOP, 203, 4000));
    assert(p.state == P3_STATE_ACTIVE && p.panel[0].shown == a);
    assert(p.panel[0].slot[b].state == P3_SLOT_RETIRING);
    assert(p3_present_reap(&p) == 1);
}

static void test_skew_dim_gate(void) {
    struct P3Present p;
    activate(&p, 1000);
    p3_present_note_dim(&p, 1);
    assert(p3_present_dim_snapshot_slot(&p) == 0);
    /* New top flip while dim active does not move the frozen snapshot;
     * menu is paused, but the recorded pin is explicitly the entry slot. */
    int s = -1;
    assert(p3_present_acquire_upper(&p, 0, &s));
    assert(p3_present_commit_begin(&p, P3_PANEL_TOP, s, 300, 80, 1000));
    assert(p3_present_flip_event(&p, P3_PANEL_TOP, 300, 5000000));
    assert(p3_present_dim_snapshot_slot(&p) == 0);
    p3_present_note_dim(&p, 0);
    assert(p3_present_dim_snapshot_slot(&p) == -1);

    /* Skew recorded from actual DRM event timestamps per CRTC. */
    assert(p.have_flip_ns[0] && p.have_flip_ns[1]);
    assert(p.last_skew_ns == 5000000 - 3000);
    p3_present_init(&p);
    activate(&p, 1000000);
    assert(p.skew_samples == 1);
    assert(p.last_skew_ns == -1000); /* top at +1000, bottom at +2000 */
    assert(p3_present_skew_within(&p, 1000));
    assert(!p3_present_skew_within(&p, 999));
    /* Offline gate helper only reports; independent commits are allowed. */
    assert(p3_present_upper_mode(&p, 1, 0, 0, 0) == P3_UPPER_KMS_DIRECT);
    assert(p3_present_upper_mode(&p, 1, 0, 1, 0) == P3_UPPER_KMS_COMPOSED);
    assert(p3_present_upper_mode(&p, 1, 1, 0, 0) == P3_UPPER_KMS_COMPOSED);
    assert(p3_present_upper_mode(&p, 1, 0, 0, 1) == P3_UPPER_KMS_COMPOSED);
    assert(p3_present_upper_mode(&p, 0, 0, 0, 0) == P3_UPPER_KMS_COMPOSED);
    assert(p3_present_teardown(&p));
    assert(p3_present_upper_mode(&p, 1, 0, 0, 0) == P3_UPPER_SDL);
}

static void test_lower_pool_busy_and_resume(void) {
    struct P3Present p;
    activate(&p, 1000);
    int l0 = -1, l1 = -1, l2 = -1;
    assert(p3_present_acquire_lower(&p, 0, &l0) && l0 != 0);
    assert(p3_present_commit_begin(&p, P3_PANEL_BOTTOM, l0, 401, 90, 1000));
    /* shown 0 + queued l0: no free lower slot while flip pending. Caller
     * waits for the flip event instead of discarding the dirty update. */
    assert(!p3_present_acquire_lower(&p, 0, &l1));
    assert(p3_present_flip_event(&p, P3_PANEL_BOTTOM, 401, 2000));
    assert(p.panel[P3_PANEL_BOTTOM].shown == l0);
    assert(p.panel[P3_PANEL_BOTTOM].slot[0].state == P3_SLOT_RETIRING);
    assert(p3_present_reap(&p) == 1);
    assert(p.panel[P3_PANEL_BOTTOM].slot[0].state == P3_SLOT_FREE);
    /* New dirty gets the freed old slot, never the shown slot. */
    assert(p3_present_acquire_lower(&p, 0, &l1) && l1 == 0);
    assert(p3_present_commit_begin(&p, P3_PANEL_BOTTOM, l1, 402, 91, 2010));
    assert(!p3_present_acquire_lower(&p, 0, &l2));
    assert(p3_present_flip_event(&p, P3_PANEL_BOTTOM, 402, 3000));

    /* Suspend drops pending safely only through suspend path, resume requires
     * explicit revalidation and forces re-render. */
    int u = -1;
    assert(p3_present_acquire_upper(&p, 0, &u));
    assert(p3_present_commit_begin(&p, P3_PANEL_TOP, u, 500, 95, 4000));
    assert(p3_present_suspend(&p));
    assert(p.state == P3_STATE_SUSPENDED && p.dropped_flips == 1);
    assert(p3_present_pending_count(&p) == 0 && p.needs_rerender);
    assert(p3_present_suspend(&p)); /* idempotent */
    assert(p3_present_resume_begin(&p) && p.state == P3_STATE_RECOVERING);
    assert(p3_present_resume_complete(&p) && p.state == P3_STATE_ACTIVE);
    assert(p.needs_rerender && p.resumes == 1);
    assert(p3_present_adopt_active_slots(&p));
    assert(p.panel[P3_PANEL_TOP].shown==0);
    assert(p.panel[P3_PANEL_TOP].slot[0].state==P3_SLOT_SHOWN);
    assert(p3_present_acquire_upper_excluding(&p,0,0,&u)&&u!=0);
    assert(p3_present_cancel_slot(&p,P3_PANEL_TOP,u));

    /* Transient resume failures return to SUSPENDED so a later retry works. */
    assert(p3_present_suspend(&p));
    assert(p3_present_resume_begin(&p));
    assert(p3_present_resume_failed(&p)&&p.state==P3_STATE_SUSPENDED);
    assert(p3_present_resume_begin(&p));
    assert(p3_present_resume_complete(&p));
    assert(p3_present_adopt_active_slots(&p));

    /* Recovery with dropped display ownership releases; without dropped it
     * refuses while a flip is pending. */
    assert(p3_present_acquire_upper(&p, 0, &u));
    assert(p3_present_commit_begin(&p, P3_PANEL_TOP, u, 501, 96, 5000));
    assert(p3_present_recover_begin(&p, "crtc failure"));
    assert(!p3_present_recover_complete(&p, 0));
    assert(p3_present_recover_complete(&p, 1));
    assert(p.state == P3_STATE_ACTIVE && p.needs_rerender);
    assert(p3_present_pending_count(&p) == 0);
}

static void test_teardown_idempotent(void) {
    struct P3Present p;
    activate(&p, 1000);
    int s = -1;
    assert(p3_present_acquire_upper(&p, 0, &s));
    assert(p3_present_commit_begin(&p, P3_PANEL_TOP, s, 600, 99, 1000));
    assert(p3_present_teardown(&p));
    assert(p.state == P3_STATE_TORN_DOWN && p.effective == P3_BACKEND_SDL);
    assert(p3_present_pending_count(&p) == 0 && p.teardown_calls == 1);
    uint64_t t = p.teardown_calls;
    assert(p3_present_teardown(&p));
    assert(p.teardown_calls == t && p.state == P3_STATE_TORN_DOWN);
    assert(!p3_present_acquire_upper(&p, 0, &s));
    assert(!p3_present_mark_acquired(&p));
}

static struct P3DiscoveredPanel base_panel(uint32_t conn, uint32_t crtc,
                                           int crtc_index) {
    struct P3DiscoveredPanel p;
    memset(&p, 0, sizeof p);
    p.connector_id = conn;
    p.crtc_id = crtc;
    p.crtc_index = crtc_index;
    p.plane_id = 20 + conn;
    p.connector_type = 16;
    p.connected = 1;
    p.has_mode_1024x768 = 1;
    p.mode_preferred = 1;
    p.plane_primary = 1;
    p.plane_formats = P3_FMT_XRGB8888;
    p.xrgb_supported = 1;
    p.props = P3_PROPS_REQUIRED | P3_PROP_PLANE_ROTATION |
              P3_PROP_PLANE_ALPHA | P3_PROP_PLANE_IN_FENCE_FD;
    p.plane_possible_crtcs = 1u << crtc_index;
    snprintf(p.connector_name, sizeof p.connector_name, "DSI-%u", conn);
    return p;
}

static void test_discovery_selection_mock(void) {
    uint32_t crtcs[3] = {10, 11, 12};
    struct P3DiscoveredPanel cand[5];
    memset(cand, 0, sizeof cand);
    cand[0] = base_panel(1, 10, 0);
    cand[0].connected = 0;
    cand[1] = base_panel(2, 11, 1);
    cand[2] = base_panel(3, 12, 2);
    cand[2].has_mode_1024x768 = 0;
    cand[3] = base_panel(4, 11, 1); /* duplicate CRT crtc of cand1 */
    cand[4] = base_panel(5, 12, 2); /* valid second */
    struct P3DiscoveredPanel out[2];
    char reason[P3_REASON_MAX];
    /* Only candidates 1 and 4 are valid (distinct crtcs), independent of
     * device path, connector numbering or array position. */
    assert(p3_discovery_select(cand, 5, crtcs, 3, 0, out, reason, sizeof reason));
    assert(out[0].connector_id == 5 && out[1].connector_id == 2);
    assert(p3_discovery_select(cand, 5, crtcs, 3, 2, out, reason, sizeof reason));
    assert(out[0].connector_id == 2 && out[1].connector_id == 5);
    assert(!p3_discovery_select(cand, 5, crtcs, 3, 4, out, reason, sizeof reason));
    assert(strstr(reason, "top connector"));
    /* Missing required property rejects panel. */
    cand[4].props = P3_PROPS_REQUIRED & ~P3_PROP_PLANE_FB_ID;
    assert(!p3_discovery_select(cand, 5, crtcs, 3, 0, out, reason, sizeof reason));
    assert(strstr(reason, "found 1"));
    cand[4].props = P3_PROPS_REQUIRED;
    cand[4].plane_formats = 0;
    assert(!p3_discovery_select(cand, 5, crtcs, 3, 0, out, reason, sizeof reason));
    cand[4].plane_formats = P3_FMT_ARGB8888;
    assert(p3_discovery_select(cand, 5, crtcs, 3, 0, out, reason, sizeof reason));
    /* Duplicate plane id rejected even with distinct CRTC. */
    cand[4].plane_id = cand[1].plane_id;
    assert(!p3_discovery_select(cand, 5, crtcs, 3, 0, out, reason, sizeof reason));
    cand[4].plane_id = 25;
    /* Plane not possible on chosen CRTC rejected. */
    cand[4].plane_possible_crtcs = 1u << 0;
    assert(!p3_discovery_select(cand, 5, crtcs, 3, 0, out, reason, sizeof reason));
    /* One physical connector cannot be selected twice for two CRTCs. */
    cand[4].plane_possible_crtcs = 1u << 2;
    cand[4].connector_id = cand[1].connector_id;
    assert(!p3_discovery_select(cand, 5, crtcs, 3, 0, out, reason, sizeof reason));
}

static void test_choices_and_touch(void) {
    assert(p3_choose_format(1, 1, 0) == P3_FMT_XRGB8888);
    assert(p3_choose_format(1, 1, 1) == P3_FMT_ARGB8888);
    assert(p3_choose_format(0, 1, 0) == P3_FMT_ARGB8888);
    assert(p3_choose_format(1, 0, 1) == P3_FMT_XRGB8888);
    assert(p3_choose_format(0, 0, 0) == 0);
    assert(p3_choose_rotation(1, 1, 0) == 0);
    assert(p3_choose_rotation(1, 1, 1) == 1);
    assert(p3_choose_rotation(0, 1, 0) == 1);
    assert(p3_choose_rotation(1, 0, 1) == 0);
    assert(p3_choose_rotation(0, 0, 0) == -1);
    double x = -1, y = -1;
    assert(p3_touch_lower_to_stacked(0.25, 0.0, &x, &y));
    assert(x == 0.25 && y == 0.5);
    assert(p3_touch_lower_to_stacked(1.0, 1.0, &x, &y));
    assert(x == 1.0 && y == 1.0);
    assert(p3_touch_lower_to_stacked(0.0, 0.5, &x, &y));
    assert(x == 0.0 && y == 0.75);
    assert(!p3_touch_lower_to_stacked(-0.01, 0.5, &x, &y));
    assert(!p3_touch_lower_to_stacked(0.5, 1.01, &x, &y));
    assert(!p3_touch_lower_to_stacked(__builtin_nan(""), 0.5, &x, &y));
}

int main(void) {
    test_defaults_and_fallback_retry();
    test_failed_progression_cleans_up();
    test_pool_reject_out_of_order_timeout_retire();
    test_skew_dim_gate();
    test_lower_pool_busy_and_resume();
    test_teardown_idempotent();
    test_discovery_selection_mock();
    test_choices_and_touch();
    puts("PASS: P3 present state machine, pool/retire, timeout, fallback, suspend/resume and mocked discovery");
    return 0;
}
