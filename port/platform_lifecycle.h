#ifndef RGDS_PLATFORM_LIFECYCLE_H
#define RGDS_PLATFORM_LIFECYCLE_H
#include <signal.h>
#include <stdint.h>

/* The platform owns this instance. Linux device and clock events do not
 * perform GL, audio, or game work; the owner loop decides when to resume. */
struct RgdsLifecycle {
    int lid_fd,lid_closed,suspended,resumed;
    int boot_mono_valid;
    uint64_t boot_mono_delta_ns;
    struct sigaction previous_sigcont;
    int sigcont_installed;
};
/* Caller supplies a zero-initialized instance, or one already closed.
 * init establishes the closed descriptor sentinel before any later close. */
void rgds_lifecycle_init(struct RgdsLifecycle *s);
void rgds_lifecycle_close(struct RgdsLifecycle *s);
void rgds_lifecycle_scan(struct RgdsLifecycle *s,int handheld);
void rgds_lifecycle_poll(struct RgdsLifecycle *s);
void rgds_lifecycle_check_resume(struct RgdsLifecycle *s);
void rgds_lifecycle_rebase(struct RgdsLifecycle *s);
int rgds_lifecycle_suspended(const struct RgdsLifecycle *s);
int rgds_lifecycle_blocked(const struct RgdsLifecycle *s);
int rgds_lifecycle_take_resumed(struct RgdsLifecycle *s);
void rgds_lifecycle_mark_resumed(struct RgdsLifecycle *s);
/* Deterministic state transitions, also used by the Linux adapter. */
int rgds_lifecycle_lid_event(struct RgdsLifecycle *s,int closed);
int rgds_lifecycle_resume_event(struct RgdsLifecycle *s,uint64_t delta,int signal_seen);
#endif
