/* Real SDL2 dummy sink; no ROM, game assets or physical audibility claim. */
#include "banana_platform.h"
#include "banana_audio_signal.h"
#include <SDL.h>
#include <assert.h>
#include <stdio.h>

int main(void){
    int16_t pcm[512*2]={0};
    pcm[0]=-32768;pcm[3]=123;
    /* A valid AI submission without a device is still measurable. */
    Port3ds_AudioSubmitAi(pcm,512);
    struct RgdsAudioSignalStats s=rgds_audio_signal_stats();
    assert(s.generated.frames==512&&s.generated.nonzero_frames==2);
    assert(s.generated.left_peak==32768&&s.generated.right_peak==123);
    assert(s.queued.frames==0&&s.unavailable_frames==512);
    Port3ds_AudioInit();
    assert(Port3ds_AudioReady());
    pcm[0]=pcm[3]=0;
    Port3ds_AudioSubmitAi(pcm,512);
    s=rgds_audio_signal_stats();
    assert(s.generated.frames==512&&s.queued.frames==512);
    assert(s.generated.nonzero_frames==0&&s.queued.nonzero_frames==0);
    /* Keep the device paused by re-priming, so queue state is deterministic. */
    extern volatile int gPortAudioResync;
    gPortAudioResync=1;
    pcm[0]=-32768;pcm[1]=1;pcm[3]=-2345;
    Port3ds_AudioSubmitAi(pcm,512);
    s=rgds_audio_signal_stats();
    assert(s.generated.frames==1024&&s.queued.frames==1024);
    assert(s.generated.nonzero_frames==2&&s.queued.nonzero_frames==2);
    assert(s.generated.left_nonzero==1&&s.generated.right_nonzero==2);
    assert(s.queued.left_peak==32768&&s.queued.right_peak==2345);
    assert(s.unavailable_frames==0);
    /* Oversize rejection must not inspect beyond this short fixture buffer. */
    Port3ds_AudioSubmitAi(pcm,6401);
    s=rgds_audio_signal_stats();
    assert(s.uninspected_oversize_frames==6401);
    assert(s.generated.frames==1024&&s.queued.frames==1024);
    assert(rgds_audio_stats().rejected_frames==6401);
    rgds_audio_close();
    puts("PASS: SDL dummy sink distinguishes zero/nonzero PCM, channels, no device and oversized rejection");
    return 0;
}
