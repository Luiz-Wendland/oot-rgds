#ifndef RGDS_BANANA_AUDIO_SIGNAL_H
#define RGDS_BANANA_AUDIO_SIGNAL_H
#include <stdint.h>

/* Measured at the native AI boundary, before SDL conversion. A nonzero
 * sample is not proof of audible output, music, or a particular sound. */
struct RgdsPcmSignal {
    uint64_t frames,nonzero_frames,left_nonzero,right_nonzero;
    uint32_t left_peak,right_peak; /* absolute PCM16, 0..32768 */
};
struct RgdsAudioSignalStats {
    struct RgdsPcmSignal generated,queued;
    uint64_t unavailable_frames,uninspected_oversize_frames;
};
/* Same owning thread as Port3ds_AudioSubmit; cumulative since audio init. */
struct RgdsAudioSignalStats rgds_audio_signal_stats(void);
#endif
