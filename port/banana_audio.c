#include "banana_platform.h"
#include "banana_audio_signal.h"
#include "p3_gate.h"
#include <SDL.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
/* Match the donor's AI boundary: native interleaved stereo PCM16, 32 kHz.
 * SDL/ALSA handles hardware resampling. No audio tasks or game data in here. */
#define RATE 32000
#define FRAME_BYTES 4u
#define MAX_QUEUED_FRAMES 6400u
#define START_FRAMES 1024u
#define LOW_QUEUE_FRAMES 512u
static SDL_AudioDeviceID dev;
static int started,paused;
static unsigned primed_frames,start_frames=START_FRAMES;
static struct RgdsAudioStats stats;
static struct RgdsAudioQueueWindow queue_window;
static struct RgdsAudioSignalStats signal_total,signal_window;
static int audio_telemetry_checked,audio_telemetry_value;
static int audio_trace_checked,audio_trace_value;
static int audio_telemetry_enabled(void){
    if(!audio_telemetry_checked){
        audio_telemetry_value=rgds_p3_telemetry_parse(getenv("RGDS_P3_TELEMETRY"),
                                                      getenv("RGDS_P3_PROFILE"));
        audio_telemetry_checked=1;
    }
    return audio_telemetry_value;
}
void rgds_p3_audio_telemetry_reload(void){
    audio_telemetry_checked=0;audio_trace_checked=0;
}
static int audio_trace_enabled(void){
    if(!audio_trace_checked){
        const char *t=getenv("RGDS_INPUT_TRACE");
        audio_trace_value=t&&!strcmp(t,"1");
        audio_trace_checked=1;
    }
    return audio_trace_value;
}
static uint32_t pcm_abs(int16_t s){int32_t n=s;return (uint32_t)(n<0?-n:n);}
static struct RgdsPcmSignal measure_signal(const int16_t *pcm,unsigned frames){
    struct RgdsPcmSignal s={.frames=frames};
    for(unsigned i=0;i<frames;i++){
        uint32_t l=pcm_abs(pcm[2u*i]),r=pcm_abs(pcm[2u*i+1]);
        s.nonzero_frames+=(l||r);s.left_nonzero+=(l!=0);s.right_nonzero+=(r!=0);
        if(l>s.left_peak)s.left_peak=l;
        if(r>s.right_peak)s.right_peak=r;
    }
    return s;
}
static void add_signal(struct RgdsPcmSignal *dst,struct RgdsPcmSignal s){
    dst->frames+=s.frames;dst->nonzero_frames+=s.nonzero_frames;
    dst->left_nonzero+=s.left_nonzero;dst->right_nonzero+=s.right_nonzero;
    if(s.left_peak>dst->left_peak)dst->left_peak=s.left_peak;
    if(s.right_peak>dst->right_peak)dst->right_peak=s.right_peak;
}
struct RgdsAudioSignalStats rgds_audio_signal_stats(void){return signal_total;}
static void report_signal(int flush){
    if(!audio_telemetry_enabled())return;
    const struct RgdsPcmSignal *g=&signal_window.generated,*q=&signal_window.queued;
    if(!flush&&g->frames<RATE)return;
    if(g->frames||signal_window.unavailable_frames||signal_window.uninspected_oversize_frames)
        fprintf(stderr,"[native-audio-signal] inspected_frames=%llu nonzero_frames=%llu left_nonzero=%llu right_nonzero=%llu peak_l=%u peak_r=%u queued_frames=%llu queued_nonzero_frames=%llu queued_peak_l=%u queued_peak_r=%u unavailable_frames=%llu uninspected_oversize_frames=%llu\n",
            (unsigned long long)g->frames,(unsigned long long)g->nonzero_frames,
            (unsigned long long)g->left_nonzero,(unsigned long long)g->right_nonzero,
            (unsigned)g->left_peak,(unsigned)g->right_peak,
            (unsigned long long)q->frames,(unsigned long long)q->nonzero_frames,
            (unsigned)q->left_peak,(unsigned)q->right_peak,
            (unsigned long long)signal_window.unavailable_frames,
            (unsigned long long)signal_window.uninspected_oversize_frames);
    signal_window=(struct RgdsAudioSignalStats){0};
}
uint32_t gPortPerfAudioUnderruns,gPortPerfAudioDrops;
volatile int gPortAudioResync;
int gPortAudioMargin=256;
static unsigned select_prime_frames(const char *value){
    if(!value||!strcmp(value,"32"))return 1024;
    if(!strcmp(value,"48"))return 1536;
    if(!strcmp(value,"64"))return 2048;
    fprintf(stderr,"[audio] invalid RGDS_P2R_PRIME_MS; keeping 32 ms\n");
    return START_FRAMES;
}
void Port3ds_AudioInit(void){
    if(dev)return;
    signal_total=signal_window=(struct RgdsAudioSignalStats){0};
    if(SDL_InitSubSystem(SDL_INIT_AUDIO)<0){fprintf(stderr,"[audio] %s\n",SDL_GetError());return;}
    SDL_AudioSpec want={0},got={0};
    want.freq=RATE;want.format=AUDIO_S16SYS;want.channels=2;want.samples=512;
    dev=SDL_OpenAudioDevice(NULL,0,&want,&got,SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
    if(!dev||got.freq!=RATE||got.format!=AUDIO_S16SYS||got.channels!=2){
        fprintf(stderr,"[audio] required PCM16 stereo/32k unavailable: %s\n",SDL_GetError());
        if(dev)SDL_CloseAudioDevice(dev);
        dev=0;SDL_QuitSubSystem(SDL_INIT_AUDIO);return;
    }
    started=paused=0;primed_frames=0;gPortPerfAudioUnderruns=gPortPerfAudioDrops=0;gPortAudioResync=0;
    start_frames=select_prime_frames(getenv("RGDS_P2R_PRIME_MS"));
    queue_window=(struct RgdsAudioQueueWindow){0};
    stats=(struct RgdsAudioStats){.device_buffer_frames=got.samples};
    const char *driver=SDL_GetCurrentAudioDriver();
    fprintf(stderr,"[audio] SDL queued PCM16 stereo %d Hz (device buffer %u) driver=%s requested_device=default\n",got.freq,got.samples,driver?driver:"unknown");
    fprintf(stderr,"[p2r-audio-config] prime_frames=%u low_frames=%u max_frames=%u margin_frames=%d\n",
            start_frames,LOW_QUEUE_FRAMES,MAX_QUEUED_FRAMES,gPortAudioMargin);
}
int Port3ds_AudioReady(void){return dev!=0;}
void rgds_audio_set_paused(int value){
    value=value!=0;
    if(paused==value)return;
    paused=value;
    if(!dev)return;
    if(paused)SDL_PauseAudioDevice(dev,1);
    else if(started)SDL_PauseAudioDevice(dev,0);
}
void rgds_audio_resync(void){
    if(!dev)return;
    SDL_PauseAudioDevice(dev,1);
    SDL_ClearQueuedAudio(dev);
    started=0;primed_frames=0;gPortAudioResync=0;
    stats.resyncs++;
}
void Port3ds_AudioSubmit(const int16_t *stereo,int frames){
    if(!stereo||frames<=0)return;
    /* Reject invalid sizes before inspecting any samples. Still measure valid
     * AI buffers if the SDL device failed to open: generation and delivery
     * are distinct evidence. Never retain or export sample bytes. */
    unsigned count=(unsigned)frames;
    int inspectable=count<=MAX_QUEUED_FRAMES;
    int telemetry=audio_telemetry_enabled();
    struct RgdsPcmSignal signal={0};
    if(inspectable){
        /* RGDS_P3_TELEMETRY=0 skips the per-sample PCM scan while keeping
         * queueing, underrun/drop counters and error logs identical. */
        if(telemetry){
            signal=measure_signal(stereo,count);
            add_signal(&signal_total.generated,signal);
            add_signal(&signal_window.generated,signal);
        }
    }else{
        signal_total.uninspected_oversize_frames+=count;
        signal_window.uninspected_oversize_frames+=count;
    }
    if(!dev){
        signal_total.unavailable_frames+=count;signal_window.unavailable_frames+=count;
        report_signal(0);return;
    }
    if(paused){report_signal(0);return;}
    if(gPortAudioResync)rgds_audio_resync();
    unsigned queued=SDL_GetQueuedAudioSize(dev)/FRAME_BYTES;
    if(started&&queued==0){
        gPortPerfAudioUnderruns++;SDL_PauseAudioDevice(dev,1);started=0;primed_frames=0;
    }
    if((unsigned)frames>MAX_QUEUED_FRAMES||queued>MAX_QUEUED_FRAMES-(unsigned)frames||SDL_QueueAudio(dev,stereo,(Uint32)frames*FRAME_BYTES)<0){gPortPerfAudioDrops++;stats.rejected_frames+=(unsigned)frames;report_signal(0);return;}
    stats.submitted_frames+=(unsigned)frames;
    if(telemetry){add_signal(&signal_total.queued,signal);add_signal(&signal_window.queued,signal);}
    report_signal(0);
    if(!started){
        /* SDL compatibility layers can withhold samples in their converter. */
        primed_frames+=(unsigned)frames;
        if(primed_frames>=start_frames){
            SDL_PauseAudioDevice(dev,0);
            started=1;stats.prime_completions++;
        }
    }
}
void Port3ds_AudioSubmitAi(const int16_t *stereo,int frames){Port3ds_AudioSubmit(stereo,frames);}
int Port3ds_AudioQueuedFrames(void){if(!dev)return 0;unsigned q=SDL_GetQueuedAudioSize(dev)/FRAME_BYTES;unsigned margin=gPortAudioMargin>0?(unsigned)gPortAudioMargin:0;return q>margin?(int)(q-margin):0;}
/* One explicit observation just before a scheduled mixer call.
 * Only active (started, unpaused) queues contribute to the distribution.
 * This is neither an ALSA xrun count nor end-to-end device latency. */
int rgds_audio_observe_queue(void){
    if(!dev||!started||paused)return 0;
    if(!audio_telemetry_enabled()&&!audio_trace_enabled()){
        /* Queue distribution serves telemetry and the optional input trace
         * only; skipping it does not affect mixer schedule, underrun/drop
         * detection or submitted PCM. */
        return 0;
    }
    unsigned q=SDL_GetQueuedAudioSize(dev)/FRAME_BYTES;
    if(!queue_window.samples||q<queue_window.min_frames)queue_window.min_frames=q;
    if(q>queue_window.max_frames)queue_window.max_frames=q;
    queue_window.samples++;
    if(q<LOW_QUEUE_FRAMES)queue_window.low_samples++;
    if(!q)queue_window.empty_samples++;
    return q==0;
}
struct RgdsAudioQueueWindow rgds_audio_take_queue_window(void){
    struct RgdsAudioQueueWindow out=queue_window;
    queue_window=(struct RgdsAudioQueueWindow){0};
    return out;
}
struct RgdsAudioStats rgds_audio_stats(void){
    struct RgdsAudioStats out=stats;
    out.queued_frames=dev?SDL_GetQueuedAudioSize(dev)/FRAME_BYTES:0;
    out.started=dev&&started;
    out.prime_target_frames=start_frames;
    out.empty_queue_observations=gPortPerfAudioUnderruns;
    out.rejected_submissions=gPortPerfAudioDrops;
    return out;
}
void rgds_audio_close(void){report_signal(1);if(dev){fprintf(stderr,"[audio] empty_queue_observations=%u drops=%u\n",gPortPerfAudioUnderruns,gPortPerfAudioDrops);SDL_CloseAudioDevice(dev);dev=0;SDL_QuitSubSystem(SDL_INIT_AUDIO);}started=paused=0;}
