#ifndef RGDS_P3_PRESENT_H
#define RGDS_P3_PRESENT_H
#include <stdint.h>
#include <stddef.h>

/* Phase 3 presentation policy and pool accounting.
 * Pure module: no DRM, GBM, EGL, GLES or SDL dependency. It models the
 * opt-in KMS backend lifecycle, BO slot ownership, retire ordering and
 * fallback/retry rules so host fixtures can exercise every failure path
 * deterministically. Hardware code lives in p3_kms.c. */
enum P3Backend { P3_BACKEND_SDL = 0, P3_BACKEND_KMS = 1 };
enum P3State {
    P3_STATE_IDLE = 0,
    P3_STATE_DISCOVERING,
    P3_STATE_ACQUIRED,
    P3_STATE_PREPARING,
    P3_STATE_TESTING,
    P3_STATE_ACTIVE,
    P3_STATE_SUSPENDED,
    P3_STATE_RECOVERING,
    P3_STATE_FALLBACK,
    P3_STATE_TORN_DOWN
};
enum P3SlotState {
    P3_SLOT_FREE = 0,
    P3_SLOT_DRAWING,
    P3_SLOT_QUEUED,
    P3_SLOT_SHOWN,
    P3_SLOT_RETIRING
};
enum P3Panel { P3_PANEL_TOP = 0, P3_PANEL_BOTTOM = 1, P3_PANEL_COUNT = 2 };
enum P3UpperMode {
    P3_UPPER_SDL = 0,
    P3_UPPER_KMS_DIRECT = 1,
    P3_UPPER_KMS_COMPOSED = 2
};
#define P3_UPPER_SLOTS 3
#define P3_LOWER_SLOTS 2
#define P3_REASON_MAX 160
#define P3_MAX_ATTEMPTS 3

struct P3Slot {
    uint8_t state;          /* enum P3SlotState */
    uint8_t ever_shown;
    uint64_t seq;           /* commit/user-data sequence associated with slot */
};
struct P3PendingFlip {
    int pending;
    int slot;
    int timed_out;
    uint32_t fb;
    uint64_t seq;
    uint64_t submit_ns;
};
struct P3PanelPool {
    struct P3Slot slot[P3_UPPER_SLOTS];
    int count;
    int shown;              /* slot currently scanned, -1 if none */
    int queued;             /* slot submitted/queued for a flip, -1 if none */
    struct P3PendingFlip flip;
};
struct P3Present {
    enum P3State state;
    enum P3Backend requested, effective;
    char reason[P3_REASON_MAX];
    int attempts, max_attempts, fallback_locked, fallback_count;
    uint64_t retry_after_ns;
    int needs_rerender;
    int dim_active;
    int dim_snapshot_slot;
    struct P3PanelPool panel[P3_PANEL_COUNT];
    uint64_t flip_requests[P3_PANEL_COUNT];
    uint64_t flip_events[P3_PANEL_COUNT];
    uint64_t stale_events, out_of_order_events;
    uint64_t commit_rejected, timeouts, dropped_flips, suspends, resumes;
    uint64_t recoveries, teardown_calls;
    uint64_t last_flip_ns[P3_PANEL_COUNT];
    int have_flip_ns[P3_PANEL_COUNT];
    int64_t last_skew_ns;   /* previous top flip ns - bottom flip ns */
    int64_t max_abs_skew_ns;
    uint64_t skew_samples;
};

/* Candidate description produced by DRM discovery in p3_kms.c. */
enum P3PlaneFormat { P3_FMT_XRGB8888 = 1u, P3_FMT_ARGB8888 = 2u };
enum P3PropBits {
    P3_PROP_CONN_CRTC_ID = 1u << 0,
    P3_PROP_CRTC_ACTIVE = 1u << 1,
    P3_PROP_CRTC_MODE_ID = 1u << 2,
    P3_PROP_PLANE_CRTC_ID = 1u << 3,
    P3_PROP_PLANE_FB_ID = 1u << 4,
    P3_PROP_PLANE_SRC = 1u << 5,
    P3_PROP_PLANE_CRTC = 1u << 6
};
#define P3_PROPS_REQUIRED (P3_PROP_CONN_CRTC_ID | P3_PROP_CRTC_ACTIVE | \
    P3_PROP_CRTC_MODE_ID | P3_PROP_PLANE_CRTC_ID | P3_PROP_PLANE_FB_ID | \
    P3_PROP_PLANE_SRC | P3_PROP_PLANE_CRTC)
