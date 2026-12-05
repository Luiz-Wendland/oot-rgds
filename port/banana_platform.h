#ifndef RGDS_BANANA_PLATFORM_H
#define RGDS_BANANA_PLATFORM_H
#include <stdint.h>
#include "gfx_window_manager_api.h"
extern struct GfxWindowManagerAPI gfx_rgds_window_api;
/* Called by the native game loop at its logic boundary. Event polling can
 * happen more often; only this function commits a new N64 input state. */
void rgds_platform_logic_input(void);
int rgds_platform_menu_open(void);
void rgds_platform_menu_tick(void);
void rgds_platform_discard_pose(void);
int rgds_platform_is_suspended(void);
int rgds_platform_take_resumed(void);
/* Poll lid/system state and pending F2 menu ownership without
 * committing N64 input, applying settings, running the menu or
 * touching GL. The caller already pumps SDL events. */
void rgds_platform_poll_presentation_state(void);
#ifdef RGDS_PLATFORM_TESTING
void rgds_platform_test_f2_chord(void);
void rgds_platform_test_pending_resume(void);
#endif
int rgds_platform_presentation_blocked(void);
void rgds_platform_on_suspend(void);
int rgds_platform_suspend_tick(void);
int rgds_platform_on_resume(void);
/* Restore context/panels/audio but defer composition to the sealed
 * record's mandatory canonical draw if present_now is false. */
int rgds_platform_restore_after_resume(int present_now);
int rgds_platform_open(int desktop);
int rgds_platform_probe_frame(void);
void rgds_platform_close(void);
int rgds_platform_should_quit(void);
int rgds_platform_failed(void);
uint64_t rgds_platform_swap_requests(void);
int rgds_platform_draw_pose(unsigned pose);
int rgds_platform_draw_hidden_canonical(void);
/* Host wall intervals within successful draw callbacks. Not GPU timer
 * results; the outer frame-clock draw span includes these intervals. */
struct RgdsPoseHostStats {
    uint64_t composed,hidden,geometry_ns,finish_ns,compose_ns,timed,clock_invalid;
};
struct RgdsPoseHostStats rgds_platform_pose_host_stats(void);
int rgds_platform_present_pose(void);
/* Private debug capture of actual pre-swap composed framebuffer; caller frees. */
uint8_t *rgds_platform_debug_capture_stack(int *w,int *h);
struct RgdsPanelStats { uint64_t updates,hud_redraws,uploads,cpu_ns,upload_ns; };
struct RgdsPanelStats rgds_platform_panel_stats(void);
/* Donor controller-shim ABI. */
unsigned short PortInput_GetPad(signed char *x,signed char *y);
/* Donor AI sink ABI. The legacy name is just the donor symbol, no 3DS SDK. */
void Port3ds_AudioInit(void);
int Port3ds_AudioReady(void);
void Port3ds_AudioSubmit(const int16_t *stereo,int frames);
void Port3ds_AudioSubmitAi(const int16_t *stereo,int frames);
int Port3ds_AudioQueuedFrames(void);
/* SDL queue observability only. The queue excludes samples already
 * consumed by the SDL device; empty observations are not ALSA xruns. */
struct RgdsAudioStats {
    uint64_t submitted_frames,rejected_frames,resyncs,prime_completions;
    uint32_t device_buffer_frames,queued_frames,empty_queue_observations,rejected_submissions;
    int started;
    unsigned prime_target_frames;
};
struct RgdsAudioQueueWindow {
    uint64_t samples,low_samples,empty_samples;
    unsigned min_frames,max_frames;
};
void rgds_audio_observe_queue(void);
struct RgdsAudioQueueWindow rgds_audio_take_queue_window(void);
struct RgdsAudioStats rgds_audio_stats(void);
void rgds_audio_set_paused(int paused);
void rgds_audio_resync(void);
void rgds_audio_close(void);
#endif
