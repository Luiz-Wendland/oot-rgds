#ifndef RGDS_P3_DIAG_H
#define RGDS_P3_DIAG_H
#include <stdint.h>
/* Optional Phase III diagnostic session. All file I/O and sysfs sampling
 * happen only after an explicit RGDS_P3_DIAG=1 / RGDS_P3_PROFILE=diagnostic
 * opt-in and a successful start; callers guard with rgds_p3_diag_enabled()
 * so the default hot path adds one load/branch, not a function call.
 * The session never contains ROM bytes, save data, input history, command
 * lines or credentials. Timestamps in JSONL records use CLOCK_MONOTONIC
 * only (domain/unit stated per record); wall UTC appears only in metadata. */
#define RGDS_P3_DIAG_SCHEMA 1
#define RGDS_P3_DIAG_DEFAULT_FILE_LIMIT (2u*1024u*1024u)
#define RGDS_P3_DIAG_DEFAULT_SESSION_LIMIT (16u*1024u*1024u)
#define RGDS_P3_DIAG_DEFAULT_MAX_SESSIONS 8u

struct RgdsFrameClock;
struct RgdsRuntimeAudio;
struct RgdsAudioStats;
struct RgdsAudioQueueWindow;
struct RgdsAudioSignalStats;

/* Global flag is zero until a diagnostic session opens. */
extern int gRgdsP3DiagEnabled;
static inline int rgds_p3_diag_enabled(void){return gRgdsP3DiagEnabled;}

/* Start under <data_dir>/logs/diagnostics/session-NNNN (data_dir NULL/empty
 * means current directory, which the native runtime has already chdir'd to
 * its private data dir). Returns 1 when a session is active, 0 when disabled
 * or unavailable. Safe to call repeatedly (a second call while active is a
 * no-op returning 1). */
int rgds_p3_diag_start(const char *data_dir,const char *build_identity,
                       const char *requested_profile);
void rgds_p3_diag_stop(int exit_status);
void rgds_p3_diag_flush(void);

void rgds_p3_diag_set_backend(const char *requested,const char *effective,
                              const char *fallback_reason);
void rgds_p3_diag_set_platform(int desktop,const char *renderer,
                               int window_w,int window_h,int drawable_w,int drawable_h,
                               int panel_w,int panel_h,int stacked_4_3);
/* Requested vs effective mode/policy. width/height are the effective render
 * target of the selected preset. */
void rgds_p3_diag_set_mode(unsigned target_hz,unsigned fps_preset_requested,
                           int resolution_requested,int resolution_effective,
                           int width,int height,int overlay_mode,int budget_admission,
                           int audio_first);
void rgds_p3_diag_update(const struct RgdsFrameClock *clock,uint64_t now_ns);
void rgds_p3_diag_presentation(const char *event,uint64_t start_ns,uint64_t end_ns,
                               uint64_t frame_id,unsigned pose_num,unsigned pose_den,
                               uint64_t swap_id,int result,unsigned hidden);
void rgds_p3_diag_audio_pump(uint64_t start_ns,uint64_t end_ns,uint64_t tick,
                             int boundary,int audio_first);
void rgds_p3_diag_audio_window(const struct RgdsFrameClock *clock,
                               const struct RgdsRuntimeAudio *audio,
                               const struct RgdsAudioStats *stats,
                               const struct RgdsAudioQueueWindow *queue,
                               const struct RgdsAudioSignalStats *signal,
                               uint64_t now_ns);
void rgds_p3_diag_event(const char *event,uint64_t now_ns,int detail);
void rgds_p3_diag_error(const char *message);
/* Crash context is async-signal-readable; the crash hook chains to the
 * previously installed handler and only appends a bounded line to errors.log. */
void rgds_p3_diag_set_context(unsigned stage,unsigned update_id);
#endif