#define P3_PROP_PLANE_ROTATION (1u << 7)
#define P3_PROP_PLANE_ALPHA (1u << 8)
#define P3_PROP_PLANE_IN_FENCE_FD (1u << 9)
struct P3DiscoveredPanel {
    uint32_t connector_id, crtc_id, plane_id;
    uint32_t connector_type, connector_type_id;
    uint32_t plane_formats;     /* P3PlaneFormat bits */
    uint32_t props;             /* P3PropBits */
    uint32_t plane_possible_crtcs;
    int connected, has_mode_1024x768, mode_preferred;
    int plane_primary;
    int crtc_index;             /* index into CRTC id array, -1 invalid */
    int xrgb_supported, argb_supported;
    char connector_name[32];
};

void p3_present_init(struct P3Present *p);
/* requested_by_env is the opt-in value (RGDS_DISPLAY_KMS=="1"). */
void p3_present_request(struct P3Present *p, int requested_by_env,
                        uint64_t now_ns, int max_attempts);
/* Returns 1 and enters DISCOVERING when a new attempt is permitted. */
int p3_present_may_attempt(struct P3Present *p, uint64_t now_ns);
int p3_present_mark_acquired(struct P3Present *p);
int p3_present_mark_preparing(struct P3Present *p);
int p3_present_mark_prepared(struct P3Present *p);
/* Activation commit consumes upper/lower slot 0 for both CRTCs. The
 * hardware submits a live modeset only after TEST_ONLY passed. */
int p3_present_activate_begin(struct P3Present *p, int upper_slot, int lower_slot,
                              uint64_t seq, uint64_t now_ns);
int p3_present_activate_complete(struct P3Present *p);
/* Any failure before ACTIVE releases all pending state and returns the
 * caller to SDL; repeated failures are bounded and then locked. */
int p3_present_fail(struct P3Present *p, const char *reason, uint64_t now_ns);

int p3_present_acquire_upper(struct P3Present *p, uint64_t now_ns, int *slot);
int p3_present_acquire_lower(struct P3Present *p, uint64_t now_ns, int *slot);
int p3_present_acquire_upper_excluding(struct P3Present *p, uint64_t now_ns,
                                       int excluded_slot, int *slot);
int p3_present_cancel_slot(struct P3Present *p, int panel, int slot);
int p3_present_commit_begin(struct P3Present *p, int panel, int slot,
                            uint64_t seq, uint32_t fb, uint64_t now_ns);
int p3_present_commit_result(struct P3Present *p, int panel, int ok);
int p3_present_flip_event(struct P3Present *p, int panel, uint64_t seq,
                          uint64_t timestamp_ns);
int p3_present_timeout(struct P3Present *p, int panel, uint64_t now_ns,
                       uint64_t timeout_ns);
int p3_present_reap(struct P3Present *p);
int p3_present_pending_count(const struct P3Present *p);

int p3_present_suspend(struct P3Present *p);
int p3_present_resume_begin(struct P3Present *p);
int p3_present_resume_complete(struct P3Present *p);
int p3_present_resume_failed(struct P3Present *p);
int p3_present_adopt_active_slots(struct P3Present *p);
int p3_present_recover_begin(struct P3Present *p, const char *reason);
/* dropped=1 is valid only after hardware released display ownership
 * (master dropped / panels reacquired); otherwise a pending BO is kept. */
int p3_present_recover_complete(struct P3Present *p, int dropped);
int p3_present_teardown(struct P3Present *p);

enum P3UpperMode p3_present_upper_mode(const struct P3Present *p,
                                       int preset_native, int filter_active,
                                       int dim_active, int overlay_active);
void p3_present_note_dim(struct P3Present *p, int active);
int p3_present_dim_snapshot_slot(const struct P3Present *p);
int p3_present_skew_within(const struct P3Present *p, int64_t limit_ns);

/* Pure discovery validation/selection. Requires two distinct CRTCs and
 * primary planes; never assumes a device path, connector name or order.
 * top_connector_id selects which connector is the upper panel; 0 means
 * deterministic fallback (highest connector_id), never a fixed name. */
int p3_discovery_select(const struct P3DiscoveredPanel *cand, int n,
                        const uint32_t *crtc_ids, int n_crtcs,
                        uint32_t top_connector_id,
                        struct P3DiscoveredPanel out[2], char *reason,
                        size_t reason_sz);
uint32_t p3_choose_format(int xrgb_ok, int argb_ok, int request_argb);
/* Returns 0 upright, 1 reflect_y, -1 neither variant accepted. */
int p3_choose_rotation(int upright_ok, int reflect_ok, int request_reflect);

/* Lower touch normalized (0..1 over the lower 1024x768 panel) to the
 * virtual stacked 1024x1536 coordinate space used by platform UI. */
int p3_touch_lower_to_stacked(double lower_x, double lower_y,
                              double *stack_x, double *stack_y);

#endif
